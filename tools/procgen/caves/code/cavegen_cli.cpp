#include "ColonySim/CaveGen.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <numbers>
#include <string>
#include <vector>

namespace {

bool caveCliParseU64(const char* s, uint64_t& out) {
    if (s == nullptr || s[0] == '\0' || s[0] == '-') {
        return false;
    }
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s, &end, 10);
    if (end == s || *end != '\0') {
        return false;
    }
    out = static_cast<uint64_t>(v);
    return true;
}

float caveCliClamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

float caveCliSmooth(float t) {
    t = caveCliClamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

float caveCliHash(uint64_t seed, int x, int y) {
    uint64_t h = colony::splitMix64(seed);
    h = colony::splitMix64(h ^ static_cast<uint64_t>(x) * 0x9E3779B185EBCA87ULL);
    h = colony::splitMix64(h ^ static_cast<uint64_t>(y) * 0xC2B2AE3D27D4EB4FULL);
    return static_cast<float>(h >> 40) * (1.0f / 16777216.0f);
}

float caveCliNoise(uint64_t seed, float x, float y, float span) {
    const float gx = x / span;
    const float gy = y / span;
    const float x0f = std::floor(gx);
    const float y0f = std::floor(gy);
    const int x0 = static_cast<int>(x0f);
    const int y0 = static_cast<int>(y0f);
    const float fx = gx - x0f;
    const float fy = gy - y0f;
    const float tx = fx * fx * (3.0f - 2.0f * fx);
    const float ty = fy * fy * (3.0f - 2.0f * fy);
    const float a = caveCliHash(seed, x0, y0);
    const float b = caveCliHash(seed, x0 + 1, y0);
    const float c = caveCliHash(seed, x0, y0 + 1);
    const float d = caveCliHash(seed, x0 + 1, y0 + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

// D8 drainage runoff matching ColonySim TerrainShape.cpp (terrainRulesDrain)
std::vector<uint8_t> caveCliDrainage(int w, int h, const std::vector<float>& surface, float scale) {
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<int> next(n, -1);
    std::vector<uint8_t> incoming(n, 0);
    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            const int i = y * w + x;
            float best = 0.0f;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int j = i + dy * w + dx;
                    float drop = surface[static_cast<size_t>(i)] - surface[static_cast<size_t>(j)];
                    if (dx != 0 && dy != 0) {
                        drop /= std::numbers::sqrt2_v<float>;
                    }
                    if (drop > best) {
                        best = drop;
                        next[static_cast<size_t>(i)] = j;
                    }
                }
            }
            if (next[static_cast<size_t>(i)] >= 0) {
                ++incoming[static_cast<size_t>(next[static_cast<size_t>(i)])];
            }
        }
    }
    std::vector<int> q;
    q.reserve(n);
    std::vector<int> area(n, 1);
    for (size_t i = 0; i < n; ++i) {
        if (incoming[i] == 0) {
            q.push_back(static_cast<int>(i));
        }
    }
    for (size_t head = 0; head < q.size(); ++head) {
        const int i = q[head];
        const int j = next[static_cast<size_t>(i)];
        if (j >= 0) {
            area[static_cast<size_t>(j)] += area[static_cast<size_t>(i)];
            if (--incoming[static_cast<size_t>(j)] == 0) {
                q.push_back(j);
            }
        }
        const float a = static_cast<float>(area[static_cast<size_t>(i)] - 1);
        incoming[static_cast<size_t>(i)] = static_cast<uint8_t>(255.0f * a / (scale + a));
    }
    std::vector<uint8_t> wet = incoming;
    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            const int i = y * w + x;
            const auto row = [&](int j) {
                return static_cast<int>(incoming[static_cast<size_t>(j - 1)]) +
                       2 * static_cast<int>(incoming[static_cast<size_t>(j)]) +
                       static_cast<int>(incoming[static_cast<size_t>(j + 1)]);
            };
            wet[static_cast<size_t>(i)] = static_cast<uint8_t>((row(i - w) + 2 * row(i) + row(i + w)) / 16);
        }
    }
    return wet;
}

