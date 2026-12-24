// What the hive has grown over the walls, floors and ceilings of its lair (docs/design/insect-lair.md "What the hive grows").
#include "ColonySim/LairMesh.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace colony {

namespace {

using GrowthVec = std::array<float, 3>;

constexpr float kGrowthThick = 0.35f;     // the most it stands off a wall
constexpr float kGrowthHeadRoom = 2.35f;  // up to here nothing may reach into a walker's way
constexpr float kGrowthUnder = 0.07f;     // where it ends it goes this far under the earth's skin, so its edge is a line and not a lip

float growthHash(int x, int y, int z) {
    uint32_t h = static_cast<uint32_t>(x) * 1597334677u + static_cast<uint32_t>(y) * 3812015801u + static_cast<uint32_t>(z) * 2798796415u;
    h = (h ^ (h >> 15)) * 2246822519u;
    h = (h ^ (h >> 13)) * 3266489917u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

// Smooth noise, 0 to 1, in blobs of `size` metres.
float growthNoise(const GrowthVec& p, float size, int seed) {
    int cell[3];
    float f[3];
    for (size_t a = 0; a < 3; ++a) {
        const float q = p[a] / size;
        const float low = std::floor(q);
        const float t = q - low;
        cell[a] = static_cast<int>(low);
        f[a] = t * t * (3.0f - 2.0f * t);
    }
    float out = 0.0f;
    for (int k = 0; k < 8; ++k) {
        const int dx = k & 1;
        const int dy = (k >> 1) & 1;
        const int dz = (k >> 2) & 1;
        out += (dx != 0 ? f[0] : 1.0f - f[0]) * (dy != 0 ? f[1] : 1.0f - f[1]) * (dz != 0 ? f[2] : 1.0f - f[2]) *
               growthHash(cell[0] + dx + seed * 131, cell[1] + dy, cell[2] + dz);
    }
    return out;
}

float growthEase(float from, float to, float x) {
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

GrowthVec growthAdd(const GrowthVec& a, const GrowthVec& b, float t) { return {a[0] + b[0] * t, a[1] + b[1] * t, a[2] + b[2] * t}; }
GrowthVec growthLerp(const GrowthVec& a, const GrowthVec& b, float t) { return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t}; }
float growthDot(const GrowthVec& a, const GrowthVec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
GrowthVec growthCross(const GrowthVec& a, const GrowthVec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
GrowthVec growthUnit(const GrowthVec& a) {
    const float len = std::max(1.0e-6f, std::sqrt(growthDot(a, a)));
    return {a[0] / len, a[1] / len, a[2] / len};
}

// Where the hive lives, near a block: the nearer, the thicker its hide.
struct GrowthHeart {
    float x, y, reach, strong;
};

class GrowthField {
public:
    GrowthField(const InsectLair& lair, const CellRect& block) : lair_(lair) {
        const auto add = [&](float x, float y, float reach, float strong) {
            const float m = reach + 1.0f;
            if (x > static_cast<float>(block.minX) - m && x < static_cast<float>(block.minX + block.sizeX) + m && y > static_cast<float>(block.minY) - m &&
                y < static_cast<float>(block.minY + block.sizeY) + m) {
                hearts_.push_back(GrowthHeart{x, y, reach, strong});
            }
        };
        for (const LairProp& p : lair.props()) {
            if (p.cold) {
                continue;
            }
            switch (p.kind) {
                case LairPropKind::Mound: add(p.x, p.y, 8.0f, 1.0f); break;
                case LairPropKind::Eggs: add(p.x, p.y, 4.5f, 0.75f); break;
                case LairPropKind::Comb: add(p.x, p.y, 4.0f, 0.80f); break;
                case LairPropKind::Cocoon: add(p.x, p.y, 3.5f, 0.70f); break;
                case LairPropKind::Resin: add(p.x, p.y, 4.0f, 0.70f); break;
                case LairPropKind::Glow: add(p.x, p.y, 2.5f, 0.45f); break;
                default: break;
            }
        }
        for (const LairRoom& r : lair.rooms()) {
            const bool much = r.kind == LairRoomKind::Queen || r.kind == LairRoomKind::Brood || r.kind == LairRoomKind::Nursery;
            const float strong = r.kind == LairRoomKind::Queen ? 1.0f : much ? 0.75f : r.kind == LairRoomKind::Larder ? 0.6f : 0.35f;
            add(r.x, r.y, std::max(r.rx, r.ry) * 1.5f, strong);
        }
    }

    // How far the hive has taken a place over, 0 to 1.
    float cover(const GrowthVec& p) const {
        float bare = 1.0f;
        for (const GrowthHeart& h : hearts_) {
            const float d2 = (p[0] - h.x) * (p[0] - h.x) + (p[1] - h.y) * (p[1] - h.y);
            if (d2 < h.reach * h.reach) {
                bare *= 1.0f - h.strong * (1.0f - d2 / (h.reach * h.reach));
            }
        }
        const float in = growthEase(3.0f, 11.0f, lair_.pastSeam(p[0], p[1]));  // daylight keeps it off
        return in * std::min(1.0f, 0.30f + 0.85f * (1.0f - bare)) - 1.6f * lair_.cutAt(p[0], p[1]);  // torn off, or never grown on fresh earth
    }

    struct Sample {
        float height = 0.0f, rope = 0.0f, wet = 0.0f;
    };

    // Over the earth at `p`, whose way into the open is `n`.
    Sample at(const GrowthVec& p, const GrowthVec& n, float cover) const {
        Sample s;
        // Ropes run down the walls and over the ceiling; on the floor they spread every way.
        const float wall = 1.0f - growthEase(0.35f, 0.75f, std::abs(n[2]));
        const float bendX = growthNoise(p, 1.9f, 1) - 0.5f;
        const float bendY = growthNoise(p, 1.9f, 2) - 0.5f;
        const float bendZ = growthNoise(p, 1.9f, 3) - 0.5f;
        const GrowthVec q{p[0] + 1.5f * bendX, p[1] + 1.5f * bendY, p[2] * (1.0f - 0.62f * wall) + 1.3f * bendZ};
        const auto ridge = [](float v, float wide) { return growthEase(0.0f, 1.0f, 1.0f - std::abs(2.0f * v - 1.0f) / wide); };
        const float big = ridge(growthNoise(q, 1.75f, 4), 0.30f);
        const float mid = ridge(growthNoise(q, 0.80f, 5), 0.34f);
        const float small = ridge(growthNoise(q, 0.42f, 6), 0.42f);
        const float patch = growthNoise(p, 3.4f, 7) * 0.65f + growthNoise(p, 1.3f, 8) * 0.35f;
        // It has the place where cover beats the patches; ropes go on ahead of the hide.
        // Feet keep the middle of a floor bare: it comes in from the walls.
        const float trodden = 0.70f * growthEase(0.55f, 0.85f, n[2]) * growthEase(0.3f, 2.2f, lair_.in(p[0], p[1]));
        const float hide = growthEase(-0.10f, 0.16f, cover - trodden - patch * 0.95f);
        const float lead = growthEase(-0.34f, -0.02f, cover - trodden - patch * 0.95f);
        s.rope = std::max({big, 0.75f * mid, 0.45f * small});
        const float lump = growthNoise(p, 0.9f, 9);
        // Over people's heads it hangs in great folds.
        const float from = 2.3f + 2.2f * growthNoise({p[0], p[1], 0.0f}, 1.6f, 14);  // here lower, there higher: no line round the room
        const float high = growthEase(from, from + 1.8f, p[2] - lair_.floorAt(p[0], p[1])) * (1.0f - growthEase(0.3f, 0.7f, n[2]));
        const float over = hide * (0.045f + 0.05f * lump + 0.12f * high * lump) + lead * ((0.20f + 0.34f * high) * big + (0.085f + 0.09f * high) * mid + 0.035f * small);
        s.height = over - kGrowthUnder * (1.0f - std::max(hide, lead * std::max(big, 0.8f * mid)));
        s.wet = growthEase(0.50f, 0.68f, growthNoise(p, 2.3f, 10) * 0.7f + 0.3f * growthNoise(p, 0.7f, 11)) * growthEase(0.45f, 0.8f, cover);
        // The floor stays a floor: a film, except hard by the wall.
        const float deep = lair_.in(p[0], p[1]);
        const float floor = growthEase(0.55f, 0.85f, n[2]);
        if (floor > 0.0f) {
            const float most = 0.035f + 0.22f * (1.0f - growthEase(0.15f, 0.75f, deep));
            s.height = std::min(s.height, most + (kGrowthThick - most) * (1.0f - floor));
        }
        s.height = std::min(s.height, kGrowthThick * (1.0f + 0.9f * high));
        return s;
    }

    // Cut back where it would stand in a walker's way.
    float held(const GrowthVec& p, const GrowthVec& n, float height) const {
        if (height <= 0.02f || n[2] > 0.8f) {
            return height;
        }
        // Here to just over a head, there higher, or its lower edge would be a line round the room.
        const float room = kGrowthHeadRoom + 1.8f * growthNoise({p[0], p[1], 0.0f}, 1.1f, 15);
        for (int k = 0; k < 4; ++k) {
            const GrowthVec q = growthAdd(p, n, height);
            const float up = q[2] - lair_.floorAt(q[0], q[1]);
            const bool inWay = up < room && up > 0.05f && lair_.in(q[0], q[1]) > 0.22f;
            if (!inWay) {
                return height;
            }
            height *= 0.55f;
        }
        return std::min(height, 0.03f);
    }

private:
    const InsectLair& lair_;
    std::vector<GrowthHeart> hearts_;
};

struct GrowthBuilder {
    LairGrowth& out;

    uint32_t add(const GrowthVec& p, const GrowthVec& n, float thick, float rope, float wet) {
        out.mesh.position.push_back(p);
        out.mesh.normal.push_back(n);
        out.thick.push_back(std::clamp(thick / kGrowthThick, 0.0f, 1.0f));
        out.rope.push_back(rope);
        out.wet.push_back(wet);
        return static_cast<uint32_t>(out.mesh.position.size() - 1);
    }
};

// A tendon: a round, uneven string from `a` to `b` that hangs a little, spread out where it holds on.
struct GrowthTendon {
    GrowthVec a, b;
    float radius = 0.05f, sag = 0.2f;
    int seed = 0;

    GrowthVec at(float t) const {
        GrowthVec p = growthLerp(a, b, t);
        p[2] -= sag * 4.0f * t * (1.0f - t);
        return p;
    }
    float thick(float t) const {
        const float end = std::min(t, 1.0f - t);
        return radius * (0.62f + 2.3f * std::exp(-end * 15.0f) + 0.30f * (growthHash(static_cast<int>(t * 9.0f), seed, 3) - 0.5f));
    }
};

void growthTendon(GrowthBuilder& to, const GrowthTendon& t) {
    constexpr int kSides = 8;
    const float len = std::sqrt((t.a[0] - t.b[0]) * (t.a[0] - t.b[0]) + (t.a[1] - t.b[1]) * (t.a[1] - t.b[1]) + (t.a[2] - t.b[2]) * (t.a[2] - t.b[2]));
    const int rows = std::clamp(static_cast<int>(len / 0.20f), 8, 40);
    GrowthVec side = growthUnit(growthCross({t.b[0] - t.a[0], t.b[1] - t.a[1], t.b[2] - t.a[2]}, {0.13f, 0.31f, 0.94f}));
    const uint32_t first = static_cast<uint32_t>(to.out.mesh.position.size());
    for (int i = 0; i <= rows; ++i) {
        const float s = static_cast<float>(i) / static_cast<float>(rows);
        const GrowthVec p = t.at(s);
        const GrowthVec q = t.at(std::min(1.0f, s + 0.01f));
        const GrowthVec o = t.at(std::max(0.0f, s - 0.01f));
        const GrowthVec way = growthUnit({q[0] - o[0], q[1] - o[1], q[2] - o[2]});
        side = growthUnit(growthAdd(side, way, -growthDot(side, way)));
        const GrowthVec up = growthCross(way, side);
        const float r = t.thick(s);
        for (int k = 0; k < kSides; ++k) {
            static constexpr float kRing[kSides][2] = {{1.0f, 0.0f},  {0.7071f, 0.7071f},   {0.0f, 1.0f},  {-0.7071f, 0.7071f},
                                                       {-1.0f, 0.0f}, {-0.7071f, -0.7071f}, {0.0f, -1.0f}, {0.7071f, -0.7071f}};
            const GrowthVec n = growthAdd(growthAdd({0.0f, 0.0f, 0.0f}, side, kRing[k][0]), up, kRing[k][1]);
            const float lump = 0.82f + 0.36f * growthNoise(growthAdd(p, n, r), 0.16f, 12);
            to.add(growthAdd(p, n, r * lump), n, kGrowthThick * 0.8f, 0.9f, 0.35f);
        }
    }
    for (int i = 0; i < rows; ++i) {
        for (int k = 0; k < kSides; ++k) {
            const uint32_t a = first + static_cast<uint32_t>(i * kSides + k);
            const uint32_t b = first + static_cast<uint32_t>(i * kSides + (k + 1) % kSides);
            const uint32_t up = static_cast<uint32_t>(kSides);
            to.out.mesh.index.insert(to.out.mesh.index.end(), {a, b, b + up, a, b + up, a + up});
        }
    }
}

// A skin between two tendons, from their upper end (t = 0) down to a scalloped edge.
void growthFilm(GrowthBuilder& to, const GrowthTendon& l, const GrowthTendon& r, float reach) {
    constexpr int kAcross = 8;
    constexpr int kDown = 10;
    const uint32_t first = static_cast<uint32_t>(to.out.mesh.position.size());
    for (int i = 0; i <= kDown; ++i) {
        for (int k = 0; k <= kAcross; ++k) {
            const float u = static_cast<float>(k) / kAcross;
            const float edge = std::abs(2.0f * u - 1.0f);
            const float end = reach * (0.30f + 0.70f * edge * edge);  // hangs deepest along the tendons
            const float t = end * static_cast<float>(i) / kDown;
            const GrowthVec a = l.at(t);
            const GrowthVec b = r.at(t);
            GrowthVec p = growthLerp(a, b, u);
            p[2] -= 0.10f * 4.0f * u * (1.0f - u) * (t / std::max(0.05f, reach));
            const GrowthVec down{l.at(std::min(1.0f, t + 0.05f))[0] - a[0], l.at(std::min(1.0f, t + 0.05f))[1] - a[1], l.at(std::min(1.0f, t + 0.05f))[2] - a[2]};
            const GrowthVec n = growthUnit(growthCross({b[0] - a[0], b[1] - a[1], b[2] - a[2]}, down));
            p = growthAdd(p, n, 0.05f * (growthNoise(p, 0.35f, 13) - 0.5f));
            to.add(p, n, 0.02f, std::max(edge * edge, i == kDown ? 0.8f : 0.0f), 0.6f);
        }
    }
    for (int i = 0; i < kDown; ++i) {
        for (int k = 0; k < kAcross; ++k) {
            const uint32_t a = first + static_cast<uint32_t>(i * (kAcross + 1) + k);
            const uint32_t row = static_cast<uint32_t>(kAcross + 1);
            to.out.film.insert(to.out.film.end(), {a, a + 1, a + row + 1, a, a + row + 1, a + row});
        }
    }
}

// Tendons where a wall turns into a ceiling, in bunches with skins between them.
void growthBunches(GrowthBuilder& to, const InsectLair& lair, const GrowthField& field, const CellRect& block) {
    for (int y = block.minY; y < block.minY + block.sizeY; ++y) {
        for (int x = block.minX; x < block.minX + block.sizeX; ++x) {
            const float fx = static_cast<float>(x) + 0.5f;
            const float fy = static_cast<float>(y) + 0.5f;
            const float deep = lair.in(fx, fy);
            if (deep < 0.05f || deep > 0.95f) {
                continue;  // a cell along the wall
            }
            const float floor = lair.floorAt(fx, fy);
            const float cover = field.cover({fx, fy, floor + 2.0f});
            Rng rng(static_cast<uint64_t>(x) * 73856093ULL ^ static_cast<uint64_t>(y) * 19349663ULL, 29);
            if (rng.unit() > 0.15f * growthEase(0.45f, 0.95f, cover)) {
                continue;
            }
            const float gx = lair.in(fx + 0.5f, fy) - lair.in(fx - 0.5f, fy);
            const float gy = lair.in(fx, fy + 0.5f) - lair.in(fx, fy - 0.5f);
            const GrowthVec out = growthUnit({gx, gy, 0.0f});
            const GrowthVec along{-out[1], out[0], 0.0f};
            const int many = 3 + static_cast<int>(rng.below(4));
            const float span = rng.range(1.1f, 3.4f);
            std::vector<GrowthTendon> bunch;
            for (int k = 0; k < many; ++k) {
                GrowthTendon t;
                const float s = (static_cast<float>(k) - 0.5f * static_cast<float>(many - 1)) * rng.range(0.28f, 0.46f);
                // Its foot is on the wall over head height, its other end on the ceiling further in.
                GrowthVec foot = growthAdd({fx, fy, 0.0f}, along, s);
                for (int step = 0; step < 12 && lair.in(foot[0], foot[1]) > -0.12f; ++step) {
                    foot = growthAdd(foot, out, -0.12f);
                }
                const GrowthVec head = growthAdd(growthAdd({fx, fy, 0.0f}, along, s * rng.range(0.7f, 1.9f)), out, span * rng.range(0.75f, 1.2f));
                if (lair.in(head[0], head[1]) < 0.4f) {
                    continue;
                }
                const float roof = lair.ceilingAt(head[0], head[1]);
                const float low = lair.floorAt(foot[0], foot[1]) + kGrowthHeadRoom + rng.range(0.1f, 0.7f);
                if (roof - low < 0.35f || std::max(lair.cutAt(foot[0], foot[1]), lair.cutAt(head[0], head[1])) > 0.45f) {  // no room, or an end of it torn loose
                    continue;
                }
                t.a = {head[0], head[1], roof + 0.12f};
                t.b = {foot[0], foot[1], std::min(low, roof - 0.3f)};
                t.radius = rng.range(0.030f, 0.075f);
                const float flat = std::max(lair.floorAt(fx, fy) + kGrowthHeadRoom, t.b[2]);
                t.sag = std::clamp(0.5f * (0.5f * (t.a[2] + t.b[2]) - flat), 0.0f, rng.range(0.05f, 0.45f));
                t.seed = x * 31 + y * 7 + k;
                bool clear = true;
                for (int step = 0; step <= 10 && clear; ++step) {
                    const GrowthVec p = t.at(0.1f * static_cast<float>(step));
                    clear = lair.in(p[0], p[1]) < 0.2f || p[2] - 2.0f * t.radius > lair.floorAt(p[0], p[1]) + kGrowthHeadRoom - 0.15f;
                }
                if (clear) {
                    bunch.push_back(t);
                }
            }
            for (size_t k = 0; k < bunch.size(); ++k) {
                growthTendon(to, bunch[k]);
                if (k > 0 && rng.unit() < 0.7f) {
                    growthFilm(to, bunch[k - 1], bunch[k], rng.range(0.35f, 0.85f));
                }
            }
        }
    }
}

}  // namespace

LairGrowth lairGrowth(const InsectLair& lair, const CellRect& block, float voxel) {
    LairGrowth out;
    if (lair.empty()) {
        return out;
    }
    const LairMesh skin = lairMesh(lair, block, voxel);
    const GrowthField field(lair, block);
    const size_t count = skin.position.size();
    std::vector<GrowthField::Sample> samples(count);
    std::vector<GrowthVec> normals(count);
    std::vector<uint8_t> used(count, 0);
    for (const uint32_t i : skin.index) {
        used[i] = 1;
    }
    for (size_t i = 0; i < count; ++i) {
        if (used[i] == 0) {
            continue;
        }
        const GrowthVec& p = skin.position[i];
        const GrowthVec& n = skin.normal[i];
        const float cover = field.cover(p);
        GrowthField::Sample s = field.at(p, n, cover);
        s.height = field.held(p, n, s.height);
        // The slope of its surface, for the light: how its height changes to two sides.
        const GrowthVec side = growthUnit(growthCross(n, std::abs(n[2]) < 0.9f ? GrowthVec{0.0f, 0.0f, 1.0f} : GrowthVec{1.0f, 0.0f, 0.0f}));
        const GrowthVec up = growthCross(n, side);
        constexpr float kStep = 0.07f;
        GrowthVec tilted = n;
        for (const GrowthVec& w : {side, up}) {
            const float rise = field.at(growthAdd(p, w, kStep), n, cover).height - field.at(growthAdd(p, w, -kStep), n, cover).height;
            tilted = growthAdd(tilted, w, -std::clamp(rise / (2.0f * kStep), -1.6f, 1.6f));
        }
        normals[i] = growthUnit(tilted);
        samples[i] = s;
    }
    GrowthBuilder to{out};
    constexpr uint32_t kNone = 0xFFFFFFFFu;
    std::vector<uint32_t> made(count, kNone);
    for (size_t t = 0; t + 2 < skin.index.size(); t += 3) {
        const std::array<uint32_t, 3> tri{skin.index[t], skin.index[t + 1], skin.index[t + 2]};
        if (std::none_of(tri.begin(), tri.end(), [&](uint32_t i) { return samples[i].height > 0.0f; })) {
            continue;
        }
        for (const uint32_t i : tri) {
            if (made[i] == kNone) {
                const GrowthField::Sample& s = samples[i];
                made[i] = to.add(growthAdd(skin.position[i], skin.normal[i], s.height), normals[i], s.height, s.rope, s.wet);
            }
            out.mesh.index.push_back(made[i]);
        }
    }
    growthBunches(to, lair, field, block);
    return out;
}

}  // namespace colony
