// What the floating rocks wear (docs/design/sky-rocks.md).
#include "ColonySim/SkyDress.h"

#include "ColonySim/Random.h"
#include "ColonySim/SkyMesh.h"
#include "ColonySim/SkyRocks.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace colony {

namespace {

using SkyVec = std::array<float, 3>;

constexpr float kSkyHangOverM = 50.0f;  // nothing of a floating rock comes nearer the ground (sneed)
constexpr float kSkyTurn = 6.2831853f;

SkyVec skyAdd(const SkyVec& a, const SkyVec& b, float k) { return {a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k}; }
float skyDot(const SkyVec& a, const SkyVec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
SkyVec skyCross(const SkyVec& a, const SkyVec& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
SkyVec skyNorm(const SkyVec& a) {
    const float len = std::sqrt(skyDot(a, a));
    return len < 1.0e-6f ? SkyVec{0.0f, 0.0f, 1.0f} : SkyVec{a[0] / len, a[1] / len, a[2] / len};
}
float skyGap(const SkyVec& a, const SkyVec& b) {
    const SkyVec d = skyAdd(a, b, -1.0f);
    return std::sqrt(skyDot(d, d));
}

// Smooth noise along a line, -1 to 1.
float skyWaver(uint64_t seed, float t) {
    const float f = std::floor(t);
    const int64_t i = static_cast<int64_t>(f);
    const auto at = [&](int64_t k) { return static_cast<float>(splitMix64(seed ^ static_cast<uint64_t>(k) * 0x9E3779B97F4A7C15ULL) >> 40) * (2.0f / 16777216.0f) - 1.0f; };
    const float s = t - f;
    const float e = s * s * (3.0f - 2.0f * s);
    return at(i) + (at(i + 1) - at(i)) * e;
}

// Greenery comes in patches: 0 bare to 1 thick, over a dozen metres.
float skyPatch(uint64_t seed, const SkyVec& p, float cell) {
    float sum = 0.0f;
    const float gx = p[0] / cell;
    const float gy = p[1] / cell;
    const float gz = p[2] / cell;
    const int64_t ix = static_cast<int64_t>(std::floor(gx));
    const int64_t iy = static_cast<int64_t>(std::floor(gy));
    const int64_t iz = static_cast<int64_t>(std::floor(gz));
    for (int k = 0; k < 8; ++k) {
        const int dx = k & 1;
        const int dy = (k >> 1) & 1;
        const int dz = k >> 2;
        const auto share = [](float g, int64_t i, int d) {
            const float t = g - static_cast<float>(i);
            const float e = t * t * (3.0f - 2.0f * t);
            return d == 1 ? e : 1.0f - e;
        };
        uint64_t h = splitMix64(seed ^ static_cast<uint64_t>(ix + dx));
        h = splitMix64(h ^ static_cast<uint64_t>(iy + dy));
        h = splitMix64(h ^ static_cast<uint64_t>(iz + dz));
        sum += static_cast<float>(h >> 40) * (1.0f / 16777216.0f) * share(gx, ix, dx) * share(gy, iy, dy) * share(gz, iz, dz);
    }
    return sum;
}

struct SkySpot {
    SkyVec at{}, n{};
};

// Keeps things a distance apart.
class SkySpacing {
public:
    explicit SkySpacing(float cell) : cell_(cell) {}
    bool take(const SkyVec& p, float apart) {
        const int64_t x = static_cast<int64_t>(std::floor(p[0] / cell_));
        const int64_t y = static_cast<int64_t>(std::floor(p[1] / cell_));
        const int64_t z = static_cast<int64_t>(std::floor(p[2] / cell_));
        const int64_t reach = static_cast<int64_t>(std::ceil(apart / cell_));
        for (int64_t dz = -reach; dz <= reach; ++dz) {
            for (int64_t dy = -reach; dy <= reach; ++dy) {
                for (int64_t dx = -reach; dx <= reach; ++dx) {
                    for (const SkyVec& o : grid_[slot(x + dx, y + dy, z + dz)]) {
                        if (skyGap(p, o) < apart) {
                            return false;
                        }
                    }
                }
            }
        }
        grid_[slot(x, y, z)].push_back(p);
        return true;
    }

private:
    size_t slot(int64_t x, int64_t y, int64_t z) const {
        return static_cast<size_t>(splitMix64(static_cast<uint64_t>(x) * 73856093ULL ^ static_cast<uint64_t>(y) * 19349663ULL ^ static_cast<uint64_t>(z) * 83492791ULL) % grid_.size());
    }
    float cell_;
    std::vector<std::vector<SkyVec>> grid_ = std::vector<std::vector<SkyVec>>(4096);
};

class SkyDresser {
public:
    SkyDresser(const SkyRocks& rocks, const SkyDressRules& rules, int id, const std::function<float(float, float)>& landTop)
        : rocks_(rocks), rules_(rules), rock_(rocks.rock(id)), id_(id), landTop_(landTop), seed_(rocks.rockSeed(id)), rng_(splitMix64(seed_ ^ 0xD2E5u), 23) {}

    SkyDress run() {
        const float voxel = rock_.kind == SkyRockKind::Fragment ? std::max(0.15f, rock_.radiusM / 10.0f) : rock_.kind == SkyRockKind::Distant ? rock_.radiusM / 30.0f : 1.5f;
        const SkyMesh mesh = skyRockMesh(rocks_, id_, voxel);
        sample(mesh);
        if (spots_.empty()) {
            return std::move(out_);
        }
        if (rock_.kind == SkyRockKind::Distant) {
            forest();
            return std::move(out_);
        }
        scans();
        trees();
        green();
        roots();
        mist();
        return std::move(out_);
    }

private:
    float solid(const SkyVec& p) const { return rocks_.field(id_, rocks_.column(id_, p[0], p[1]), p[2]); }
    float lowest(float x, float y) const { return landTop_ ? landTop_(x, y) + kSkyHangOverM : -1.0e9f; }

    // Points spread evenly over the surface, in random order.
    void sample(const SkyMesh& mesh) {
        std::vector<float> sum;
        float area = 0.0f;
        for (size_t t = 0; t + 2 < mesh.index.size(); t += 3) {
            const SkyVec& a = mesh.position[mesh.index[t]];
            const SkyVec c = skyCross(skyAdd(mesh.position[mesh.index[t + 1]], a, -1.0f), skyAdd(mesh.position[mesh.index[t + 2]], a, -1.0f));
            area += 0.5f * std::sqrt(skyDot(c, c));
            sum.push_back(area);
        }
        area_ = area;
        if (sum.empty()) {
            return;
        }
        const size_t count = static_cast<size_t>(std::clamp(area * 2.2f, 60.0f, rock_.kind == SkyRockKind::Distant ? 6000.0f : 120000.0f));
        spots_.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            const size_t t = std::min(sum.size() - 1, static_cast<size_t>(std::lower_bound(sum.begin(), sum.end(), rng_.unit() * area) - sum.begin())) * 3;
            float u = rng_.unit();
            float v = rng_.unit();
            if (u + v > 1.0f) {
                u = 1.0f - u;
                v = 1.0f - v;
            }
            SkySpot s;
            for (size_t k = 0; k < 3; ++k) {
                s.at[k] = mesh.position[mesh.index[t]][k] * (1.0f - u - v) + mesh.position[mesh.index[t + 1]][k] * u + mesh.position[mesh.index[t + 2]][k] * v;
                s.n[k] = mesh.normal[mesh.index[t]][k] * (1.0f - u - v) + mesh.normal[mesh.index[t + 1]][k] * u + mesh.normal[mesh.index[t + 2]][k] * v;
            }
            s.n = skyNorm(s.n);
            spots_.push_back(s);
        }
    }

    // The face's direction over a few metres, not the ledge's under it.
    SkyVec broad(const SkyVec& p, float reach) const { return skyRockNormal(rocks_, id_, p[0], p[1], p[2], reach); }

    void scans() {
        if (rules_.faces == 0) {
            return;
        }
        // The great faces first, then what fills in between them, then blocks in the joints: three sizes of rock.
        const bool small = rock_.kind == SkyRockKind::Fragment;
        const float limit = rock_.radiusM * (small ? 1.5f : 0.85f);
        struct Pass {
            float least, most;  // a scan's size on the rock, metres
            float apart;        // to its own kind, as a share of its size
            float proud;
        };
        const Pass passes[3] = {{13.0f, 26.0f, 0.60f, 1.2f}, {6.0f, 13.0f, 0.62f, 0.5f}, {2.2f, 5.0f, 0.95f, 0.35f}};
        SkySpacing apart(4.0f);
        for (int stage = 0; stage < 3; ++stage) {
            const Pass& pass = passes[stage];
            SkySpacing own(std::max(2.0f, pass.least * 0.5f));
            for (const SkySpot& s : spots_) {
                if (s.n[2] > 0.55f || (stage == 2 && rng_.below(3) != 0)) {
                    continue;  // the tops and wide ledges carry soil
                }
                const size_t kind = rng_.below(static_cast<uint32_t>(rules_.faces));
                const float want = std::min(limit * (stage == 0 ? 1.0f : stage == 1 ? 0.7f : 0.4f), rng_.range(pass.least, pass.most));
                const float roll = rng_.unit();
                const bool mirrored = rng_.below(2) == 0;
                const float deep = rng_.range(0.85f, 1.15f);
                const float tall = rng_.range(0.92f, 1.1f);
                const float out = rng_.range(0.0f, pass.proud);
                const SkyDressRules::Scan& scan = rules_.scans[kind];
                const float size = std::sqrt(scan.w * scan.h);
                float scale = std::min(want / size, rules_.scanMax * (stage == 0 ? 1.6f : 1.0f));
                if (scale < (small ? 0.1f : stage == 2 ? 0.25f : rules_.scanMin * 0.6f) || (stage == 0 && (limit < pass.least || size * scale < pass.least * 0.8f))) {
                    continue;
                }
                const SkyVec n = broad(s.at, std::min(size * scale * 0.4f, rock_.radiusM * 0.3f));
                if (n[2] > 0.6f || skyDot(n, s.n) < 0.25f) {
                    continue;
                }
                // Upright on a wall; on the underside its own top points to the rock's middle, so the beds run on to the teeth.
                SkyVec up{0.0f, 0.0f, 1.0f};
                if (n[2] < -0.75f) {
                    up = skyNorm({rock_.x - s.at[0] + 0.01f, rock_.y - s.at[1], 0.0f});
                }
                SkyVec along = skyNorm(skyCross(up, n));
                along = skyNorm(skyAdd(along, skyCross(n, along), (roll - 0.5f) * 0.34f));
                up = skyNorm(skyCross(n, along));
                // Its corners' backs must be in the rock, or it would stand out over the air past an edge.
                const auto seated = [&](float by) {
                    for (int k = 0; k < 4; ++k) {
                        SkyVec c = skyAdd(s.at, along, ((k & 1) == 0 ? -0.42f : 0.42f) * scan.w * by);
                        c = skyAdd(skyAdd(c, up, (k < 2 ? -0.40f : 0.40f) * scan.h * by), n, -0.6f * (scan.back - scan.front) * by);
                        if (solid(c) < 0.0f) {
                            return false;
                        }
                    }
                    return true;
                };
                for (int k = 0; k < 2 && !seated(scale); ++k) {
                    scale *= 0.75f;
                }
                if (inFall(s.at, size * scale * 0.5f)) {
                    continue;
                }
                // The first two sizes cover the rock between them; the blocks go wherever they like.
                if (!seated(scale) || !(stage == 2 ? own : apart).take(s.at, size * scale * rules_.scanCover * pass.apart)) {
                    continue;
                }
                SkyPiece p;
                p.kind = static_cast<uint16_t>(kind);
                p.out = n;
                p.up = up;
                p.sx = mirrored ? -scale : scale;
                p.sy = scale * deep;
                p.sz = scale * tall;
                // Its middle on the rock, its face standing a little proud of it.
                p.at = skyAdd(skyAdd(s.at, up, -0.5f * scan.h * p.sz), n, scan.front * p.sy + out);
                out_.scans.push_back(p);
            }
        }
        // Loose blocks on the tops and wide ledges.
        for (const SkySpot& s : spots_) {
            if (s.n[2] < 0.7f || rules_.scans.size() == rules_.faces || rng_.unit() > 0.004f || !apart.take(s.at, 5.0f)) {
                continue;
            }
            SkyPiece p;
            p.kind = static_cast<uint16_t>(rules_.faces + rng_.below(static_cast<uint32_t>(rules_.scans.size() - rules_.faces)));
            const float bearing = rng_.unit() * kSkyTurn;
            p.up = skyNorm(skyAdd(s.n, {0.0f, 0.0f, 1.0f}, 1.0f));
            p.out = skyNorm(skyCross(p.up, skyNorm(skyCross({std::cos(bearing), std::sin(bearing), 0.0f}, p.up))));
            const float scale = std::min(rng_.range(0.35f, 0.9f), rock_.radiusM * 0.12f);
            p.sx = p.sy = p.sz = scale;
            p.at = skyAdd(s.at, p.up, -0.3f * rules_.scans[p.kind].h * scale);
            if (nearNest(s.at, 2.0f)) {
                continue;
            }
            out_.scans.push_back(p);
        }
    }

    bool nearNest(const SkyVec& p, float extra) const {
        return std::any_of(rocks_.nests().begin(), rocks_.nests().end(), [&](const SkyNest& n) {
            return n.rock == id_ && (n.x - p[0]) * (n.x - p[0]) + (n.y - p[1]) * (n.y - p[1]) < (n.radius + extra) * (n.radius + extra);
        });
    }
    bool inStream(const SkyVec& p) const {
        for (const SkyWater& f : rocks_.falls()) {
            if (f.rock != id_) {
                continue;
            }
            for (size_t i = 0; i < f.path.size(); ++i) {
                const float reach = i == 0 ? f.poolRadiusM : f.widthM * 0.5f;
                if ((f.path[i][0] - p[0]) * (f.path[i][0] - p[0]) + (f.path[i][1] - p[1]) * (f.path[i][1] - p[1]) < reach * reach && std::fabs(f.path[i][2] - p[2]) < 3.0f) {
                    return true;
                }
            }
        }
        return false;
    }

    // Where falling water leaves the rock: nothing stands in front of it for the first metres.
    bool inFall(const SkyVec& p, float reach) const {
        return std::any_of(rocks_.falls().begin(), rocks_.falls().end(), [&](const SkyWater& f) {
            const float side = -(p[0] - f.x) * f.ny + (p[1] - f.y) * f.nx;
            const float out = (p[0] - f.x) * f.nx + (p[1] - f.y) * f.ny;
            return f.rock == id_ && std::fabs(side) < f.widthM * 0.5f + reach * 0.75f && out > -3.0f && p[2] + reach > f.z - 0.6f && p[2] - reach < f.z + 0.5f;
        });
    }

    // In front of falling water, all the way down: nothing grows out into it.
    bool inWater(const SkyVec& p, float reach) const {
        return std::any_of(rocks_.falls().begin(), rocks_.falls().end(), [&](const SkyWater& f) {
            const float side = -(p[0] - f.x) * f.ny + (p[1] - f.y) * f.nx;
            const float out = (p[0] - f.x) * f.nx + (p[1] - f.y) * f.ny;
            return f.rock == id_ && std::fabs(side) < f.widthM * 0.6f + reach && out > -5.0f && p[2] < f.z + 6.0f && p[2] > f.z - f.dropM * 0.7f;
        });
    }

    bool plant(SkyDressRules::Group group, const SkyVec& at, const SkyVec& out, const SkyVec& up, float scale, uint32_t pick) {
        const auto [first, last] = rules_.group[static_cast<size_t>(group)];
        float whole = 0.0f;
        for (size_t i = first; i < last; ++i) {
            whole += rules_.plants[i].weight;
        }
        if (!(whole > 0.0f)) {
            return false;
        }
        float at01 = static_cast<float>(splitMix64(pick) >> 40) * (1.0f / 16777216.0f) * whole;
        size_t chosen = first;
        for (size_t i = first; i < last; ++i) {
            chosen = i;
            at01 -= rules_.plants[i].weight;
            if (at01 <= 0.0f) {
                break;
            }
        }
        SkyPiece p;
        p.kind = static_cast<uint16_t>(chosen);
        p.model = static_cast<uint8_t>(splitMix64(pick ^ 0x55u) % static_cast<uint64_t>(rules_.plants[chosen].models));
        p.group = static_cast<uint8_t>(group);
        p.at = at;
        p.out = out;
        p.up = up;
        p.sx = p.sy = p.sz = scale;
        out_.plants.push_back(p);
        return true;
    }

    void trees() {
        for (size_t i = 0; i < rocks_.trees().size(); ++i) {
            const SkyTree& t = rocks_.trees()[i];
            if (t.rock == id_) {
                const float yaw = t.yawDeg * kSkyTurn / 360.0f;
                if (plant(static_cast<SkyDressRules::Group>(t.kind), {t.x, t.y, t.z}, {std::cos(yaw), std::sin(yaw), 0.0f}, {0.0f, 0.0f, 1.0f}, t.scale, (static_cast<uint32_t>(t.pick) << 8) | t.kind)) {
                    out_.plants.back().tree = static_cast<int>(i);
                }
            }
        }
    }

    // A giant far off carries nothing but its forest, trees sized to be seen.
    void forest() {
        SkySpacing apart(12.0f);
        const float gap = std::max(11.0f, rock_.radiusM / 14.0f);
        for (const SkySpot& s : spots_) {
            // Down over the brow in tongues too, as on the near ones.
            const float upper = (s.at[2] - rocks_.beltM(id_)) / std::max(1.0f, rock_.topM - rocks_.beltM(id_));
            const bool face = s.n[2] < 0.62f;
            if ((face && (s.n[2] < -0.1f || skyPatch(seed_ ^ 0xD4A9u, s.at, rock_.radiusM * 0.22f) + 0.42f * (upper - 0.4f) < 0.5f)) || !apart.take(s.at, face ? gap * 0.45f : gap * 0.8f)) {
                continue;
            }
            const float bearing = rng_.unit() * kSkyTurn;
            plant(rng_.below(5) == 0 ? SkyDressRules::Giant : SkyDressRules::Canopy, s.at, {std::cos(bearing), std::sin(bearing), 0.0f}, {0.0f, 0.0f, 1.0f}, gap / (face ? 17.0f : 9.5f) * rng_.range(0.7f, 1.2f), rng_.next());
        }
    }

    void green() {
        const bool fragment = rock_.kind == SkyRockKind::Fragment;
        const float per = static_cast<float>(spots_.size()) / std::max(1.0f, area_);  // spots a square metre
        SkySpacing trunks(3.0f);
        SkySpacing brims(1.5f);
        SkySpacing hangs(2.0f);
        SkySpacing climbers(1.0f);
        SkySpacing drapes(1.5f);
        const float brow = rock_.topM - (rock_.topM - rocks_.beltM(id_)) * 0.75f;
        for (const SkySpot& s : spots_) {
            const float bearing = rng_.unit() * kSkyTurn;
            const float roll = rng_.unit();
            const uint32_t pick = rng_.next();
            const SkyVec level{std::cos(bearing), std::sin(bearing), 0.0f};
            const float patch = skyPatch(seed_ ^ 0x6EE4u, s.at, 9.0f);
            const float strands = skyPatch(seed_ ^ 0x4A46u, s.at, 7.0f);  // what hangs, hangs in bunches
            if (s.n[2] > 0.55f) {
                if (inStream(s.at) || nearNest(s.at, -1.6f) || (nearNest(s.at, 0.0f) && pick % 3u != 0u)) {
                    continue;
                }
                const bool top = s.at[2] > brow;
                const SkyVec up = skyNorm(skyAdd({0.0f, 0.0f, 1.0f}, s.n, 0.5f));
                if (roll * per < (top ? rules_.floorPerM2 : rules_.ledgePerM2) * std::min(1.0f, 0.45f + patch)) {
                    plant(top && !fragment ? SkyDressRules::Floor : SkyDressRules::Ledge, s.at, level, up, 0.7f + 0.7f * static_cast<float>(pick % 1000u) * 0.001f, pick);
                }
                // Little trees on ledges and on fragments; the walkable tops' are the sim's.
                if ((fragment ? rock_.radiusM > 2.0f : !top) && roll > 0.9f && patch > 0.38f && !inWater(s.at, 3.5f) && trunks.take(s.at, fragment ? 2.0f : 4.5f)) {
                    plant(SkyDressRules::Small, s.at, level, {0.0f, 0.0f, 1.0f}, fragment ? std::min(1.0f, 0.25f + rock_.radiusM * 0.11f) : 0.6f + 0.5f * patch, pick ^ 1u);
                }
                continue;
            }
            if (inWater(s.at, 0.4f)) {
                continue;
            }
            const float drop = s.at[2] - lowest(s.at[0], s.at[1]);
            // The forest doesn't end at the brow: bushes and saplings hold on down the upper faces in broad tongues, leaning out,
            // and leave the rock bare between them.
            const float upper = std::clamp((s.at[2] - rocks_.beltM(id_)) / std::max(1.0f, rock_.topM - rocks_.beltM(id_)), -0.5f, 1.0f);
            const float mantle = skyPatch(seed_ ^ 0xD4A9u, {s.at[0], s.at[1], s.at[2] * 0.45f}, 12.0f) + 0.42f * (upper - 0.55f) + 0.25f * std::max(0.0f, s.n[2]);
            if (s.n[2] > -0.35f && mantle > 0.56f && !inWater(s.at, 1.8f) && drapes.take(s.at, fragment ? 0.6f : 1.25f + 2.0f * std::max(0.0f, 0.75f - mantle))) {
                const float size = fragment ? std::min(0.9f, 0.3f + rock_.radiusM * 0.09f) : 0.75f + 0.85f * static_cast<float>(pick % 983u) * 0.001f;
                const SkyVec up = skyNorm(skyAdd({0.0f, 0.0f, 1.0f}, s.n, 0.75f));
                plant(SkyDressRules::Drape, skyAdd(s.at, s.n, -0.05f), level, up, size, pick);
                continue;
            }
            // Curtains over the brims: where the ground turns over the edge, or a bed stands out over open air.
            if (s.n[2] > 0.05f && drop > 6.0f && patch > 0.4f && roll * per < rules_.brimPerM * 0.8f) {
                const SkyVec flat = skyNorm({s.n[0], s.n[1], 0.0f});
                const SkyVec lip = skyAdd(s.at, flat, 0.35f);
                const SkyVec below{lip[0] + flat[0] * 0.5f, lip[1] + flat[1] * 0.5f, lip[2] - 2.5f};
                if (solid(below) < 0.2f && brims.take(s.at, 1.1f)) {
                    plant(SkyDressRules::Brim, lip, flat, {0.0f, 0.0f, 1.0f}, std::min(fragment ? 0.5f : 1.5f, (fragment ? 0.3f : 0.8f) + 0.6f * patch), pick);
                    continue;
                }
            }
            if (s.n[2] < 0.1f && drop > 13.0f && strands > 0.52f && roll * per * 100.0f < rules_.hangPer100 * (s.n[2] < -0.3f ? 1.4f : 0.8f) * 9.0f * (strands - 0.45f)) {
                const SkyVec below{s.at[0] + s.n[0] * 0.4f, s.at[1] + s.n[1] * 0.4f, s.at[2] - 3.0f};
                if (solid(below) < 0.0f && hangs.take(s.at, 1.2f)) {
                    const float size = fragment ? std::min(0.8f, 0.2f + rock_.radiusM * 0.1f) : 0.6f + 1.3f * (strands - 0.4f) * (0.5f + static_cast<float>(pick % 991u) * 0.001f) * 2.0f;
                    plant(SkyDressRules::Hang, skyAdd(s.at, s.n, -0.1f), level, {0.0f, 0.0f, 1.0f}, size, pick);
                    continue;
                }
            }
            // Ivy climbs the shaded, damp parts of the faces in sheets, thickest under the brims.
            const float high = std::clamp((s.at[2] - rock_.bottomM) / std::max(1.0f, rock_.topM - rock_.bottomM), 0.0f, 1.0f);
            const float sheet = skyPatch(seed_ ^ 0x1331u, s.at, 14.0f) + 0.35f * (high - 0.5f);
            if (s.n[2] > -0.5f && sheet > 0.51f && roll * per < rules_.wallPerM2 * 9.0f * (sheet - 0.46f) && climbers.take(s.at, 0.7f)) {
                const SkyVec flat = skyNorm({s.n[0], s.n[1], std::clamp(s.n[2], -0.2f, 0.2f)});
                const SkyVec up = skyNorm(skyCross(flat, skyNorm(skyCross({0.0f, 0.0f, 1.0f}, flat))));
                // As far up as there is rock behind it to hold on to.
                float room = 0.0f;
                while (room < 12.0f && solid(skyAdd(skyAdd(s.at, up, room + 0.8f), flat, -0.7f)) > 0.0f) {
                    room += 0.8f;
                }
                const float size = fragment ? 0.6f : 1.2f + 1.6f * static_cast<float>(pick % 997u) * 0.001f;
                if (room >= 0.8f && plant(SkyDressRules::Wall, skyAdd(s.at, s.n, 0.04f), flat, up, size, pick)) {
                    SkyPiece& p = out_.plants.back();
                    if (rules_.plants[p.kind].tallM * size > room + 0.4f) {
                        // Too little wall for it: ivy, that lies close, and no more than fits.
                        p.kind = static_cast<uint16_t>(rules_.group[SkyDressRules::Wall].first);
                        p.model = static_cast<uint8_t>(p.model % rules_.plants[p.kind].models);
                        p.sx = p.sy = p.sz = std::min(size, (room + 0.4f) / rules_.plants[p.kind].tallM);
                    }
                }
            }
        }
    }

    // One root: down over the face, round what stands out, then free into the air, thinner and thinner, forking.
    void root(SkyVec at, SkyVec dir, float length, float thick, uint64_t seed, int forks) {
        SkyStrand s;
        const float step = std::clamp(thick * 2.6f, 0.22f, 0.8f);
        const float floor = lowest(at[0], at[1]) + 1.0f;
        float free = 0.0f;
        const int n = static_cast<int>(length / step);
        for (int i = 0; i <= n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(std::max(1, n));
            const float r = thick * (1.0f - 0.82f * t * std::sqrt(t)) * (0.88f + 0.12f * skyWaver(seed ^ 5u, static_cast<float>(i) * 0.9f));
            s.path.push_back({at[0], at[1], at[2], std::max(0.012f, r)});
            if (at[2] < floor) {
                break;
            }
            const float along = static_cast<float>(i) * step;
            const float sway = free > 0.0f ? 0.22f : 0.75f;
            SkyVec want{dir[0] * 0.55f + sway * skyWaver(seed, along * 0.42f), dir[1] * 0.55f + sway * skyWaver(seed ^ 1u, along * 0.42f), -1.0f + 0.35f * skyWaver(seed ^ 2u, along * 0.3f)};
            want = skyNorm(want);
            const float turn = free > 0.0f ? 0.35f : 0.55f;
            dir = skyNorm(skyAdd({dir[0] * (1.0f - turn), dir[1] * (1.0f - turn), dir[2] * (1.0f - turn)}, want, turn));
            SkyVec to = skyAdd(at, dir, step);
            const float in = solid(to);
            if (in > -r * 0.7f) {
                // Pressed onto the rock, half sunk in.
                const SkyVec out = broad(to, 0.4f);
                to = skyAdd(to, out, std::min(1.2f, in + r * 0.7f));
                free = 0.0f;
            } else {
                free += step;
            }
            at = to;
            if (forks > 0 && i > n / 6 && i < n * 3 / 4 && (splitMix64(seed ^ static_cast<uint64_t>(i + 100)) & 0xFFu) < static_cast<uint64_t>(300.0f * step / std::max(4.0f, length) * 2.2f)) {
                --forks;
                const float side = kSkyTurn * static_cast<float>(splitMix64(seed ^ static_cast<uint64_t>(i)) >> 40) * (1.0f / 16777216.0f);
                root(at, skyNorm({std::cos(side), std::sin(side), -0.5f}), length * (1.0f - t) * 0.85f, r * 0.62f, splitMix64(seed ^ static_cast<uint64_t>(i * 7 + 3)), forks);
            }
        }
        if (s.path.size() > 3) {
            out_.strands.push_back(std::move(s));
        }
    }

    void roots() {
        const bool fragment = rock_.kind == SkyRockKind::Fragment;
        if (rock_.kind == SkyRockKind::Distant) {
            return;
        }
        SkySpacing apart(3.0f);
        const float whole = rock_.topM - rock_.bottomM;
        const int want = static_cast<int>(area_ * rules_.rootsPer100 * 0.01f) + (fragment ? 3 : 6);
        int made = 0;
        for (const SkySpot& s : spots_) {
            if (made >= want) {
                break;
            }
            const float high = (s.at[2] - rock_.bottomM) / whole;
            const float patch = skyPatch(seed_ ^ 0x7007u, s.at, 13.0f);
            const bool brim = s.n[2] > 0.15f && s.n[2] < 0.85f && high > 0.45f;
            const bool under = s.n[2] < -0.2f;
            if ((!brim && !under) || patch < 0.53f || inStream(s.at) || inWater(s.at, 1.0f) || !apart.take(s.at, fragment ? 0.4f : 0.9f)) {
                continue;
            }
            ++made;
            const float u = rng_.unit();
            const float thick = fragment ? 0.02f + 0.05f * u * u : 0.05f + 0.42f * u * u * u;
            const float length = fragment ? rock_.radiusM * rng_.range(0.8f, 2.4f) : std::min(whole * 0.85f, (brim ? 14.0f : 6.0f) + 34.0f * u + 10.0f * rng_.unit());
            root(skyAdd(s.at, s.n, -thick * 0.6f), skyNorm({s.n[0] + rng_.range(-0.9f, 0.9f), s.n[1] + rng_.range(-0.9f, 0.9f), -0.2f}), length, thick, rng_.next() | (static_cast<uint64_t>(rng_.next()) << 32), fragment ? 1 : 3);
        }
    }

    void mist() {
        if (rock_.kind == SkyRockKind::Fragment) {
            return;
        }
        const int banks = rock_.kind == SkyRockKind::Main ? 7 : 2;
        for (int i = 0; i < banks; ++i) {
            const float bearing = kSkyTurn * (static_cast<float>(i) + rng_.unit()) / static_cast<float>(banks);
            const float at = rock_.radiusM * rng_.range(0.35f, 1.0f);
            const bool low = i % 3 != 0;
            out_.mist.push_back({rock_.x + std::cos(bearing) * at, rock_.y + std::sin(bearing) * at,
                                 low ? rock_.bottomM + (rock_.topM - rock_.bottomM) * rng_.range(-0.05f, 0.3f) : rock_.topM - rng_.range(0.0f, 0.2f) * (rock_.topM - rock_.bottomM),
                                 rock_.radiusM * rng_.range(0.7f, 1.3f), rock_.radiusM * rng_.range(0.10f, 0.2f), rng_.range(0.12f, 0.3f)});
        }
        for (const SkyWater& f : rocks_.falls()) {
            if (f.rock == id_) {
                out_.mist.push_back({f.x + f.nx * 3.0f, f.y + f.ny * 3.0f, f.z - f.dropM * 0.98f, 7.0f + f.widthM * 3.0f, 14.0f + f.widthM * 4.0f, 0.45f});
            }
        }
    }

    const SkyRocks& rocks_;
    const SkyDressRules& rules_;
    const SkyRock rock_;
    int id_;
    const std::function<float(float, float)>& landTop_;
    uint64_t seed_;
    Rng rng_;
    float area_ = 0.0f;
    std::vector<SkySpot> spots_;
    SkyDress out_;
};

}  // namespace

SkyDressRules SkyDressRules::read(const DefDatabase& defs) {
    SkyDressRules r;
    const Def* d = defs.find("Rules", "SkyRocks");
    const Def* cliffs = defs.find("Rules", "CliffScans");
    if (d == nullptr || cliffs == nullptr || !d->has("dress")) {
        return r;
    }
    r.on = true;
    for (const char* list : {"dress.scans", "dress.loose"}) {
        for (size_t i = 0; i < d->count(list); ++i) {
            Scan s;
            s.name = d->textAt(list, i);
            const std::string at = "scans." + s.name;
            s.w = static_cast<float>(cliffs->numberAt((at + ".sizeM").c_str(), 0, 1.0));
            s.d = static_cast<float>(cliffs->numberAt((at + ".sizeM").c_str(), 1, 1.0));
            s.h = static_cast<float>(cliffs->numberAt((at + ".sizeM").c_str(), 2, 1.0));
            s.back = static_cast<float>(cliffs->number((at + ".backM").c_str(), 1.0));
            float sum = 0.0f;
            int n = 0;
            for (size_t k = 0; k < cliffs->count((at + ".front").c_str()); ++k) {
                const float v = static_cast<float>(cliffs->numberAt((at + ".front").c_str(), k, 0.0));
                if (v < 98.0f) {  // 99: no rock there
                    sum += v;
                    ++n;
                }
            }
            s.front = n > 0 ? sum / static_cast<float>(n) : 0.0f;
            r.scans.push_back(std::move(s));
        }
        r.faces = r.faces == 0 ? r.scans.size() : r.faces;
    }
    static constexpr const char* kNames[kGroups] = {"giant", "canopy", "mid", "small", "floor", "ledge", "wall", "brim", "hang", "drape"};
    for (size_t g = 0; g < kGroups; ++g) {
        const std::string list = std::string("dress.plants.") + kNames[g];
        r.group[g].first = r.plants.size();
        for (size_t i = 0; i < d->count(list.c_str()); ++i) {
            const std::string row = list + "." + std::to_string(i);
            Plant p;
            p.species = d->textAt(row.c_str(), 0);
            p.age = d->textAt(row.c_str(), 1);
            p.models = std::max(1, static_cast<int>(d->numberAt(row.c_str(), 2, 1.0)));
            p.weight = static_cast<float>(d->numberAt(row.c_str(), 3, 1.0));
            p.tallM = static_cast<float>(d->numberAt(row.c_str(), 4, 1.0));
            r.plants.push_back(std::move(p));
        }
        r.group[g].second = r.plants.size();
    }
    for (size_t k = 0; k < 3; ++k) {
        r.color[k] = static_cast<float>(d->numberAt("dress.look.color", k, 0.3));
    }
    for (const std::string& ore : d->keys("ore")) {
        std::array<float, 3> look{};
        for (size_t k = 0; k < 3; ++k) look[k] = static_cast<float>(d->numberAt(("ore." + ore + ".color").c_str(), k, 0.2));
        r.ores.emplace_back(ore, look);
    }
    const auto num = [&](const char* path, float fallback) { return static_cast<float>(d->number(path, static_cast<double>(fallback))); };
    r.pull = num("dress.look.pull", r.pull);
    r.scanCover = num("dress.scanCover", r.scanCover);
    r.scanMin = num("dress.scanScaleMin", r.scanMin);
    r.scanMax = num("dress.scanScaleMax", r.scanMax);
    r.floorPerM2 = num("dress.floorPerM2", r.floorPerM2);
    r.ledgePerM2 = num("dress.ledgePerM2", r.ledgePerM2);
    r.wallPerM2 = num("dress.wallPerM2", r.wallPerM2);
    r.brimPerM = num("dress.brimPerM", r.brimPerM);
    r.hangPer100 = num("dress.hangPer100M2", r.hangPer100);
    r.rootsPer100 = num("dress.rootsPer100M2", r.rootsPer100);
    return r;
}

SkyDress skyDress(const SkyRocks& rocks, const SkyDressRules& rules, int id, const std::function<float(float, float)>& landTop) {
    return SkyDresser(rocks, rules, id, landTop).run();
}

SkyDress skyRootDress(const SkyRocks& rocks, const SkyDressRules& rules) {
    SkyDress out;
    for (const SkyRoot& root : rocks.roots()) {
        Rng rng(splitMix64(root.seed), 29);
        const SkyVec chord = skyAdd(root.b, root.a, -1.0f);
        const float len = std::sqrt(skyDot(chord, chord));
        const SkyVec side = skyNorm(skyCross(chord, {0.0f, 0.0f, 1.0f}));
        const SkyVec lift = skyNorm(skyCross(side, chord));
        const auto middle = [&](float t) {
            SkyVec p = skyAdd(root.a, chord, t);
            p[2] -= root.sagM * 4.0f * t * (1.0f - t);
            // It never hangs quite true.
            p = skyAdd(p, side, len * 0.035f * skyWaver(root.seed ^ 1u, t * 3.0f) * std::sin(t * kSkyTurn * 0.5f));
            return p;
        };
        // A few stems wound round each other, spreading where they grip the rock.
        const int stems = 2 + static_cast<int>(rng.below(3));
        const int steps = std::max(8, static_cast<int>(len / 0.45f));
        const float turns = len / (root.radiusM * rng.range(16.0f, 26.0f)) * (rng.below(2) == 0 ? 1.0f : -1.0f);
        for (int k = 0; k < stems; ++k) {
            SkyStrand s;
            const float own = root.radiusM * (k == 0 ? 0.62f : rng.range(0.24f, 0.46f));
            const float phase = kSkyTurn * (static_cast<float>(k) / static_cast<float>(stems) + 0.1f * rng.unit());
            const uint64_t mine = splitMix64(root.seed ^ static_cast<uint64_t>(k + 17));
            for (int i = 0; i <= steps; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(steps);
                const float end = std::max(0.0f, 1.0f - std::min(t, 1.0f - t) * len / 3.0f);
                const float angle = phase + turns * kSkyTurn * t * 0.5f + 0.5f * skyWaver(mine, t * len * 0.3f);
                const float off = root.radiusM * (0.62f + 0.35f * skyWaver(mine ^ 3u, t * len * 0.25f) + 3.2f * end * end) * (k == 0 ? 0.5f : 1.0f);
                SkyVec p = skyAdd(skyAdd(middle(t), side, std::cos(angle) * off), lift, std::sin(angle) * off);
                s.path.push_back({p[0], p[1], p[2], own * (1.0f + 0.5f * end) * (0.9f + 0.16f * skyWaver(mine ^ 4u, t * len * 0.8f))});
            }
            out.strands.push_back(std::move(s));
        }
        // Thinner ones that went their own way across, so the bundle is a tangle.
        const int strays = 2 + static_cast<int>(root.radiusM * 8.0f);
        for (int k = 0; k < strays; ++k) {
            SkyStrand s;
            const float own = root.radiusM * rng.range(0.07f, 0.2f);
            const float wide = rng.range(0.8f, 2.6f) + root.radiusM * 2.0f;
            const float hangs = rng.range(-0.5f, 2.6f);
            const uint64_t mine = splitMix64(root.seed ^ static_cast<uint64_t>(k + 71));
            for (int i = 0; i <= steps; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(steps);
                SkyVec p = skyAdd(middle(t), side, wide * skyWaver(mine, t * len * 0.13f));
                p = skyAdd(p, lift, wide * 0.7f * skyWaver(mine ^ 1u, t * len * 0.15f));
                p[2] -= hangs * 4.0f * t * (1.0f - t);
                s.path.push_back({p[0], p[1], p[2], own * (0.85f + 0.2f * skyWaver(mine ^ 4u, t * len * 0.8f))});
            }
            out.strands.push_back(std::move(s));
        }
        // Lianas and hanging roots from it.
        const auto [first, last] = rules.group[SkyDressRules::Hang];
        const int hung = last > first ? static_cast<int>(len / 5.0f) : 0;
        for (int i = 0; i < hung; ++i) {
            const float t = rng.range(0.12f, 0.88f);
            const float bearing = rng.unit() * kSkyTurn;
            SkyPiece p;
            p.kind = static_cast<uint16_t>(first + rng.below(static_cast<uint32_t>(last - first)));
            p.model = static_cast<uint8_t>(rng.below(static_cast<uint32_t>(rules.plants[p.kind].models)));
            p.group = SkyDressRules::Hang;
            p.at = middle(t);
            p.out = {std::cos(bearing), std::sin(bearing), 0.0f};
            p.up = {0.0f, 0.0f, 1.0f};
            p.sx = p.sy = p.sz = rng.range(0.5f, 1.0f);
            out.plants.push_back(p);
        }
    }
    return out;
}

std::vector<float> skyStrandPlay(const SkyRocks& rocks, const SkyStrand& strand) {
    constexpr float kOnRockM = 0.35f;
    constexpr float kPlayPerM = 0.035f;
    constexpr float kPlayMost = 0.6f;
    const size_t n = strand.path.size();
    std::vector<float> play(n, 0.0f);
    std::vector<SkyRock> near;
    for (const SkyRock& rock : rocks.rocks()) {
        for (const std::array<float, 4>& p : strand.path) {
            if (std::hypot(p[0] - rock.x, p[1] - rock.y) < rock.radiusM + 1.0f && p[2] < rock.topM + 1.0f && p[2] > rock.bottomM - 1.0f) {
                near.push_back(rock);
                break;
            }
        }
    }
    const auto held = [&](size_t i) {
        const std::array<float, 4>& p = strand.path[i];
        for (const SkyRock& rock : near) {
            if (rocks.field(rock.id, rocks.column(rock.id, p[0], p[1]), p[2]) > -kOnRockM - p[3]) {
                return true;
            }
        }
        return false;
    };
    const auto step = [&](size_t a, size_t b) {
        return std::hypot(strand.path[a][0] - strand.path[b][0], strand.path[a][1] - strand.path[b][1], strand.path[a][2] - strand.path[b][2]);
    };
    float free = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        free = i == 0 || held(i) ? 0.0f : free + step(i, i - 1);  // the first point is where it grows from
        play[i] = free;
    }
    free = 1.0e6f;  // the far end hangs free unless it reaches rock
    for (size_t k = n; k-- > 0;) {
        free = play[k] <= 0.0f ? 0.0f : (k + 1 < n ? free + step(k, k + 1) : free);
        play[k] = std::min(kPlayMost, kPlayPerM * std::min(play[k], free)) / (1.0f + 8.0f * strand.path[k][3]);
    }
    return play;
}

}  // namespace colony