// Port of Map.cpp raiseMountains + TerrainShape.cpp shapeTerrain mountain erosion so standalone
// ranges have genuine ridged peaks, sheer cliff segments, buttresses, spurs, gullies, and talus aprons.
void caveCliRaiseAndErodeMountains(colony::caves::CaveMapInput& in,
                                    const std::vector<float>& mountainDepth,
                                    bool steepFrontCliff) {
    using namespace colony::caves;
    const int w = in.width_;
    const int h = in.height_;
    const size_t cells = static_cast<size_t>(w) * static_cast<size_t>(h);
    const uint64_t seed = in.seed_;

    // 1. Chamfer distance from nearest open ground + nearest foot cell (exact Map.cpp raiseMountains)
    constexpr float kFar = 1e6f;
    std::vector<float> dist(cells, kFar);
    std::vector<int> foot(cells, -1);
    for (size_t i = 0; i < cells; ++i) {
        if (in.terrain_[i] != CellTerrain::Rock) {
            dist[i] = 0.0f;
            foot[i] = static_cast<int>(i);
        }
    }
    const auto relax = [&](int x, int y, int dx, int dy, float step) {
        const int nx = x + dx;
        const int ny = y + dy;
        if (nx < 0 || ny < 0 || nx >= w || ny >= h) return;
        const size_t i = static_cast<size_t>(y * w + x);
        const size_t nb = static_cast<size_t>(ny * w + nx);
        if (dist[nb] + step < dist[i]) {
            dist[i] = dist[nb] + step;
            foot[i] = foot[nb];
        }
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            relax(x, y, -1, 0, 1.0f);
            relax(x, y, 0, -1, 1.0f);
            relax(x, y, -1, -1, 1.4142f);
            relax(x, y, 1, -1, 1.4142f);
        }
    }
    for (int y = h - 1; y >= 0; --y) {
        for (int x = w - 1; x >= 0; --x) {
            relax(x, y, 1, 0, 1.0f);
            relax(x, y, 0, 1, 1.0f);
            relax(x, y, 1, 1, 1.4142f);
            relax(x, y, -1, 1, 1.4142f);
        }
    }

    constexpr float kRockBlockM = 4.0f;
    constexpr float kMountainTopM = 58.0f;
    constexpr float kCliffM = 18.0f;

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y * w + x);
            if (in.terrain_[i] != CellTerrain::Rock) continue;
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            const float depth = std::max(0.05f, mountainDepth[i]);
            const float inDist = std::max(0.0f, std::min(dist[i], 80.0f) - 0.5f);

            // Ridged peak field (Map.cpp mapGenMountainPeak)
            const float detail = 0.65f * caveCliNoise(seed ^ 0x5045414BULL, fx, fy, 34.0f) +
                                 0.35f * caveCliNoise(seed ^ 0x44455441ULL, fx, fy, 14.0f);
            const float peak = kMountainTopM * (0.22f + 0.78f * caveCliSmooth(depth)) * (0.68f + 0.32f * detail);

            // Sheer cliff stretches along parts of the range foot (Map.cpp mapGenCliff)
            float cliff = 0.0f;
            if (foot[i] >= 0) {
                const float ftx = static_cast<float>(foot[i] % w);
                const float fty = static_cast<float>(foot[i] / w);
                const float cn = caveCliNoise(seed ^ 0x434C4946ULL, ftx, fty, 36.0f);
                cliff = caveCliSmooth((cn - (steepFrontCliff ? 0.34f : 0.46f)) / 0.28f);
            }
            const float slope = 0.85f * (0.72f + 0.68f * caveCliNoise(seed ^ 0x534C4F50ULL, fx, fy, 46.0f));
            const float rise = cliff * kCliffM + slope * inDist + (steepFrontCliff ? 5.0f : 3.2f);

            const float rough = 0.7f * caveCliNoise(seed ^ 0x524F5547ULL, fx, fy, 18.0f) +
                                0.3f * caveCliNoise(seed ^ 0x46494E45ULL, fx, fy, 7.0f) - 0.5f;
            const float hh = std::max(0.0f, std::min(peak, rise));
            in.rockHeight_[i] = kRockBlockM + std::max(0.0f, hh + rough * 0.28f * std::min(hh, 36.0f));
        }
    }

    // Soften interior distance-field creases (Map.cpp 2-pass interior blur, keeping cliff feet crisp)
    std::vector<float> top(cells);
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t i = 0; i < cells; ++i) {
            top[i] = in.groundHeight_[i] + in.rockHeight_[i];
        }
        for (int y = 1; y < h - 1; ++y) {
            for (int x = 1; x < w - 1; ++x) {
                const size_t i = static_cast<size_t>(y * w + x);
                if (in.terrain_[i] != CellTerrain::Rock || dist[i] < 3.0f) continue;
                float sum = 0.0f;
                int cnt = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const size_t j = static_cast<size_t>((y + dy) * w + (x + dx));
                        if (in.terrain_[j] == CellTerrain::Rock) {
                            sum += top[j];
                            ++cnt;
                        }
                    }
                }
                if (cnt > 0) {
                    in.rockHeight_[i] = std::max(kRockBlockM, sum / static_cast<float>(cnt) - in.groundHeight_[i]);
                }
            }
        }
    }

    // 2. TerrainShape.cpp erosion: D8 drainage runoff + buttress ribs, ridge convexity, spur folds, channel cuts & talus aprons
    std::vector<float> surface(cells);
    for (size_t i = 0; i < cells; ++i) {
        surface[i] = in.groundHeight_[i] + (in.terrain_[i] == CellTerrain::Rock ? in.rockHeight_[i] : 0.0f);
    }
    const std::vector<uint8_t> runoff = caveCliDrainage(w, h, surface, 28.0f);

    const int offsets[4] = {-1, 1, -w, w};
    for (int y = 2; y < h - 2; ++y) {
        for (int x = 2; x < w - 2; ++x) {
            const int i = y * w + x;
            const size_t ui = static_cast<size_t>(i);
            if (in.terrain_[ui] != CellTerrain::Rock) continue;
            const int edge = std::min({x, y, w - x - 1, h - y - 1});
            const float inf = caveCliSmooth(static_cast<float>(edge) / 6.0f);

            float drainage = static_cast<float>(runoff[ui]);
            float convexity = 0.0f;
            for (int off : offsets) {
                drainage += static_cast<float>(runoff[static_cast<size_t>(i + off)]) * 0.25f;
                convexity += surface[ui] - surface[static_cast<size_t>(i + off)];
            }
            drainage /= 510.0f;
            const float above = in.rockHeight_[ui] - kRockBlockM;
            const float cliffRamp = caveCliSmooth(above / 12.0f);
            const float rib = 2.0f * caveCliNoise(seed ^ 0x42555454ULL, static_cast<float>(x), static_cast<float>(y), 15.0f) - 1.0f;
            const float ridge = std::clamp(convexity * 0.25f, 0.0f, 1.0f);
            const float cut = drainage * 4.8f;
            const float fold = caveCliNoise(seed ^ 0x73707572ULL, static_cast<float>(x), static_cast<float>(y), 22.0f);
            const float spur = 1.0f - 4.0f * std::abs(fold - 0.5f);

            const float relief = cliffRamp * (rib * 2.8f + ridge * 3.4f + spur * 2.6f) - cut * caveCliSmooth(above / 6.0f);
            const float fan = (1.0f - cliffRamp) * std::min(2.4f, cut);
            in.rockHeight_[ui] = kRockBlockM + std::max(0.0f, above + inf * (relief + fan));
        }
    }

    // 3. Exposed crest smoothing (TerrainShape.cpp crestRadius=2) keeping sharp cliff ends crisp
    const auto exposed = [&](int idx) {
        if (in.terrain_[static_cast<size_t>(idx)] != CellTerrain::Rock) return false;
        for (int off : offsets) {
            if (in.terrain_[static_cast<size_t>(idx + off)] != CellTerrain::Rock) return true;
        }
        return false;
    };
    const std::vector<float> rawRock = in.rockHeight_;
    for (int y = 3; y < h - 3; ++y) {
        for (int x = 3; x < w - 3; ++x) {
            const int i = y * w + x;
            if (!exposed(i)) continue;
            float sum = 0.0f;
            float wt = 0.0f;
            for (int dy = -2; dy <= 2; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    const int j = i + dy * w + dx;
                    const float delta = (in.groundHeight_[static_cast<size_t>(j)] + rawRock[static_cast<size_t>(j)]) -
                                        (in.groundHeight_[static_cast<size_t>(i)] + rawRock[static_cast<size_t>(i)]);
                    if (exposed(j) && std::abs(delta) < 6.0f) {
                        const float k = static_cast<float>((3 - std::abs(dx)) * (3 - std::abs(dy)));
                        sum += k * delta;
                        wt += k;
                    }
                }
            }
            if (wt > 0.0f) {
                in.rockHeight_[static_cast<size_t>(i)] = std::max(kRockBlockM, rawRock[static_cast<size_t>(i)] + sum / wt);
            }
        }
    }
}

