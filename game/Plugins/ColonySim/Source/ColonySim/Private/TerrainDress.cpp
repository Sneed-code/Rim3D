#include "ColonySim/TerrainDress.h"

#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "TerrainField.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace colony {

namespace {

// Roles in kit.names. All dimensions here are measured mesh bounds, including leaves.
enum class TerrainDressKind : uint16_t {
    kOneA,
    kOneB,
    kFourA,
    kFourB,
    kFourC,
    kEight,
    kOuter,
    kInner,
    kFootA,
    kFootB,
    kLipA,
    kLipB,
    kSmall,
    kMedium,
    kLarge,
    kFallLipA,
    kFallLipB,
    kFallFaceA,
    kFallFaceB,
    kRimA,
    kRimB,
    kRimC,
    kBed,
    kCount
};

constexpr CellPos kTerrainDressDirs[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

float terrainDressUnit(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}
uint8_t terrainDressByte(float v) {
    return static_cast<uint8_t>(255 * terrainDressUnit(v));
}

bool terrainDressRock(const Map& map, CellPos c) {
    return map.onGround(c) && map.terrain(c) == Terrain::Rock;
}

// Match the four-cell mean used at each summit vertex, including where a ridge
// drops away on two sides. Only sample corners belonging to an existing rock.
float terrainDressCorner(const Map& map, int x, int y) {
    float total = 0;
    int count = 0;
    for (int v : {y - 1, y}) {
        for (int u : {x - 1, x}) {
            const CellPos cell{u, v};
            if (terrainDressRock(map, cell)) {
                total += map.groundHeight(cell) + map.rockHeight(cell);
                ++count;
            }
        }
    }
    return total / static_cast<float>(count);
}

struct TerrainDressSite {
    float top;
    float rock;
    int wetDist;
    int rockDist;
    float wall;
};

// Two box passes in each direction give a separable tent. Keep both
// passes in integer precision until the final normalization to bytes.
void terrainDressBlur(const std::vector<CellCover>& raw, int pitch, int radius, int w, int h, CellCover* dst, int dstStride) {
    using Channels = std::array<uint8_t, 6>;
    using Row = std::array<int, 6>;
    std::vector<Row> rows(static_cast<size_t>(w * (h + 2 * radius)));
    for (int y = 0; y < h + 2 * radius; ++y) {
        for (int x = 0; x < w; ++x) {
            Row& sum = rows[y * w + x];
            for (int k = -radius; k <= radius; ++k) {
                const auto v = std::bit_cast<Channels>(raw[y * pitch + x + radius + k]);
                for (size_t j = 0; j < sum.size(); ++j) {
                    sum[j] += v[j] * (radius + 1 - std::abs(k));
                }
            }
        }
    }
    const int weight = (radius + 1) * (radius + 1);
    const int divisor = weight * weight;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            Row sum{};
            for (int k = -radius; k <= radius; ++k) {
                const Row& v = rows[(y + radius + k) * w + x];
                for (size_t j = 0; j < sum.size(); ++j) {
                    sum[j] += v[j] * (radius + 1 - std::abs(k));
                }
            }
            Channels result{};
            for (size_t j = 0; j < sum.size(); ++j) {
                result[j] = static_cast<uint8_t>((sum[j] + divisor / 2) / divisor);
            }
            dst[y * dstStride + x] = std::bit_cast<CellCover>(result);
        }
    }
}

// A column is owned by the solid cell. Local +Y points into that cell. The back corners of a
// yawed rectangle need lateral clearance too, even where the column stands alone.
struct TerrainDressWriter {
    using enum TerrainDressKind;
    const Map& map;
    const TerrainRules& r;
    std::vector<TerrainPiece>& out;
    Rng rng;
    float tint = 0, wet = 0, shade = 0;

    void put(TerrainDressKind kind, float x, float y, float z, float yaw, float sx, float sy, float sz, bool mirror) {
        const float height = std::isfinite(map.waterTable()) ? z - map.waterTable() : z;
        const float exposure = terrainDressUnit(height / r.weatherM) * (1 - r.exposure) + (1 - shade) * r.exposure;
        out.push_back({static_cast<uint16_t>(kind), static_cast<uint8_t>(mirror), terrainDressByte(shade * r.faceMoss + wet * r.faceWet),
                       terrainDressByte(wet), terrainDressByte(exposure), terrainDressByte(tint + rng.range(-r.tintJitter, r.tintJitter)),
                       0, x, y, z, yaw, sx, sy, sz, 0});
    }

