#include "ColonySim/Map.h"

#include "ColonySim/Random.h"
#include "ColonySim/TerrainRules.h"
#include "TerrainField.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numbers>
#include <vector>

namespace colony {

namespace {

// D8 drainage. A strict descent has no cycles, so count upstream cells in one queue pass.
std::vector<uint8_t> terrainRulesDrain(int width, int height, const std::vector<float>& surface, float scale) {
    std::vector<int> next(surface.size(), -1);
    std::vector<uint8_t> incoming(surface.size());
    for (int y = 1; y < height - 1; ++y) {
        for (int x = 1; x < width - 1; ++x) {
            const int i = y * width + x;
            float best = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int j = i + dy * width + dx;
                    float drop = surface[i] - surface[j];
                    if (dx && dy) {
                        drop /= std::numbers::sqrt2_v<float>;
                    }
                    if (drop > best) {
                        best = drop;
                        next[i] = j;
                    }
                }
            }
            if (next[i] >= 0) {
                ++incoming[next[i]];
            }
        }
    }
    std::vector<int> queue;
    queue.reserve(surface.size());
    std::vector<int> area(surface.size(), 1);
    for (size_t i = 0; i < surface.size(); ++i) {
        if (!incoming[i]) {
            queue.push_back(static_cast<int>(i));
        }
    }
    for (size_t n = 0; n < queue.size(); ++n) {
        const int i = queue[n];
        const int j = next[i];
        if (j >= 0) {
            area[j] += area[i];
            if (--incoming[j] == 0) {
                queue.push_back(j);
            }
        }
        const float a = static_cast<float>(area[i] - 1);
        incoming[i] = static_cast<uint8_t>(255 * a / (scale + a));
    }
    // Soil water seeps across the one-cell flow paths. A separable tent filter
    // suppresses grid-aligned alternation without moving a channel's centre.
    std::vector<uint8_t> wet = incoming;
    for (int y = 1; y < height - 1; ++y) {
        for (int x = 1; x < width - 1; ++x) {
            const int i = y * width + x;
            const auto row = [&](int j) { return incoming[j - 1] + 2 * incoming[j] + incoming[j + 1]; };
            wet[i] = static_cast<uint8_t>((row(i - width) + 2 * row(i) + row(i + width)) / 16);
        }
    }
    return wet;
}

} // namespace