colony::caves::CaveMapInput caveCliMakeScenario(const std::string& scenario, uint64_t seed, int size) {
    using namespace colony::caves;
    CaveMapInput in;
    in.width_ = size;
    in.height_ = size;
    in.seed_ = seed;
    in.waterTable_ = 13.2f;
    const size_t n = static_cast<size_t>(size) * static_cast<size_t>(size);
    in.terrain_.assign(n, CellTerrain::Soil);
    in.roof_.assign(n, CellRoof::None);
    in.groundHeight_.assign(n, 15.6f);
    in.rockHeight_.assign(n, 4.0f);
    in.riverMask_.assign(n, 0);
    in.coastalMask_.assign(n, 0);
    in.oreKind_.assign(n, OreKind::None);
    in.rockKind_.assign(n, RockKind::Limestone);

    const float half = static_cast<float>(size) * 0.5f;
    const bool hasRiver = (scenario == "river_waterfall_cave" || scenario == "karst_mountain");
    const bool hasCoast = (scenario == "coastal_cenote");
    const bool isMineScenario = (scenario == "abandoned_mine" || scenario == "working_mine_quarry");

    if (scenario == "abandoned_mine") {
        in.forceAbandonedMine_ = true;
        in.enableQuarry_ = false;
    } else if (scenario == "working_mine_quarry") {
        in.forceWorkingMine_ = true;
        in.enableQuarry_ = true;
    } else if (scenario == "coastal_cenote") {
        in.enableMines_ = false;
        in.enableQuarry_ = false;
    } else if (scenario == "river_waterfall_cave") {
        in.enableQuarry_ = false;
    }

    // Seeded mountain range strike angle (Map.cpp mapGenMountainField)
    const float rangeAng = 0.35f + 0.55f * caveCliHash(seed ^ 0x414E474CULL, 7, 11);
    const float cosA = std::cos(rangeAng);
    const float sinA = std::sin(rangeAng);
    std::vector<float> mountainDepth(n, -1.0f);

    // 1. Build organic ridged tropical mountain range footprint + rolling foothills
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);

            // Gentle eroded lowland hills outside the massif
            const float plainMacro = caveCliNoise(seed ^ 0x1111ULL, fx, fy, 34.0f);
            const float plainDetail = caveCliNoise(seed ^ 0x1212ULL, fx, fy, 13.0f);
            in.groundHeight_[i] = 15.0f + plainMacro * 1.45f + plainDetail * 0.45f;

            // Ridged range field stretched along strike angle
            const float u = (fx - half) * cosA + (fy - half) * sinA;
            const float v = (-(fx - half) * sinA + (fy - half) * cosA) * 1.85f;
            const float ridge1 = 1.0f - std::fabs(2.0f * caveCliNoise(seed ^ 0x2121ULL, u, v, 86.0f) - 1.0f);
            const float ridge2 = 1.0f - std::fabs(2.0f * caveCliNoise(seed ^ 0x2323ULL, u, v, 38.0f) - 1.0f);
            const float ridgeField = 0.68f * ridge1 + 0.32f * ridge2;

            const float edgeNoise = (caveCliNoise(seed ^ 0x2222ULL, fx, fy, 20.0f) - 0.5f) * 14.0f;
            bool isRock = false;
            float depthVal = 0.0f;

            if (isMineScenario) {
                // Dramatic eroded escarpment running W-E across Y ~ 0.34*size with spurs & foothills to the south
                const float cliffY = static_cast<float>(size) * 0.34f +
                                     (caveCliNoise(seed ^ 0x3333ULL, fx, 0.0f, 32.0f) - 0.5f) * 9.0f +
                                     (caveCliNoise(seed ^ 0x3434ULL, fx, 11.0f, 12.0f) - 0.5f) * 3.5f;
                const float marginX = 6.0f + (caveCliNoise(seed ^ 0x3535ULL, 0.0f, fy, 24.0f)) * 6.0f;
                if (fx > marginX && fx < static_cast<float>(size) - marginX && fy >= cliffY && fy < static_cast<float>(size) - 6.0f) {
                    isRock = true;
                    const float dIn = std::min({fy - cliffY, static_cast<float>(size) - 6.0f - fy,
                                                fx - marginX, static_cast<float>(size) - marginX - fx});
                    depthVal = caveCliClamp01((dIn / (static_cast<float>(size) * 0.28f)) * 0.65f + ridgeField * 0.55f);
                }
            } else if (hasCoast) {
                // Southern tropical bay (Y < coastY) + sea cliffs climbing into ridged coastal peaks
                const float coastY = static_cast<float>(size) * 0.24f + (caveCliNoise(seed ^ 0x4444ULL, fx, 0.0f, 26.0f) - 0.5f) * 5.0f;
                if (fy < coastY) {
                    const float dShore = coastY - fy;
                    in.coastalMask_[i] = 1;
                    if (dShore < 2.6f) {
                        in.terrain_[i] = CellTerrain::Sand;
                        in.groundHeight_[i] = in.waterTable_ + 0.35f;
                    } else if (dShore < 6.2f) {
                        in.terrain_[i] = CellTerrain::ShallowWater;
                        in.groundHeight_[i] = in.waterTable_ - 0.4f;
                    } else {
                        in.terrain_[i] = CellTerrain::Water;
                        in.groundHeight_[i] = in.waterTable_ - 2.2f;
                    }
                } else if (fx > 7.0f && fx < static_cast<float>(size) - 7.0f && fy < static_cast<float>(size) - 8.0f) {
                    const float dN = static_cast<float>(size) - 8.0f - fy;
                    const float dS = fy - coastY;
                    const float dE = static_cast<float>(size) - 7.0f - fx;
                    const float dW = fx - 7.0f;
                    if (dS < 2.5f && fx > half * 0.30f && fx < half * 1.70f) {
                        isRock = true;
                        depthVal = caveCliClamp01(0.32f + ridgeField * 0.45f);
                    } else if (dS >= 2.5f && dS + edgeNoise * 0.4f > 0.0f && dN + edgeNoise * 0.45f > 2.0f &&
                               dE + edgeNoise * 0.45f > 2.0f && dW + edgeNoise * 0.45f > 2.0f) {
                        isRock = true;
                        const float dMin = std::min({dS, dN, dE, dW});
                        depthVal = caveCliClamp01((dMin / (static_cast<float>(size) * 0.30f)) * 0.55f + ridgeField * 0.60f);
                    }
                }
            } else {
                // Multi-peak tropical karst range with saddles (ideal for skylights!), valleys & steep cliff feet
                const float dx = (fx - half) / (static_cast<float>(size) * 0.41f);
                const float dy = (fy - static_cast<float>(size) * 0.55f) / (static_cast<float>(size) * 0.36f);
                const float r = std::sqrt(dx * dx + dy * dy);
                const float thresh = 0.96f + (ridgeField - 0.45f) * 0.38f + edgeNoise / (static_cast<float>(size) * 0.42f);
                if (r < thresh) {
                    isRock = true;
                    depthVal = caveCliClamp01(((thresh - r) / 0.65f) * 0.60f + ridgeField * 0.55f);
                }
            }

            if (isRock) {
                in.terrain_[i] = CellTerrain::Rock;
                in.roof_[i] = CellRoof::Thick;
                mountainDepth[i] = depthVal;
                const float rkN = caveCliNoise(seed ^ 0x6666ULL, fx, fy, 42.0f);
                if (rkN < 0.48f) in.rockKind_[i] = RockKind::Limestone;
                else if (rkN < 0.76f) in.rockKind_[i] = RockKind::Granite;
                else in.rockKind_[i] = RockKind::Slate;
            }
        }
    }

    // 2. Carve river gorge BEFORE raising mountains so gorge walls rise as natural cliffs
    if (hasRiver) {
        const float riverBaseX = static_cast<float>(size) * 0.29f;
        for (int y = 0; y < size; ++y) {
            const float center = riverBaseX + (caveCliNoise(seed ^ 0x7777ULL, 0.0f, static_cast<float>(y), 38.0f) - 0.5f) * 12.0f;
            for (int x = 0; x < size; ++x) {
                const float d = std::abs(static_cast<float>(x) - center);
                if (d <= 5.5f) {
                    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
                    in.riverMask_[i] = 1;
                    in.roof_[i] = CellRoof::None;
                    mountainDepth[i] = -1.0f;
                    if (d <= 2.2f) {
                        in.terrain_[i] = CellTerrain::Water;
                        in.groundHeight_[i] = in.waterTable_ - 1.6f;
                    } else if (d <= 4.0f) {
                        in.terrain_[i] = CellTerrain::ShallowWater;
                        in.groundHeight_[i] = in.waterTable_ - 0.35f;
                    } else {
                        in.terrain_[i] = CellTerrain::Sand;
                        in.groundHeight_[i] = in.waterTable_ + 0.25f;
                    }
                }
            }
        }
    }

    // 3. Raise & erode the mountain range (Map.cpp + TerrainShape.cpp)
    caveCliRaiseAndErodeMountains(in, mountainDepth, isMineScenario || hasCoast);

    // 4. Add protected waterfall off a tall southern cliff face
    if (hasRiver) {
        int wfX = static_cast<int>(static_cast<float>(size) * 0.70f);
        int wfY = static_cast<int>(static_cast<float>(size) * 0.28f);
        float bestH = -1.0f;
        for (int tx = static_cast<int>(size * 0.58f); tx < static_cast<int>(size * 0.82f); ++tx) {
            for (int ty = 12; ty < size - 12; ++ty) {
                const size_t idxRock = static_cast<size_t>(ty) * static_cast<size_t>(size) + static_cast<size_t>(tx);
                const size_t idxSouth = static_cast<size_t>(ty - 1) * static_cast<size_t>(size) + static_cast<size_t>(tx);
                if (in.terrain_[idxRock] == CellTerrain::Rock && in.terrain_[idxSouth] != CellTerrain::Rock &&
                    in.riverMask_[idxSouth] == 0 && in.rockHeight_[idxRock] > bestH) {
                    bestH = in.rockHeight_[idxRock];
                    wfX = tx;
                    wfY = ty;
                }
            }
        }
        WaterfallZone wf;
        wf.lipX_ = static_cast<float>(wfX) + 0.5f;
        wf.lipY_ = static_cast<float>(wfY) + 0.5f;
        wf.poolX_ = wf.lipX_;
        wf.poolY_ = wf.lipY_ - 4.5f;
        wf.poolRadiusM_ = 4.2f;
        in.waterfalls_.push_back(wf);
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const float dp = std::hypot(static_cast<float>(x) + 0.5f - wf.poolX_, static_cast<float>(y) + 0.5f - wf.poolY_);
                if (dp <= wf.poolRadiusM_) {
                    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
                    in.terrain_[i] = (dp <= wf.poolRadiusM_ * 0.55f) ? CellTerrain::Water : CellTerrain::ShallowWater;
                    in.roof_[i] = CellRoof::None;
                    in.groundHeight_[i] = (dp <= wf.poolRadiusM_ * 0.55f) ? (in.waterTable_ - 1.5f) : (in.waterTable_ - 0.3f);
                }
            }
        }
    }

    // 5. Seed realistic ore veins inside rock cells
    colony::Rng oreRng(colony::splitMix64(seed ^ 0x4F524553ULL), 17);
    const OreKind oreTypes[5] = {OreKind::Steel, OreKind::Copper, OreKind::Silver, OreKind::Gold, OreKind::Jade};
    for (int lump = 0; lump < 24; ++lump) {
        const int sx = 8 + static_cast<int>(oreRng.below(static_cast<uint32_t>(size - 16)));
        const int sy = 8 + static_cast<int>(oreRng.below(static_cast<uint32_t>(size - 16)));
        const OreKind ok = oreTypes[lump % 5];
        const int rad = 2 + static_cast<int>(oreRng.below(3));
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                if (dx * dx + dy * dy <= rad * rad) {
                    const size_t i = static_cast<size_t>(sy + dy) * static_cast<size_t>(size) + static_cast<size_t>(sx + dx);
                    if (in.terrain_[i] == CellTerrain::Rock) {
                        in.oreKind_[i] = ok;
                    }
                }
            }
        }
    }

    return in;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr,
                     "Usage: cavegen_cli <seed> <out.json> [scenario|--dress-json FILE] [size] [rules.json] [props.json]\n"
                     "Scenarios: karst_mountain | abandoned_mine | working_mine_quarry | river_waterfall_cave | coastal_cenote\n");
        return 1;
    }

    uint64_t seed = 42;
    if (!caveCliParseU64(argv[1], seed)) {
        std::fprintf(stderr, "Invalid seed: %s\n", argv[1]);
        return 1;
    }
    const char* outPath = argv[2];
    std::string scenario = "karst_mountain";
    std::string dressJsonPath;
    int size = 128;
    std::string rulesPath = "../../../../data/defs/Rules/CaveRules.json";
    std::string propsPath = "../../../../data/defs/Rules/CaveRules.json";

    if (argc >= 5 && std::strcmp(argv[3], "--dress-json") == 0) {
        dressJsonPath = argv[4];
        scenario = "dress_json";
        if (argc >= 6) rulesPath = argv[5];
        if (argc >= 7) propsPath = argv[6];
    } else {
        if (argc >= 4) scenario = argv[3];
        if (argc >= 5) size = std::max(64, std::min(512, std::atoi(argv[4])));
        if (argc >= 6) rulesPath = argv[5];
        if (argc >= 7) propsPath = argv[6];
    }

    colony::caves::CaveRules rules;
    std::string err;
    if (!colony::caves::loadCaveRules(rulesPath, propsPath, rules, &err)) {
        std::fprintf(stderr, "Failed to load rules: %s\n", err.c_str());
        return 1;
    }

    colony::caves::CaveMapInput input;
    if (!dressJsonPath.empty()) {
        if (!colony::caves::loadDressJson(dressJsonPath, seed, input, &err)) {
            std::fprintf(stderr, "Failed to load dress-json: %s\n", err.c_str());
            return 1;
        }
        size = input.width_;
    } else {
        input = caveCliMakeScenario(scenario, seed, size);
    }

    const auto t0 = std::chrono::steady_clock::now();
    const colony::caves::CaveOutput output = colony::caves::generate(input, rules);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    const std::string json = colony::caves::toJson(output, rules, &input);
    std::ofstream ofs(outPath, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        std::fprintf(stderr, "Cannot open output file: %s\n", outPath);
        return 1;
    }
    ofs.write(json.data(), static_cast<std::streamsize>(json.size()));
    if (!ofs.good()) {
        std::fprintf(stderr, "Failed to write output file: %s\n", outPath);
        return 1;
    }

    int carvedCells = 0;
    for (const colony::caves::CaveZone z : output.cellZone_) {
        if (z != colony::caves::CaveZone::None) {
            ++carvedCells;
        }
    }

    std::printf("Generated %s (seed=%llu, %dx%d) in %.2f ms: carved=%d cells, features=%zu, entrances=%zu, "
                "pieces=%zu, lights=%zu, fog=%zu, hives=%zu -> %s\n",
                scenario.c_str(),
                static_cast<unsigned long long>(seed),
                output.width_, output.height_, ms, carvedCells,
                output.features_.size(),
                output.entrances_.size(),
                output.pieces_.size(),
                output.lights_.size(),
                output.fogVolumes_.size(),
                output.hiveSpots_.size(),
                outPath);
    return 0;
}