    // The first moment of the local solid mask estimates the inward normal.
    // Limit each stair's two half faces to its own quadrant, including jitter.
    float normalAngle(CellPos c, CellPos d) const {
        int along = 0, into = 0;
        for (int v = -r.normalRadius; v <= r.normalRadius; ++v) {
            for (int u = -r.normalRadius; u <= r.normalRadius; ++u) {
                if (terrainDressRock(map, {c.x + u, c.y + v})) {
                    along += u * d.y - v * d.x;
                    into -= u * d.x + v * d.y;
                }
            }
        }
        return std::atan2(static_cast<float>(along), static_cast<float>(std::max(1, into)));
    }

    void column(CellPos c, int side, float bottom, float top, float grade, const Waterfall* fall) {
        const auto d = kTerrainDressDirs[side];
        const float dx = static_cast<float>(d.x), dy = static_cast<float>(d.y);
        const float yaw = static_cast<float>(side * 90);
        const float x = static_cast<float>(c.x) + 0.5f + dx * 0.5f;
        const float y = static_cast<float>(c.y) + 0.5f + dy * 0.5f;
        const bool odd = (c.x + c.y) % 2 != 0;
        const CellPos left{c.x + d.y, c.y - d.x};
        const CellPos right{c.x - d.y, c.y + d.x};
        const bool interior = terrainDressRock(map, {c.x + d.x, c.y + d.y});
        bool outer = !interior && !terrainDressRock(map, left);
        bool inner = !interior && terrainDressRock(map, right) && terrainDressRock(map, {right.x + d.x, right.y + d.y});
        const bool mirror = !outer && !inner && rng.below(2);
        float z = bottom;
        if (fall && top > bottom + 0.58f) {
            // Replace the centre strip, never lay a second wall on top of it.
            wet = 1;
            const float sillX = x - dx * r.faceInsetM;
            const float sillY = y - dy * r.faceInsetM;
            const int count = static_cast<int>(std::ceil((top - 0.58f - z) / 4));
            for (int n = count; n > 0; --n) {
                const float h = (top - 0.58f - z) / static_cast<float>(n);
                put(n % 2 ? kFallFaceA : kFallFaceB, sillX, sillY, z, yaw, 0.5f, 1, h / 4, mirror);
                z += h;
            }
            const bool wide = terrainDressRock(map, left) && terrainDressRock(map, right);
            put(odd ? kFallLipB : kFallLipA, sillX, sillY, top, yaw, (wide ? 3.0f : 1.0f) / 4, (1 - r.faceInsetM) / 1.26f, 1, mirror);
            return;
        }

        constexpr float rad = std::numbers::pi_v<float> / 180;
        const float angle = std::clamp((interior ? 0 : normalAngle(c, d) / rad) + rng.range(-r.yawJitter, r.yawJitter), -45 + r.yawJitter,
                                       45 - r.yawJitter);
        const float sn = std::sin(angle * rad), cs = std::cos(angle * rad);
        const float skew = std::abs(sn);
        // Fit the full swept box (including leaves) in a rectangle of solid cells.
        // A diagonal has two edges per step. Offset their centres toward opposite
        // ends of the diagonal and give them a small shared strip.
        const bool deep = terrainDressRock(map, {c.x - d.x, c.y - d.y});
        const auto room = [&](CellPos n) {
            return terrainDressRock(map, n) && (!deep || terrainDressRock(map, {n.x - d.x, n.y - d.y})) ? 1.5f : 0.5f;
        };
        const float shift = (sn < 0 ? room(right) : room(left)) > 0.5f ? -sn / 2 : 0;
        const float lo = room(left) + shift;
        const float hi = room(right) - shift;
        const float back = deep ? 2.0f : 1.0f;
        constexpr float kKitDepth = 0.9f;
        const float span = (1 + r.overlapM + rng.range(-r.widthJitter, r.widthJitter)) / (cs + skew);
        const float width = std::min({span, 2 * ((sn > 0 ? lo : hi) - skew * kKitDepth / 2) / cs,
                                      2 * (std::min(lo, hi) - skew * r.faceInsetM) / cs, (back - 2 * r.faceInsetM) / std::max(skew, 0.5f)});
        const float recess = rng.unit() * r.insetRangeM * (cs - skew);
        const float front = r.faceInsetM + skew * width / 2 + recess;
        float clearance = (back - front - skew * width / 2) / cs;
        if (skew > 0) {
            clearance = std::min(clearance, ((sn > 0 ? lo : hi) - cs * width / 2) / skew);
        }
        float lean = 0;
        if (!interior && rng.unit() < r.leanChance) {
            const float pitch = rng.range(r.leanMinDeg, r.leanMaxDeg);
            const float drift = (top - bottom) * std::tan(pitch * rad);
            if (std::abs(shift) + drift * skew < 0.5f && drift <= r.insetRangeM && drift + kKitDepth <= clearance) {
                lean = pitch;
            }
        }
        const float depth = std::min(1 - rng.unit() * r.depthJitter, clearance / kKitDepth);
        const auto course = [&](TerrainDressKind kind, float nominal, float end) {
            const float drift = (z - bottom) * std::tan(lean * rad);
            float along = shift - drift * sn;
            float into = front + drift * cs;
            float spanM = width;
            // At alternating heights let the stone run past one joint. Limit
            // the extension by both bounding planes and the lateral rock
            // available, including the far end of the rotated back edge.
            if (kind == kLipA || kind == kLipB) {
                into -= recess;
            } else if (!interior && lean == 0 && kind <= kEight) {
                const float sign = rng.below(2) ? -1.0f : 1.0f;
                const float freeSide = (sign > 0 ? hi : lo) - cs * width / 2 - skew * (sn * sign > 0 ? r.faceInsetM : kKitDepth * depth);
                const float freeBack = back - front - width * skew / 2 - kKitDepth * depth * cs;
                const float extension = std::max(0.0f, std::min({rng.unit() * r.courseShiftM, 0.5f - r.faceInsetM - sign * shift,
                                                                 freeSide / (2 * cs), freeBack / (2 * std::max(skew, r.faceInsetM))}));
                along += sign * extension * cs;
                into += skew * extension;
                spanM += 2 * extension;
            }
            put(kind, x - dx * into - dy * along, y - dy * into + dx * along, z, yaw + angle, spanM, depth,
                (end - z) / nominal / std::cos(lean * rad), mirror);
            out.back().leanDeg = -lean;
            z = end;
        };

        if (!interior) {
            course(odd ? kFootB : kFootA, 1.2f, std::min(top, z + 1.2f));
        }
        const bool lip = !interior && grade <= r.lipGrade && top - z > 0.8f;
        const float end = lip ? top - 0.8f : top;
        // Even columns use limestone or flowstone in broad patches. Odd
        // neighbours have their own palette, also across chunk boundaries.
        const float patch = terrainNoise(map.seed(), c.x, c.y, r.patchSpanM);
        const auto four = odd ? kFourB : patch < 0.5f ? kFourA : kFourC;
        const auto one = odd ? kOneB : kOneA;
        TerrainDressKind last = kCount;
        while (end > z) {
            const float leftM = end - z;
            TerrainDressKind kind = four;
            float nominal = 4;
            if (last == kCount && leftM > 4 && rng.unit() < r.stagger) {
                kind = one;
                nominal = 1;
            } else if (outer || inner) {
                kind = outer ? kOuter : kInner;
                if (outer) {
                    outer = false;
                } else {
                    inner = false;
                }
            } else if (odd && last != kEight && leftM > 4 && (last == four || leftM >= 8)) {
                kind = kEight;
                nominal = 8;
            } else if (last == four && !odd && leftM > 2) {
                kind = patch < 0.5f ? kFourC : kFourA;
            } else if (last == four || (leftM <= 2 && last != one)) {
                kind = one;
                nominal = 1;
            }
            const float h = nominal * rng.range(1 - r.courseJitter, 1 + r.courseJitter);
            float next = leftM <= h + 1 ? end : z + h;
            if (inner && kind == kOuter) {
                next = std::min(next, z + leftM / 2);
            }
            course(kind, nominal, next);
            last = kind;
        }
        if (lip) {
            course(odd ? kLipB : kLipA, 0.8f, top);
        }
    }