void Map::shapeTerrain(const TerrainRules& r, const std::vector<float>& rise) {
    const auto base = groundHeight_;
    std::vector<float> influence(base.size());
    std::vector<int> hills;
    const int w = width_;
    const int offsets[] = {-1, 1, -w, w};
    for (int y = 1; y < height_ - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            const int i = y * w + x;
            const int edge = std::min({x, y, w - x - 1, height_ - y - 1});
            float fade = terrainRamp(static_cast<float>(edge) / r.edgeFadeM);
            const bool range = !mountainDepth_.empty() && mountainDepth_[i] >= 0 && terrain_[i] == Terrain::Rock;
            if (!range) {
                if (rise[i] <= 0 || base[i] <= kHillGroundM || base[i] <= waterTable_ + r.waterBufferM) {
                    continue;
                }
                fade *= terrainRamp(std::min(rise[i], base[i] - kHillGroundM) / r.footFadeM);
                hills.push_back(i);
            }
            influence[i] = fade;
        }
    }
    // The original generator has already selected spillways. Pin their catchments, not just the lip.
    for (const auto& fall : waterfalls_) {
        const auto protect = [&](float px, float py, float radius) {
            const int reach = static_cast<int>(std::ceil(radius + r.streamFadeM));
            for (int y = std::max(0, static_cast<int>(py) - reach); y <= std::min(height_ - 1, static_cast<int>(py) + reach); ++y) {
                for (int x = std::max(0, static_cast<int>(px) - reach); x <= std::min(w - 1, static_cast<int>(px) + reach); ++x) {
                    const float d = std::hypot(static_cast<float>(x) + 0.5f - px, static_cast<float>(y) + 0.5f - py);
                    float& f = influence[y * w + x];
                    f = std::min(f, terrainRamp((d - radius) / r.streamFadeM));
                }
            }
        };
        protect(fall.poolX, fall.poolY, fall.poolRadiusM + r.streamBufferM);
        for (const auto& point : fall.path) {
            protect(point[0], point[1], r.streamBufferM);
        }
    }

    auto& z = groundHeight_;
    Rng rain(splitMix64(seed_ ^ 0x7261696eULL));
    const int drops = static_cast<int>(r.dropsPerCell * static_cast<float>(hills.size()));
    for (int n = 0; n < drops; ++n) {
        int i = hills[rain.below(static_cast<uint32_t>(hills.size()))];
        float load = 0;
        float water = 1;
        for (int step = 0; step < r.steps && influence[i] > 0; ++step) {
            int target = i;
            float grade = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int j = i + w * dy + dx;
                    float descent = z[i] - z[j];
                    if (dx && dy) {
                        descent /= std::numbers::sqrt2_v<float>;
                    }
                    if (descent > grade) {
                        target = j;
                        grade = descent;
                    }
                }
            }
            const float spare = r.capacity * grade * water - load;
            const float transfer = spare > 0 ? std::min(grade, r.erosion * spare) : r.deposition * spare;
            const float old = z[i];
            z[i] = std::clamp(old - transfer, base[i] - r.cutM, base[i] + r.fillM);
            load += old - z[i];
            water *= 1 - r.evaporation;
            if (i == target || influence[target] == 0 || (!mountainDepth_.empty() && mountainDepth_[target] >= 0)) {
                break;
            }
            i = target;
        }
    }
    for (int pass = 0; pass < r.creepPasses; ++pass) {
        for (int i : hills) {
            for (int offset : offsets) {
                const int j = i + offset;
                if (influence[j] > 0 && (mountainDepth_.empty() || mountainDepth_[j] < 0)) {
                    const float amount = r.creep * std::max(0.0f, z[i] - z[j] - r.talusGrade);
                    z[i] -= amount;
                    z[j] += amount;
                }
            }
        }
    }
    // Seed the drainage divides with broad variations in erodibility. Route
    // water before cutting channels so the flow follows continuous valleys.
    std::vector<float> surface = base;
    for (int i : hills) {
        const float basin = terrainNoise(seed_ ^ 0x72696c6cULL, i % w, i / w, r.basinSpanM);
        surface[i] += (2 * basin - 1) * r.rillM * influence[i];
    }
    for (size_t i = 0; i < surface.size(); ++i) {
        if (terrain_[i] == Terrain::Rock) {
            surface[i] += rockHeight_.empty() ? kRockBlockM : rockHeight_[i];
        }
    }
    runoff_ = terrainRulesDrain(w, height_, surface, r.flowScale);
    // Cut into concentrated flow. On the easing grade below, spread its
    // sediment over the channel margins instead of deepening the foot.
    for (int i : hills) {
        const float flow = static_cast<float>(runoff_[i]) / 255;
        const float grade = std::hypot(base[i + 1] - base[i - 1], base[i + w] - base[i - w]) / 2;
        const float fast = terrainRamp(grade / r.talusGrade);
        z[i] += flow * std::lerp(r.fanM, -r.rillM, fast);
    }
    std::vector<float> target = base;
    for (int i : hills) {
        const auto delta = [&](int j) { return z[j] - base[j]; };
        const auto row = [&](int j) { return delta(j - 1) + 2 * delta(j) + delta(j + 1); };
        const float change = (row(i - w) + 2 * row(i) + row(i + w)) / 16;
        target[i] += influence[i] * std::clamp(change, -r.cutM, r.fillM);
    }
    // Alternate sweep directions so cuts can migrate up a steep slope. Each
    // edit respects both the original edge and central-difference limits.
    surface = base;
    for (int pass = 0; pass < r.projectionPasses; ++pass) {
        for (size_t n = 0; n < hills.size(); ++n) {
            const int i = hills[pass % 2 ? hills.size() - n - 1 : n];
            float low = base[i] - r.cutM * influence[i];
            float high = base[i] + r.fillM * influence[i];
            for (int offset : offsets) {
                const int j = i + offset;
                const float limit = std::max(r.gradeLimit / std::numbers::sqrt2_v<float>, std::abs(base[i] - base[j]));
                low = std::max(low, surface[j] - limit);
                high = std::min(high, surface[j] + limit);
            }
            for (int offset : offsets) {
                const int j = i + offset;
                if (j < w || j >= w * (height_ - 1) || j % w == 0 || j % w == w - 1) {
                    continue;
                }
                const int across = std::abs(offset) == 1 ? w : 1;
                const float alongOld = base[i] - base[j + offset];
                const float crossOld = base[j + across] - base[j - across];
                const float crossNow = surface[j + across] - surface[j - across];
                const float budget = std::max(4 * r.gradeLimit * r.gradeLimit, alongOld * alongOld + crossOld * crossOld);
                const float limit = std::sqrt(std::max(0.0f, budget - crossNow * crossNow));
                low = std::max(low, surface[j + offset] - limit);
                high = std::min(high, surface[j + offset] + limit);
            }
            if (low < high) {
                surface[i] = std::clamp(target[i], low, high);
            }
        }
    }
    z = surface;
    for (size_t i = 0; i < z.size(); ++i) {
        if (terrain_[i] == Terrain::Rock) {
            surface[i] += rockHeight_.empty() ? kRockBlockM : rockHeight_[i];
        }
    }
    if (mountainDepth_.empty()) {
        return;
    }
    for (int i = w; i < w * (height_ - 1); ++i) {
        if (mountainDepth_[i] < 0 || terrain_[i] != Terrain::Rock || influence[i] == 0) {
            continue;
        }
        float drainage = static_cast<float>(runoff_[i]);
        float convexity = 0;
        for (int offset : offsets) {
            drainage += static_cast<float>(runoff_[i + offset]) / 4;
            convexity += surface[i] - surface[i + offset];
        }
        drainage /= 2 * 255;
        const float above = rockHeight_[i] - kRockBlockM;
        const float cliff = terrainRamp(above / r.cliffM);
        const float rib = 2 * terrainNoise(seed_, i % w, i / w, r.buttressSpanM) - 1;
        const float ridge = std::clamp(convexity / 4, 0.0f, 1.0f);
        const float cut = drainage * r.channelM;
        const float fold = terrainNoise(seed_ ^ 0x73707572ULL, i % w, i / w, r.spurSpanM);
        const float spur = 1 - 4 * std::abs(fold - 0.5f);
        const float relief = cliff * (rib * r.buttressM + ridge * r.ridgeM + spur * r.spurM) - cut * terrainRamp(above / r.talusM);
        // Debris catches on the lower apron where the steep wall gives way to a slope.
        const float fan = (1 - cliff) * std::min(r.talusM, cut);
        rockHeight_[i] = kRockBlockM + std::max(0.0f, above + influence[i] * (relief + fan));
    }

    // Smooth only along the exposed crest. Never interpolate across a
    // real cliff end, through a spillway or into a lower tier.
    const auto exposed = [&](int i) {
        return terrain_[i] == Terrain::Rock && mountainDepth_[i] >= 0 &&
               std::any_of(std::begin(offsets), std::end(offsets), [&](int step) { return terrain_[i + step] != Terrain::Rock; });
    };
    const auto raw = rockHeight_;
    const int reach = r.crestRadius;
    for (int y = reach + 1; y < height_ - reach - 1; ++y) {
        for (int x = reach + 1; x < w - reach - 1; ++x) {
            const int i = y * w + x;
            if (!exposed(i) || influence[i] == 0) {
                continue;
            }
            float sum = 0, weight = 0;
            for (int dy = -reach; dy <= reach; ++dy) {
                for (int dx = -reach; dx <= reach; ++dx) {
                    const int j = i + dy * w + dx;
                    const float delta = z[j] + raw[j] - (z[i] + raw[i]);
                    if (exposed(j) && std::abs(delta) < r.crestStepM) {
                        const float k = static_cast<float>((reach + 1 - std::abs(dx)) * (reach + 1 - std::abs(dy)));
                        sum += k * delta;
                        weight += k;
                    }
                }
            }
            rockHeight_[i] = std::max(kRockBlockM, raw[i] + influence[i] * sum / weight);
        }
    }
}

} // namespace colony