    void boulder(CellPos c, float top, float strength, bool solid, bool crown = false) {
        const bool large = solid && rng.unit() < strength * r.largeChance;
        const float radius = large ? 0.637f : solid ? 0.488f : 0.277f;
        float room = 0.5f;
        if (large) {
            bool surrounded = true;
            for (int y = c.y - 1; y <= c.y + 1; ++y) {
                for (int x = c.x - 1; x <= c.x + 1; ++x) {
                    surrounded &= terrainDressRock(map, {x, y});
                }
            }
            if (surrounded) {
                room = 1.5f;
            }
        }
        const float scale = room > 0.5f ? r.clusterScale : 1;
        const float size = std::min(room / radius, scale * rng.range(r.scaleMin, r.scaleMax) * std::lerp(r.scaleMin, 1.0f, strength));
        float x = static_cast<float>(c.x) + 0.5f;
        float y = static_cast<float>(c.y) + 0.5f;
        bool supported = !crown;
        if (crown) {
            // The backing mesh is recessed at exposed edges. Only a vertex
            // surrounded by four rock cells retains its exact XYZ position.
            for (int v : {-1, 1}) {
                for (int u : {-1, 1}) {
                    if (terrainDressRock(map, {c.x + u, c.y}) && terrainDressRock(map, {c.x, c.y + v}) &&
                        terrainDressRock(map, {c.x + u, c.y + v})) {
                        const int px = c.x + (u > 0), py = c.y + (v > 0);
                        const float bed = terrainDressCorner(map, px, py);
                        if (!supported || bed < top) {
                            x = static_cast<float>(px);
                            y = static_cast<float>(py);
                            top = bed;
                            supported = true;
                        }
                    }
                }
            }
        }
        float bottom = top - r.sink * size;
        if (!solid) {
            // Bilinear ground stays above the lowest of the four corners over the entire footprint.
            const int x1 = std::min(map.width() - 1, c.x + 1), y1 = std::min(map.height() - 1, c.y + 1);
            const float low = std::min({top, map.groundHeight(x1, c.y), map.groundHeight(c.x, y1), map.groundHeight(x1, y1)});
            bottom = std::min(bottom, low + r.showM - 0.315f * size);
        }
        // Sequence PCG draws explicitly (argument evaluation order differs on MSVC).
        const bool mirrored = rng.below(2) != 0;
        const float yaw = rng.unit() * 360;
        put(large ? kLarge : solid ? kMedium : kSmall, x, y, bottom, yaw, size, size, size, mirrored);
        // Reject after sampling so a failed anchor never rerolls later walls.
        if (!supported) {
            out.pop_back();
        }
    }

    void pool(const Waterfall& f) {
        wet = 1;
        shade = 0;
        const int n = static_cast<int>(std::ceil(2 * std::numbers::pi_v<float> * f.poolRadiusM / r.rimSpacingM));
        for (int i = 0; i < n; ++i) {
            const float angle = 2 * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(n);
            const CellPos c{static_cast<int>(f.poolX + std::cos(angle) * f.poolRadiusM),
                            static_cast<int>(f.poolY + std::sin(angle) * f.poolRadiusM)};
            if (!map.onGround(c) || terrainDressRock(map, c)) {
                continue;
            }
            const float x = static_cast<float>(c.x) + 0.5f, y = static_cast<float>(c.y) + 0.5f;
            // Largest rim corner is sqrt(0.465^2 + 0.410^2) m from the pivot.
            const float scale = std::min(0.5f / 0.621f, rng.range(r.scaleMin, r.scaleMax));
            const float low = std::min(
                {map.groundHeight(c), map.groundHeight(c.x + 1, c.y), map.groundHeight(c.x, c.y + 1), map.groundHeight(c.x + 1, c.y + 1)});
            const float z = std::min(f.bottomM, low + r.showM - scale * 0.436f);
            put(static_cast<TerrainDressKind>(static_cast<int>(kRimA) + i % 3), x, y, z, rng.unit() * 360, scale, scale, scale, false);
        }
        // Lower the whole bed if a hand-dried cell or bridge would expose it.
        float z = f.bottomM;
        for (int y = static_cast<int>(f.poolY - f.poolRadiusM); y <= static_cast<int>(f.poolY + f.poolRadiusM) + 1; ++y) {
            for (int x = static_cast<int>(f.poolX - f.poolRadiusM); x <= static_cast<int>(f.poolX + f.poolRadiusM) + 1; ++x) {
                if (map.onGround({x, y}) && map.groundWalkable({x, y})) {
                    z = std::min(z, map.groundHeight(x, y) + r.showM);
                }
            }
        }
        put(kBed, f.poolX, f.poolY, z, 0, f.poolRadiusM / 5, f.poolRadiusM / 5, 1, false);
    }
};

} // namespace

void TerrainDress::build(const Map& map, const TerrainRules& rules, uint64_t seed) {
    rules_ = rules;
    seed_ = seed;
    width_ = map.width();
    height_ = map.height();
    nx_ = (width_ + kChunk - 1) / kChunk;
    ny_ = (height_ + kChunk - 1) / kChunk;
    revision_ = map.terrainRevision();
    chunks_.assign(static_cast<size_t>(nx_ * ny_), {});
    cover_.clear();
    if (std::min(width_, height_) < 192 || rules.names.size() != static_cast<size_t>(TerrainDressKind::kCount)) {
        return;
    }
    cover_.resize(static_cast<size_t>(width_ * height_));
    for (int cy = 0; cy < ny_; ++cy) {
        for (int cx = 0; cx < nx_; ++cx) {
            rebuild(map, cx, cy);
        }
    }
}

void TerrainDress::refresh(const Map& map) {
    if (revision_ == map.terrainRevision() || cover_.empty()) {
        return;
    }
    std::vector<uint8_t> dirty(chunks_.size());
    constexpr int block = Map::kUpperChunk;
    const int pitch = (width_ + block - 1) / block;
    const auto& revisions = map.terrainBlocks();
    for (size_t i = 0; i < revisions.size(); ++i) {
        if (revisions[i] <= revision_) {
            continue;
        }
        const int x = static_cast<int>(i) % pitch * block;
        const int y = static_cast<int>(i) / pitch * block;
        // One extra 16 m block covers the halo and all pool pieces.
        constexpr int reach = block;
        for (int cy = std::max(0, y - reach) / kChunk; cy <= std::min(height_ - 1, y + block - 1 + reach) / kChunk; ++cy) {
            for (int cx = std::max(0, x - reach) / kChunk; cx <= std::min(width_ - 1, x + block - 1 + reach) / kChunk; ++cx) {
                dirty[slot(cx, cy)] = 1;
            }
        }
    }
    for (size_t i = 0; i < dirty.size(); ++i) {
        if (dirty[i]) {
            rebuild(map, static_cast<int>(i) % nx_, static_cast<int>(i) / nx_);
        }
    }
    revision_ = map.terrainRevision();
}

CellCover TerrainDress::cover(CellPos c) const {
    if (cover_.empty() || c.level || c.x < 0 || c.y < 0 || c.x >= width_ || c.y >= height_) {
        return {};
    }
    return cover_[static_cast<size_t>(c.y * width_ + c.x)];
}

int TerrainDress::habitat(const std::string& plant) const {
    if (!cover_.empty()) {
        for (size_t i = 0; i < rules_.affinities.size(); ++i) {
            if (rules_.affinities[i].plant == plant) {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

float TerrainDress::commonality(int habitatIndex, CellCover weights) const {
    const auto& a = rules_.affinities[static_cast<size_t>(habitatIndex)];
    const int channels[] = {weights.fern, weights.moss, weights.grass, 255 - std::max(weights.bareRock, weights.scree)};
    return 1 + a.boost * static_cast<float>(channels[a.channel]) / 255;
}

void TerrainDress::rebuild(const Map& map, int cx, int cy) {
    auto& block = chunks_[slot(cx, cy)];
    block.pieces.clear();
    ++block.version;
    const auto& r = rules_;
    TerrainDressWriter writer{map, r, block.pieces, Rng(terrainSeed(seed_, cx, cy))};
    const int x0 = cx * kChunk, y0 = cy * kChunk;
    const int x1 = std::min(width_, x0 + kChunk), y1 = std::min(height_, y0 + kChunk);
    const int blur = r.blurRadius;
    const int pitch = kChunk + 2 * blur;
    std::vector<CellCover> raw(static_cast<size_t>(pitch * pitch));
    const int border = r.radius + blur;
    const int stride = kChunk + 2 * border;
    const float reach = static_cast<float>(r.radius);
    // Local distance transforms with a halo. No dependency on neighbour build order.
    std::vector<TerrainDressSite> sites(static_cast<size_t>(stride * stride));
    for (int v = 0; v < stride; ++v) {
        for (int u = 0; u < stride; ++u) {
            const int i = v * stride + u;
            const CellPos c{std::clamp(x0 + u - border, 0, width_ - 1), std::clamp(y0 + v - border, 0, height_ - 1)};
            const Terrain t = map.terrain(c);
            const bool water = t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh;
            const float rock = t == Terrain::Rock ? map.rockHeight(c) : 0;
            sites[i] = {map.groundHeight(c) + rock, rock, water ? 0 : r.radius, rock ? 0 : r.radius, rock};
        }
    }
    const auto relax = [&](int i, int j) {
        auto& a = sites[i];
        const auto& b = sites[j];
        a.wetDist = std::min(a.wetDist, b.wetDist + 1);
        if (b.rockDist + 1 < a.rockDist) {
            a.rockDist = b.rockDist + 1;
            a.wall = b.wall;
        }
    };
    for (int i = 0; i < stride * stride; ++i) {
        if (i >= stride) {
            relax(i, i - stride);
        }
        if (i % stride) {
            relax(i, i - 1);
        }
    }
    for (int i = stride * stride - 1; i >= 0; --i) {
        if (i + stride < stride * stride) {
            relax(i, i + stride);
        }
        if ((i + 1) % stride) {
            relax(i, i + 1);
        }
    }
    const float table = map.waterTable();
    for (int y = y0 - blur; y < y1 + blur; ++y) {
        for (int x = x0 - blur; x < x1 + blur; ++x) {
            const CellPos c{std::clamp(x, 0, width_ - 1), std::clamp(y, 0, height_ - 1)};
            const int i = (y - y0 + border) * stride + x - x0 + border;
            const auto& site = sites[i];
            const bool solid = site.rock > 0;
            const float dx = (sites[i + 1].top - sites[i - 1].top) / 2;
            const float dy = (sites[i + stride].top - sites[i - stride].top) / 2;
            const float grade = std::sqrt(dx * dx + dy * dy);
            const float steep = terrainDressUnit(grade / r.steepGrade);
            const float foot = solid ? 0 : 1 - static_cast<float>(site.rockDist) / reach;
            const float wall = terrainDressUnit(site.wall / r.fanHeightM);
            const float flow = static_cast<float>(map.runoff(c)) / 255;
            const bool hill = map.hillGround(c);
            // Read the cross section beyond a single rill. A valley holds
            // moisture even on bare stone, while convex ribs dry quickly.
            const bool range = site.rock > Map::kRockBlockM;
            float hollow = 0;
            if (range || hill) {
                const int k = std::min(r.radius, r.crestRadius);
                for (int step : {-1, 1, -stride, stride}) {
                    const auto& other = sites[i + k * step];
                    if ((other.rock > 0) == solid) {
                        hollow += (other.top - site.top) / 4;
                    }
                }
                hollow /= range ? r.ravineDepthM : r.gullyDepthM;
            }
            const float channel = hill || range ? terrainDressUnit(flow * r.gullyWet + hollow * r.ridgeDry) : 0;
            const float apron = hill && !solid ? channel * r.apronScree * (1 - terrainRamp(grade / r.talusGrade)) : 0;
            const float fan = std::max(terrainDressUnit(apron), foot * std::lerp(r.fanBase, 1.0f, wall));
            float sky = 0;
            if (site.rockDist < r.radius) {
                for (int step : {-1, 1, -stride, stride}) {
                    float horizon = 0;
                    for (int k = 1; k <= r.radius; ++k) {
                        const auto& nearSite = sites[i + step * k];
                        horizon = std::max(horizon, (nearSite.top - site.top) / static_cast<float>(k));
                    }
                    sky += terrainDressUnit(horizon / r.skyGrade);
                }
            }
            const float shade = terrainDressUnit(r.shadeGain * sky + r.aspectGain * dy / (1 + grade));
            const float depth = std::isfinite(table) ? site.top - table : r.highM;
            const float wet = terrainDressUnit(
                std::max(1 - static_cast<float>(site.wetDist) / reach, r.tableWet * terrainDressUnit(1 - depth / r.tableDepthM)) +
                std::max(flow * r.flowWet, channel));
            const float bare =
                terrainDressUnit(std::max(solid ? r.rockBase : 0.0f, steep) + r.highBare * terrainDressUnit(depth / r.highM));
            const float shelf = solid ? 1 - terrainRamp(grade / r.shelfGrade) : 1;
            const float moss = shelf * terrainDressUnit(shade + wet * r.wetMoss + foot * r.footMoss + channel * r.gullyMoss);
            const float fern = shelf * wet * std::lerp(1 - r.fernShade, 1.0f, shade);
            const float grass = shelf * (1 - bare) * (1 - r.grassShade * shade);
            raw[(y - y0 + blur) * pitch + x - x0 + blur] = {terrainDressByte(bare),  terrainDressByte(fan + steep * r.slopeScree),
                                                            terrainDressByte(moss),  terrainDressByte(fern),
                                                            terrainDressByte(grass), terrainDressByte(wet)};
            if (x < x0 || x >= x1 || y < y0 || y >= y1) {
                continue;
            }
            if (!solid && (fan <= 0 || !site.wetDist || writer.rng.unit() >= fan * r.fanChance)) {
                continue;
            }
            writer.tint = 0.5f + (terrainNoise(seed_, x, y, r.tintSpanM) - 0.5f) * r.tintContrast;
            writer.shade = shade;
            writer.wet = wet;
            if (!solid) {
                writer.boulder(c, site.top, fan, false);
                continue;
            }
            bool exposed = false;
            for (int side = 0; side < 4; ++side) {
                const auto d = kTerrainDressDirs[side];
                const CellPos next{x + d.x, y + d.y};
                if (!map.onGround(next)) {
                    continue;
                }
                const auto& neighbour = sites[i + d.x + d.y * stride];
                const float drop = site.top - neighbour.top;
                if (drop <= 0 || (neighbour.rock && drop < r.faceGrade)) {
                    continue;
                }
                float crown = site.top;
                if (neighbour.rock) {
                    // The exposed strip starts at the interpolated edge. Full-height
                    // feet and lips here would form rows of teeth up the slope.
                    const int u = x + (d.x > 0);
                    const int v = y + (d.y > 0);
                    const float edge = (terrainDressCorner(map, u, v) + terrainDressCorner(map, u + std::abs(d.y), v + std::abs(d.x))) / 2;
                    crown = std::min(crown, edge + r.slopeReliefM);
                    if (crown <= neighbour.top) {
                        continue;
                    }
                } else {
                    exposed = true;
                }
                const auto& back = sites[i - d.x - d.y * stride];
                const float summit = back.rock ? std::abs(site.top - back.top) : 0;
                const Waterfall* spill = nullptr;
                for (const auto& f : map.waterfalls()) {
                    if (static_cast<int>(f.x - f.nx * 0.5f) == x && static_cast<int>(f.y - f.ny * 0.5f) == y &&
                        static_cast<float>(d.x) == f.nx && static_cast<float>(d.y) == f.ny) {
                        spill = &f;
                    }
                }
                writer.shade = terrainDressUnit(shade + (1 - static_cast<float>(d.y)) * r.aspectGain);
                writer.wet = std::max(wet, 1 - static_cast<float>(neighbour.wetDist) / reach);
                writer.column(c, side, neighbour.top, crown, summit, spill);
            }
            const float patch = terrainNoise(seed_ ^ 0x63726167ULL, x, y, r.patchSpanM);
            const float cluster = terrainRamp((patch - r.clusterThreshold) / (1 - r.clusterThreshold));
            const float chance = exposed ? r.crownChance : grade > r.outcropGrade ? r.outcropChance * cluster : 0;
            if (writer.rng.unit() < chance) {
                writer.shade = shade;
                writer.wet = wet;
                // Interior centres sit on one of the two possible mesh
                // diagonals. Use the lower one for either triangulation.
                float bed = site.top;
                if (!exposed) {
                    bed = std::min(terrainDressCorner(map, x, y) + terrainDressCorner(map, x + 1, y + 1),
                                   terrainDressCorner(map, x + 1, y) + terrainDressCorner(map, x, y + 1)) / 2;
                }
                writer.boulder(c, bed, wall, true, exposed);
            }
        }
    }
    terrainDressBlur(raw, pitch, blur, x1 - x0, y1 - y0, cover_.data() + y0 * width_ + x0, width_);
    for (const auto& f : map.waterfalls()) {
        if (static_cast<int>(f.poolX) / kChunk == cx && static_cast<int>(f.poolY) / kChunk == cy) {
            writer.tint = terrainNoise(seed_, static_cast<int>(f.x), static_cast<int>(f.y), r.tintSpanM);
            writer.pool(f);
        }
    }
}

} // namespace colony
