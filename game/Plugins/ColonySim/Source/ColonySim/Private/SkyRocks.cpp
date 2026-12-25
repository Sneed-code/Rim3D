// Floating rocks and mountains (docs/design/sky-rocks.md): where they hang, their shape, and what lies on their tops.
#include "ColonySim/SkyRocks.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace colony {

namespace {

constexpr float kSkyNone = std::numeric_limits<float>::quiet_NaN();
constexpr float kSkyWalkStepM = 1.15f;  // a cell whose corners differ by more is too steep to walk
constexpr int kSkyMinTop = 60;          // cells: a smaller patch is no ground
constexpr float kSkyLandingM = 9.0f;    // the clearing kept for a craft on the biggest rock

uint64_t skyHash(uint64_t seed, int64_t x, int64_t y, int64_t z) {
    uint64_t h = splitMix64(seed ^ static_cast<uint64_t>(x));
    h = splitMix64(h ^ static_cast<uint64_t>(y));
    return splitMix64(h ^ static_cast<uint64_t>(z));
}

float skyUnit(uint64_t h) { return static_cast<float>(h >> 40) * (1.0f / 16777216.0f); }
float skyClamp01(float t) { return std::min(1.0f, std::max(0.0f, t)); }
float skySmooth(float t) { return t * t * (3.0f - 2.0f * t); }
float skyMix(float a, float b, float t) { return a + (b - a) * t; }

// Value noise in [0, 1).
float skyNoise2(uint64_t seed, float x, float y, float cell) {
    const float gx = x / cell;
    const float gy = y / cell;
    const float fx = std::floor(gx);
    const float fy = std::floor(gy);
    const int64_t ix = static_cast<int64_t>(fx);
    const int64_t iy = static_cast<int64_t>(fy);
    const float tx = skySmooth(gx - fx);
    const float ty = skySmooth(gy - fy);
    const auto at = [&](int64_t dx, int64_t dy) { return skyUnit(skyHash(seed, ix + dx, iy + dy, 0)); };
    return skyMix(skyMix(at(0, 0), at(1, 0), tx), skyMix(at(0, 1), at(1, 1), tx), ty);
}

float skyNoise3(uint64_t seed, float x, float y, float z, float cell) {
    const float gx = x / cell;
    const float gy = y / cell;
    const float gz = z / cell;
    const float fx = std::floor(gx);
    const float fy = std::floor(gy);
    const float fz = std::floor(gz);
    const int64_t ix = static_cast<int64_t>(fx);
    const int64_t iy = static_cast<int64_t>(fy);
    const int64_t iz = static_cast<int64_t>(fz);
    const float tx = skySmooth(gx - fx);
    const float ty = skySmooth(gy - fy);
    const float tz = skySmooth(gz - fz);
    const auto at = [&](int64_t dx, int64_t dy, int64_t dz) { return skyUnit(skyHash(seed, ix + dx, iy + dy, iz + dz)); };
    const float low = skyMix(skyMix(at(0, 0, 0), at(1, 0, 0), tx), skyMix(at(0, 1, 0), at(1, 1, 0), tx), ty);
    const float high = skyMix(skyMix(at(0, 0, 1), at(1, 0, 1), tx), skyMix(at(0, 1, 1), at(1, 1, 1), tx), ty);
    return skyMix(low, high, tz);
}

// A direction, evenly spread, without trigonometry (the same on every compiler).
std::array<float, 2> skyDirection(Rng& rng) {
    for (;;) {
        const float x = rng.range(-1.0f, 1.0f);
        const float y = rng.range(-1.0f, 1.0f);
        const float d = x * x + y * y;
        if (d > 0.01f && d <= 1.0f) {
            const float s = std::sqrt(d);
            return {x / s, y / s};
        }
    }
}

// How far down the underside is, 0 at the belt's edge to 1 in the middle: a short overhang, then in towards the teeth.
float skyUnder(float t) { return 0.26f * std::sqrt(t) + 0.74f * t; }

// How far beds and lumps can stand out of the outline.
float skyReach(float ledge, float rough) { return ledge * 1.6f + rough * 1.4f; }

float skyDist(float ax, float ay, float bx, float by) { return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }

float skyToPath(const std::vector<std::array<float, 2>>& path, float x, float y) {
    float best = 1.0e9f;
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        const float vx = path[i + 1][0] - path[i][0];
        const float vy = path[i + 1][1] - path[i][1];
        const float len = std::max(1.0e-6f, vx * vx + vy * vy);
        const float t = skyClamp01(((x - path[i][0]) * vx + (y - path[i][1]) * vy) / len);
        best = std::min(best, skyDist(x, y, path[i][0] + vx * t, path[i][1] + vy * t));
    }
    return best;
}

}  // namespace

SkyRockRules SkyRockRules::read(const DefDatabase& defs) {
    SkyRockRules r;
    const Def* d = defs.find("Rules", "SkyRocks");
    if (d == nullptr) {
        return r;
    }
    const auto num = [&](const char* path, float fallback) { return static_cast<float>(d->number(path, static_cast<double>(fallback))); };
    const auto whole = [&](const char* path, int fallback) { return static_cast<int>(d->integer(path, fallback)); };
    r.on = true;
    r.minMap = whole("minMapM", r.minMap);
    r.clearM = num("clearM", r.clearM);
    r.mainPerMap = num("main.radiusPerMapM", r.mainPerMap);
    r.mainMin = num("main.radiusMinM", r.mainMin);
    r.mainMax = num("main.radiusMaxM", r.mainMax);
    r.mainClearMin = num("main.clearMinM", r.mainClearMin);
    r.mainClearMax = num("main.clearMaxM", r.mainClearMax);
    r.awayMin = num("main.awayMinM", r.awayMin);
    r.awayMax = num("main.awayMaxM", r.awayMax);
    r.mainNests = whole("main.nests", r.mainNests);
    r.mainFalls = whole("main.falls", r.mainFalls);
    r.nearMin = whole("isles.nearMin", r.nearMin);
    r.nearMax = whole("isles.nearMax", r.nearMax);
    r.loosePer100Ha = num("isles.loosePer100Ha", r.loosePer100Ha);
    r.isleMin = num("isles.radiusMinM", r.isleMin);
    r.isleMax = num("isles.radiusMaxM", r.isleMax);
    r.gapMin = num("isles.gapMinM", r.gapMin);
    r.gapMax = num("isles.gapMaxM", r.gapMax);
    r.looseTopMax = num("isles.looseTopMaxM", r.looseTopMax);
    r.fragMin = whole("fragments.min", r.fragMin);
    r.fragMax = whole("fragments.max", r.fragMax);
    r.fragPer100Ha = num("fragments.per100Ha", r.fragPer100Ha);
    r.fragRadiusMin = num("fragments.radiusMinM", r.fragRadiusMin);
    r.fragRadiusMax = num("fragments.radiusMaxM", r.fragRadiusMax);
    r.townRimM = num("town.rimM", r.townRimM);
    r.townHeightMin = num("town.heightMin", r.townHeightMin);
    r.townHeightMax = num("town.heightMax", r.townHeightMax);
    r.townClearMin = num("town.clearMinM", r.townClearMin);
    r.townClearMax = num("town.clearMaxM", r.townClearMax);
    r.townAway = num("town.awayM", r.townAway);
    r.townFalls = whole("town.falls", r.townFalls);
    r.townCrags = whole("town.crags", r.townCrags);
    r.farCount = whole("distant.count", r.farCount);
    r.farNear = num("distant.nearM", r.farNear);
    r.farFar = num("distant.farM", r.farFar);
    r.farRadiusMin = num("distant.radiusMinM", r.farRadiusMin);
    r.farRadiusMax = num("distant.radiusMaxM", r.farRadiusMax);
    r.farLow = num("distant.lowM", r.farLow);
    r.farHigh = num("distant.highM", r.farHigh);
    for (const std::string& def : d->keys("ore")) {
        const std::string at = "ore." + def;
        Ore ore;
        ore.def = def;
        ore.mainLumps = num((at + ".mainLumps").c_str(), 0.0f);
        ore.isleLumps = num((at + ".isleLumps").c_str(), 0.0f);
        ore.sizeMin = whole((at + ".sizeMin").c_str(), 1);
        ore.sizeMax = whole((at + ".sizeMax").c_str(), 1);
        r.ores.push_back(std::move(ore));
    }
    return r;
}

// ---- The shape ------------------------------------------------------------------------------------------------------

// `height` is the whole of it, top to lowest tooth, about.
SkyRocks::Shape SkyRocks::makeShape(uint64_t seed, float x, float y, float radius, float height, SkyRockKind kind, float plateau, int crags) const {
    Shape s;
    s.seed = seed;
    s.size = radius;
    Rng rng(splitMix64(seed ^ 0x5B1Eu), 11);
    const bool big = kind == SkyRockKind::Main || kind == SkyRockKind::Distant;
    s.lobes.push_back({x, y, radius * rng.range(0.56f, 0.68f)});
    const int extra = big ? 4 + static_cast<int>(rng.below(3)) : kind == SkyRockKind::Isle ? 2 + static_cast<int>(rng.below(3)) : 1 + static_cast<int>(rng.below(2));
    for (int i = 0; i < extra; ++i) {
        const std::array<float, 2> dir = skyDirection(rng);
        const float r = radius * rng.range(0.26f, 0.48f);
        const float out = (radius - r) * rng.range(0.7f, 1.0f);
        s.lobes.push_back({x + dir[0] * out, y + dir[1] * out, r});
    }
    s.blend = radius * 0.28f;
    // Lengths that don't grow as fast as the rock: joints and beds of a 60 m rock are not twenty times a 3 m one's.
    const float scale = std::sqrt(radius / 40.0f);
    s.block = std::min(radius * 0.55f, 11.0f * scale * rng.range(0.85f, 1.2f));
    s.bedM = std::max(0.7f, 6.5f * scale);
    s.ledge = std::min(radius * 0.1f, 2.3f * scale);
    s.rough = std::min(radius * 0.1f, 1.7f * scale);
    s.brow = std::min(radius * 0.3f, 9.0f * scale);
    s.browDrop = std::min(height * 0.16f, 9.5f * scale) * rng.range(0.85f, 1.2f);
    s.dome = radius * rng.range(0.05f, 0.1f);
    s.roll = std::min(1.8f, radius * 0.05f);
    s.tiltX = rng.range(-0.12f, 0.12f);
    s.tiltY = rng.range(-0.12f, 0.12f);
    // The wall stands under the brow, then the underside runs in to the teeth.
    s.under = height * rng.range(0.58f, 0.72f);
    s.top = height;
    s.belt = s.under;
    if (plateau > 0.0f) {
        // An island for a town: one broad table, with spurs out past it, some of them crags that look over the roofs.
        s.plateau = plateau;
        s.dome = 0.0f;
        s.tiers.clear();
        s.lobes.assign(1, {x, y, radius});
        s.blend = radius * 0.2f;
        std::array<float, 2> dir = skyDirection(rng);
        const int spurs = crags + 3;
        for (int i = 0; i < spurs; ++i) {
            // Each a good way round from the last: two fifths of a turn and a bit, by turning the direction.
            const float r = radius * rng.range(0.24f, 0.36f);
            const float out = radius * rng.range(0.86f, 1.0f);
            s.lobes.push_back({x + dir[0] * out, y + dir[1] * out, r});
            if (i < crags) {
                s.tiers.push_back({x + dir[0] * (plateau + r * 0.75f), y + dir[1] * (plateau + r * 0.75f), r * 0.95f, radius * rng.range(0.16f, 0.3f), rng.range(3.0f, 6.0f) * scale});
            }
            const float c = -0.809f + rng.range(-0.08f, 0.08f);
            const float n = std::sqrt(1.0f - c * c);
            dir = {dir[0] * c - dir[1] * n, dir[0] * n + dir[1] * c};
        }
        return s;
    }
    if (big || (kind == SkyRockKind::Isle && rng.unit() < 0.5f)) {
        // Higher ground on part of the top, behind a step of cliff.
        const int tiers = big ? 1 + static_cast<int>(rng.below(2)) : 1;
        for (int i = 0; i < tiers; ++i) {
            const Lobe& on = s.lobes[rng.below(static_cast<uint32_t>(s.lobes.size()))];
            const float r = radius * rng.range(0.3f, 0.46f);
            const std::array<float, 2> dir = skyDirection(rng);
            s.tiers.push_back({on.x * 0.7f + x * 0.3f + dir[0] * radius * 0.15f, on.y * 0.7f + y * 0.3f + dir[1] * radius * 0.15f, r, radius * rng.range(0.13f, 0.3f), rng.range(2.5f, 5.0f) * scale});
        }
    }
    return s;
}

SkyRocks::Column SkyRocks::column(int id, float x, float y) const {
    const Shape& s = shapes_[static_cast<size_t>(id)];
    Column c;
    c.x = x;
    c.y = y;
    float d = 1.0e9f;
    for (const Lobe& lobe : s.lobes) {
        const float to = skyDist(x, y, lobe.x, lobe.y) - lobe.r;
        const float h = std::max(0.0f, s.blend - std::abs(d - to)) / s.blend;  // a soft union
        d = std::min(d, to) - h * h * s.blend * 0.25f;
    }
    const float middle = s.plateau > 0.0f ? skyDist(x, y, s.lobes[0].x, s.lobes[0].y) : 0.0f;
    if (d > s.size * 0.7f) {
        c.in = -d;
        c.plateau = s.top;
        return c;
    }
    const float ragged = s.plateau > 0.0f ? 0.55f : 1.0f;
    d -= (skyNoise2(s.seed ^ 1u, x, y, s.size * 0.62f) - 0.5f) * s.size * 0.34f * ragged;
    d -= (skyNoise2(s.seed ^ 2u, x, y, s.size * 0.21f) - 0.5f) * s.size * 0.13f * ragged;
    // Upright joints split the rock in blocks: each stands out, drops at the brow and hangs down by its own amount.
    // Three sizes of them, so the face has buttresses, ribs and cracks.
    float block = 0.0f;
    float drop = 0.0f;
    float hang = 0.0f;
    float shift = 0.0f;
    float bold = 0.0f;
    float cleft = 0.0f;
    float share = 1.0f;
    float span = s.block * 1.9f;
    for (uint64_t octave = 0; octave < 3; ++octave) {
        const float wobble = span * 0.35f;
        const float px = (x + (skyNoise2(s.seed ^ (20u + octave), x, y, span * 1.3f) - 0.5f) * wobble) / span;
        const float py = (y + (skyNoise2(s.seed ^ (30u + octave), x, y, span * 1.3f) - 0.5f) * wobble) / span;
        const float bx = std::floor(px);
        const float by = std::floor(py);
        float near = 1.0e9f;
        float next = 1.0e9f;
        uint64_t who = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const uint64_t h = skyHash(s.seed ^ (40u + octave), static_cast<int64_t>(bx) + dx, static_cast<int64_t>(by) + dy, 0);
                const float qx = bx + static_cast<float>(dx) + 0.15f + 0.7f * skyUnit(h);
                const float qy = by + static_cast<float>(dy) + 0.15f + 0.7f * skyUnit(splitMix64(h));
                const float to = skyDist(px, py, qx, qy);
                if (to < near) {
                    next = near;
                    near = to;
                    who = h;
                } else {
                    next = std::min(next, to);
                }
            }
        }
        const uint64_t mine = splitMix64(who ^ 0xB10Cu);
        block += (skyUnit(mine) - 0.45f) * share * span * 0.42f;
        drop += (skyUnit(splitMix64(mine)) - 0.25f) * share;
        hang += (skyUnit(splitMix64(mine ^ 7u)) - 0.5f) * share;
        shift += (skyUnit(splitMix64(mine ^ 8u)) - 0.5f) * share;  // the beds don't line up from block to block
        bold += (skyUnit(splitMix64(mine ^ 9u)) - 0.5f) * share;
        const float gap = skyClamp01((next - near) / 0.22f);
        cleft = std::max(cleft, (1.0f - skySmooth(gap)) * (0.45f + 0.55f * share));
        share *= 0.5f;
        span *= 0.45f;
    }
    c.cleft = cleft;
    c.in = -d + block - cleft * s.block * 0.17f;
    c.browDrop = s.browDrop * std::max(0.35f, 1.0f + 0.55f * drop);
    // Great teeth, then the blocks' own.
    c.depth = s.under * std::max(0.25f, 0.86f + 0.55f * hang + 1.1f * (skyNoise2(s.seed ^ 5u, x, y, s.size * 0.42f) - 0.5f));
    c.ledge = std::max(0.12f, 0.75f + 1.3f * bold);
    c.bed = shift * s.bedM * 0.9f + (x * s.tiltX + y * s.tiltY) + (skyNoise2(s.seed ^ 3u, x, y, s.size * 0.4f) - 0.5f) * s.bedM * 0.8f + (skyUnit(skyHash(s.seed, 5, 5, 5))) * s.bedM;
    const float inland = skyClamp01(-d / s.size);
    float plateau = s.top - s.dome + s.dome * 1.6f * skySmooth(skyClamp01(inland * 1.7f));
    plateau += (skyNoise2(s.seed ^ 4u, x, y, std::max(6.0f, s.size * 0.24f)) - 0.5f) * 2.0f * s.roll;
    for (const Tier& tier : s.tiers) {
        const float edge = tier.r + (skyNoise2(s.seed ^ 6u, x, y, tier.r * 0.5f) - 0.5f) * tier.r * 0.7f - skyDist(x, y, tier.x, tier.y) + block * 0.5f - cleft * 1.2f;
        plateau += tier.h * skySmooth(skyClamp01(edge / tier.edge));
    }
    if (s.plateau > 0.0f) {
        // The town's ground: level to a finger's breadth, so that nothing on it hangs or sinks, and rock enough under all of it whatever the joints do.
        c.in = std::max(c.in, s.plateau + s.brow + 1.5f - middle);
        const float flat = s.top + (skyNoise2(s.seed ^ 15u, x, y, 19.0f) - 0.5f) * 0.04f;
        plateau = skyMix(flat, plateau, skySmooth(skyClamp01((middle - s.plateau - 0.5f) / 9.0f)));
    }
    for (const Groove& g : s.grooves) {
        const float to = skyToPath(g.path, x, y);
        const float bed = std::max(skyClamp01(1.5f - to / g.half), skyClamp01(1.4f - skyDist(x, y, g.path.front()[0], g.path.front()[1]) / g.pool));
        plateau -= 0.95f * skySmooth(skyClamp01(bed));
        // The water has worn the lip back.
        c.in -= 1.6f * skySmooth(skyClamp01(1.6f - to / g.half)) * skyClamp01(1.0f - c.in / s.brow);
    }
    c.plateau = plateau;
    return c;
}

float SkyRocks::field(int id, const Column& c, float z) const {
    const Shape& s = shapes_[static_cast<size_t>(id)];
    const float reach = skyReach(s.ledge, s.rough);
    if (c.in < -reach) {
        return c.in + reach * 0.5f;
    }
    float in = c.in;
    // Beds stand out and are cut back in turn down the face, and the rock is lumpy; not on the walking ground.
    const float face = skyClamp01((c.plateau - c.browDrop * 0.35f - z) / (c.browDrop * 0.6f + 0.5f));
    if (face > 0.0f) {
        const float b = (z + c.bed) / s.bedM;
        const float under = std::floor(b);
        const int64_t i = static_cast<int64_t>(under);
        float t = b - under;
        // Beds of uneven thickness: the split inside each cell moves.
        const float split = 0.3f + 0.4f * skyUnit(skyHash(s.seed ^ 8u, i, 1, 0));
        const bool upper = t > split;
        t = upper ? (t - split) / (1.0f - split) : t / split;
        const float out = skyUnit(skyHash(s.seed ^ 9u, i, upper ? 1 : 0, 0));
        const float notch = 1.0f - skySmooth(skyClamp01(t / 0.22f));  // each bed is undercut at its foot
        in += face * s.ledge * c.ledge * ((out - 0.5f) * 1.5f - 0.75f * notch);
        in += face * s.rough * 2.0f * (skyNoise3(s.seed ^ 10u, c.x, c.y, z * 0.7f, s.block * 0.55f) - 0.5f);
        in += face * s.rough * 0.8f * (skyNoise3(s.seed ^ 11u, c.x, c.y, z, s.block * 0.19f) - 0.5f);
    }
    if (in <= 0.0f) {
        return in;
    }
    const float q = 1.0f - skyClamp01(in / s.brow);
    const float top = c.plateau - c.browDrop * q * q;
    const float t = skyClamp01(in / s.thick);
    const float bottom = s.belt - c.depth * skyUnder(t) + c.cleft * s.block * 0.5f * skyClamp01(in / s.block);
    return std::min(in, std::min((top - z) * 0.75f, (z - bottom) * 0.6f));
}

float SkyRocks::surfaceTop(int id, const Column& c, float from) const {
    const Shape& s = shapes_[static_cast<size_t>(id)];
    if (c.in < -skyReach(s.ledge, s.rough)) {
        return kSkyNone;
    }
    if (c.in >= s.brow + 0.01f && from >= c.plateau) {
        return c.plateau;  // the ledges don't reach the open top
    }
    const SkyRock& r = rock(id);
    float z = std::min(from, c.plateau + 0.01f);
    float step = std::min(0.5f, s.bedM * 0.12f);
    if (field(id, c, z) > 0.0f) {
        // It starts inside: the surface over it.
        while (z < r.topM + 1.0f && field(id, c, z) > 0.0f) {
            z += step;
        }
        z = std::min(z, r.topM + 1.0f);
    } else {
        while (field(id, c, z) <= 0.0f) {
            z -= step;
            if (z < r.bottomM - 1.0f) {
                return kSkyNone;
            }
        }
        z += step;
    }
    float in = z - step;
    float out = z;
    for (int i = 0; i < 10; ++i) {
        const float mid = 0.5f * (in + out);
        (field(id, c, mid) > 0.0f ? in : out) = mid;
    }
    return in;
}

int SkyRocks::addRock(Shape shape, SkyRockKind kind) {
    const int id = static_cast<int>(shapes_.size());
    SkyRock r;
    r.id = id;
    r.kind = kind;
    r.x = shape.lobes[0].x;
    r.y = shape.lobes[0].y;
    shapes_.push_back(std::move(shape));
    std::vector<SkyRock>& list = kind == SkyRockKind::Distant ? distant_ : rocks_;
    Shape& s = shapes_.back();
    // Look it over: how thick it is, how far it reaches and how low.
    const float span = s.size * 1.45f;
    const int steps = kind == SkyRockKind::Fragment ? 14 : 40;
    const float step = 2.0f * span / static_cast<float>(steps);
    std::vector<Column> columns;
    float thick = 0.0f;
    float high = 0.0f;
    for (int j = 0; j <= steps; ++j) {
        for (int i = 0; i <= steps; ++i) {
            const Column c = column(id, r.x - span + step * static_cast<float>(i), r.y - span + step * static_cast<float>(j));
            if (c.in > -skyReach(s.ledge, s.rough)) {
                thick = std::max(thick, c.in);
                r.radiusM = std::max(r.radiusM, skyDist(c.x, c.y, r.x, r.y) + step);
                high = std::max(high, c.plateau);
                columns.push_back(c);
            }
        }
    }
    s.thick = std::max(0.3f, thick * 0.95f);
    float low = s.belt;
    for (const Column& c : columns) {
        const float t = skyClamp01((c.in + skyReach(s.ledge, s.rough)) / s.thick);
        low = std::min(low, s.belt - c.depth * skyUnder(t));
    }
    r.topM = high + s.roll * 0.3f;
    r.bottomM = low - 0.5f;
    list.push_back(r);
    return id;
}

// ---- Asking about them ----------------------------------------------------------------------------------------------

float SkyRocks::topAt(float x, float y, float belowZ) const {
    float best = kSkyNone;
    for (const SkyRock& r : rocks_) {
        if (belowZ < r.bottomM || skyDist(x, y, r.x, r.y) > r.radiusM || (best == best && best >= r.topM)) {
            continue;
        }
        const float z = surfaceTop(r.id, column(r.id, x, y), belowZ);
        if (z == z && !(z <= best)) {
            best = z;
        }
    }
    return best;
}

bool SkyRocks::solidAt(float x, float y, float z) const {
    for (const SkyRock& r : rocks_) {
        if (z >= r.bottomM && z <= r.topM && skyDist(x, y, r.x, r.y) <= r.radiusM && field(r.id, column(r.id, x, y), z) > 0.0f) {
            return true;
        }
    }
    return false;
}

bool SkyRocks::hit(float x0, float y0, float z0, float x1, float y1, float z1, float* at) const {
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float dz = z1 - z0;
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    float best = 2.0f;
    for (const SkyRock& r : rocks_) {
        // The stretch of the line beside the rock.
        float from = 0.0f;
        float to = std::min(1.0f, best);
        const auto clip = [&](float p, float v, float lo, float hi) {
            if (std::abs(v) < 1.0e-6f) {
                if (p < lo || p > hi) {
                    to = -1.0f;
                }
                return;
            }
            const float a = (lo - p) / v;
            const float b = (hi - p) / v;
            from = std::max(from, std::min(a, b));
            to = std::min(to, std::max(a, b));
        };
        clip(x0, dx, r.x - r.radiusM, r.x + r.radiusM);
        clip(y0, dy, r.y - r.radiusM, r.y + r.radiusM);
        clip(z0, dz, r.bottomM, r.topM);
        if (from > to) {
            continue;
        }
        const float step = 0.5f / std::max(0.5f, len);
        for (float t = from; t <= to; t += step) {
            const float x = x0 + dx * t;
            const float y = y0 + dy * t;
            if (skyDist(x, y, r.x, r.y) <= r.radiusM && field(r.id, column(r.id, x, y), z0 + dz * t) > 0.0f) {
                best = t;
                break;
            }
        }
    }
    if (best > 1.0f) {
        return false;
    }
    if (at != nullptr) {
        *at = best;
    }
    return true;
}

// ---- Laying them out ------------------------------------------------------------------------------------------------

void SkyRocks::addLumps(int id) {
    const SkyRock r = rock(id);
    if (r.kind == SkyRockKind::Fragment) {
        lumps_.push_back({id, r.x, r.y, 0.5f * (r.topM + r.bottomM), std::max(r.radiusM, 0.55f * (r.topM - r.bottomM))});
        return;
    }
    const float g = std::max(7.0f, r.radiusM / 3.5f);
    const int side = static_cast<int>(std::ceil(r.radiusM / g));
    const int up = static_cast<int>(std::ceil((r.topM - r.bottomM) / g));
    for (int k = 0; k < up; ++k) {
        for (int j = -side; j < side; ++j) {
            for (int i = -side; i < side; ++i) {
                // Any rock in this cube?
                bool any = false;
                constexpr int kLook = 5;
                for (int b = 0; b <= kLook && !any; ++b) {
                    for (int a = 0; a <= kLook && !any; ++a) {
                        const Column c = column(id, r.x + g * (static_cast<float>(i) + static_cast<float>(a) / kLook), r.y + g * (static_cast<float>(j) + static_cast<float>(b) / kLook));
                        for (int e = 0; e <= kLook && !any; ++e) {
                            any = field(id, c, r.bottomM + g * (static_cast<float>(k) + static_cast<float>(e) / kLook)) > -0.5f;
                        }
                    }
                }
                if (any) {
                    lumps_.push_back({id, r.x + g * (static_cast<float>(i) + 0.5f), r.y + g * (static_cast<float>(j) + 0.5f), r.bottomM + g * (static_cast<float>(k) + 0.5f), g * 0.867f});
                }
            }
        }
    }
}

void SkyRocks::addStream(int id, uint64_t seed, const SkyRockRules& rules) {
    const SkyRock r = rock(id);
    const bool main = r.kind == SkyRockKind::Main;
    const float table = shapes_[static_cast<size_t>(id)].plateau;
    const int want = table > 0.0f ? rules.townFalls : main ? rules.mainFalls : (shapes_[static_cast<size_t>(id)].size > 17.0f && skyUnit(splitMix64(seed ^ 0xFA11u)) < 0.6f ? 1 : 0);
    Rng rng(splitMix64(seed ^ 0xFA11u), 13);
    std::vector<std::array<float, 2>> dirs;
    for (int attempt = 0; attempt < 24 && static_cast<int>(dirs.size()) < want; ++attempt) {
        const std::array<float, 2> dir = skyDirection(rng);
        if (std::any_of(dirs.begin(), dirs.end(), [&](const std::array<float, 2>& o) { return o[0] * dir[0] + o[1] * dir[1] > 0.35f; })) {
            continue;
        }
        const Shape& s = shapes_[static_cast<size_t>(id)];
        Groove g;
        g.half = (main ? rng.range(2.0f, 3.4f) : rng.range(0.9f, 1.4f)) * (dirs.empty() ? 1.0f : 0.75f);
        g.pool = g.half * rng.range(1.8f, 2.6f);
        const float bend = rng.range(-0.35f, 0.35f);
        // From a third of the way out, wandering, to the edge.
        // (On a town's island it rises just outside the town.)
        const float start = table > 0.0f ? table + g.pool + 2.0f : s.size * rng.range(0.2f, 0.38f);
        for (float at = start; at < s.size * 1.4f; at += 2.5f) {
            const float side = (skyNoise2(seed ^ 77u, at, static_cast<float>(attempt) * 31.0f, 14.0f) - 0.5f) * 9.0f + bend * (table > 0.0f ? at - start : at);
            const float x = r.x + dir[0] * at - dir[1] * side;
            const float y = r.y + dir[1] * at + dir[0] * side;
            const Column c = column(id, x, y);
            if (g.path.empty() && c.in < s.brow * (table > 0.0f ? 0.7f : 1.3f)) {
                break;
            }
            g.path.push_back({x, y});
            if (c.in < 0.9f) {
                break;
            }
        }
        if (g.path.size() < 4 || column(id, g.path.back()[0], g.path.back()[1]).in > 0.9f) {
            continue;
        }
        dirs.push_back(dir);
        shapes_[static_cast<size_t>(id)].grooves.push_back(std::move(g));
    }
}

void SkyRocks::layTops(const SkyRockRules& rules, uint64_t seed, Tops& tops) {
    const int w = tops.width;
    const int h = tops.height;
    tops.corner.assign(static_cast<size_t>(w) * static_cast<size_t>(h), kSkyNone);
    tops.ground.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    const auto at = [w](int x, int y) { return static_cast<size_t>(y * w + x); };
    std::vector<uint8_t> kept(tops.ground.size(), 0);  // cells nothing more may stand on
    for (SkyRock& r : rocks_) {
        if (r.kind == SkyRockKind::Fragment) {
            continue;
        }
        const Shape& s = shapes_[static_cast<size_t>(r.id)];
        Rng rng(splitMix64(s.seed ^ 0x7095u ^ (seed & 1u)), 17);
        const bool town = s.plateau > 0.0f;
        const int x0 = std::max(0, static_cast<int>(r.x - r.radiusM) - 1);
        const int y0 = std::max(0, static_cast<int>(r.y - r.radiusM) - 1);
        const int x1 = std::min(w - 2, static_cast<int>(r.x + r.radiusM) + 1);
        const int y1 = std::min(h - 2, static_cast<int>(r.y + r.radiusM) + 1);
        std::vector<float> in(static_cast<size_t>((x1 - x0 + 2) * (y1 - y0 + 2)), -99.0f);
        const auto inAt = [&](int x, int y) -> float& { return in[static_cast<size_t>((y - y0) * (x1 - x0 + 2) + x - x0)]; };
        for (int y = y0; y <= y1 + 1; ++y) {
            for (int x = x0; x <= x1 + 1; ++x) {
                const Column c = column(r.id, static_cast<float>(x), static_cast<float>(y));
                inAt(x, y) = c.in;
                if (c.in > 0.8f) {
                    tops.corner[at(x, y)] = surfaceTop(r.id, c, r.topM + 5.0f);
                }
            }
        }
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float a = tops.corner[at(x, y)];
                const float b = tops.corner[at(x + 1, y)];
                const float c = tops.corner[at(x, y + 1)];
                const float d = tops.corner[at(x + 1, y + 1)];
                const float sum = a + b + c + d;
                if (sum != sum || std::max({a, b, c, d}) - std::min({a, b, c, d}) > kSkyWalkStepM) {
                    continue;
                }
                const float mx = static_cast<float>(x) + 0.5f;
                const float my = static_cast<float>(y) + 0.5f;
                const float edge = std::min({inAt(x, y), inAt(x + 1, y), inAt(x, y + 1), inAt(x + 1, y + 1)});
                uint8_t ground = edge < s.brow * 0.6f || skyNoise2(s.seed ^ 12u, mx, my, 7.0f) > 0.8f ? uint8_t{2} : uint8_t{1};
                for (const Groove& g : s.grooves) {
                    if (skyToPath(g.path, mx, my) < g.half * 0.8f || skyDist(mx, my, g.path.front()[0], g.path.front()[1]) < g.pool) {
                        ground = 3;
                    }
                }
                tops.ground[at(x, y)] = ground;
            }
        }
        // Patches too small to stand about on are no ground.
        std::vector<size_t> patch;
        std::vector<uint8_t> seen(tops.ground.size() > 0 ? in.size() : 0, 0);
        int walk = 0;
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const auto slot = [&](int px, int py) { return static_cast<size_t>((py - y0) * (x1 - x0 + 2) + px - x0); };
                if (tops.ground[at(x, y)] == 0 || seen[slot(x, y)] != 0) {
                    continue;
                }
                patch.assign(1, at(x, y));
                seen[slot(x, y)] = 1;
                for (size_t i = 0; i < patch.size(); ++i) {
                    const int px = static_cast<int>(patch[i]) % w;
                    const int py = static_cast<int>(patch[i]) / w;
                    for (const auto& [nx, ny] : {std::array<int, 2>{px + 1, py}, {px - 1, py}, {px, py + 1}, {px, py - 1}}) {
                        if (nx >= x0 && ny >= y0 && nx <= x1 && ny <= y1 && seen[slot(nx, ny)] == 0 && tops.ground[at(nx, ny)] != 0) {
                            seen[slot(nx, ny)] = 1;
                            patch.push_back(at(nx, ny));
                        }
                    }
                }
                if (static_cast<int>(patch.size()) < kSkyMinTop) {
                    for (const size_t i : patch) {
                        tops.ground[i] = 0;
                    }
                } else {
                    walk += static_cast<int>(patch.size());
                }
            }
        }
        r.walkable = walk > 0;
        for (int y = y0; town && y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                if (skyDist(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, r.x, r.y) < s.plateau) {
                    kept[at(x, y)] = 1;  // the town's own ground
                }
            }
        }
        if (!r.walkable) {
            continue;
        }
        const auto clear = [&](float cx, float cy, float radius, float level) {
            float low = 1.0e9f;
            float high = -1.0e9f;
            const int reach = static_cast<int>(std::ceil(radius)) + 1;
            for (int y = static_cast<int>(cy) - reach; y <= static_cast<int>(cy) + reach; ++y) {
                for (int x = static_cast<int>(cx) - reach; x <= static_cast<int>(cx) + reach; ++x) {
                    if (skyDist(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, cx, cy) > radius + 0.75f) {
                        continue;
                    }
                    if (x < x0 || y < y0 || x > x1 || y > y1 || kept[at(x, y)] != 0 || (tops.ground[at(x, y)] != 1 && tops.ground[at(x, y)] != 2)) {
                        return false;
                    }
                    low = std::min(low, tops.corner[at(x, y)]);
                    high = std::max(high, tops.corner[at(x, y)]);
                }
            }
            return high - low <= level;
        };
        const auto keep = [&](float cx, float cy, float radius) {
            const int reach = static_cast<int>(std::ceil(radius)) + 1;
            for (int y = static_cast<int>(cy) - reach; y <= static_cast<int>(cy) + reach; ++y) {
                for (int x = static_cast<int>(cx) - reach; x <= static_cast<int>(cx) + reach; ++x) {
                    if (skyDist(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, cx, cy) <= radius + 0.75f) {
                        kept[at(x, y)] = 1;
                    }
                }
            }
        };
        const auto spot = [&](float& sx, float& sy) {
            const int px = x0 + static_cast<int>(rng.below(static_cast<uint32_t>(x1 - x0 + 1)));
            const int py = y0 + static_cast<int>(rng.below(static_cast<uint32_t>(y1 - y0 + 1)));
            sx = static_cast<float>(px) + 0.5f;
            sy = static_cast<float>(py) + 0.5f;
            return tops.ground[at(px, py)] != 0;
        };
        float sx = 0.0f;
        float sy = 0.0f;
        const bool main = r.kind == SkyRockKind::Main;
        // A clearing a craft can come down in.
        for (float need = main ? kSkyLandingM : 5.5f, done = town ? 1.0f : 0.0f; need >= 4.0f && done == 0.0f; need -= 1.0f) {
            for (int i = 0; i < 500; ++i) {
                if (spot(sx, sy) && clear(sx, sy, need, need * 0.28f)) {
                    keep(sx, sy, need);
                    done = 1.0f;
                    break;
                }
            }
        }
        // Nests like the rim, where one looks out and drops into the air.
        const int nests = town ? 0 : main ? rules.mainNests : s.size > 14.0f ? 1 : 0;
        for (int n = 0; n < nests; ++n) {
            float need = main ? (n == 0 ? 6.0f : rng.range(3.5f, 5.0f)) : rng.range(2.5f, 3.5f);
            float bestX = 0.0f;
            float bestY = 0.0f;
            float best = 1.0e9f;
            float level = 1.2f;
            for (int i = 0; i < 2800 && (i % 700 != 0 || best > 1.0e8f); ++i) {
                if (i > 0 && i % 700 == 0) {
                    // Nowhere so level: a smaller nest on a bit more of a slope.
                    level += 0.4f;
                    need = std::max(2.5f, need * 0.85f);
                }
                if (!spot(sx, sy)) {
                    continue;
                }
                float score = std::abs(column(r.id, sx, sy).in - need - 5.0f);
                for (const SkyNest& other : nests_) {
                    score += other.rock == r.id ? std::max(0.0f, 24.0f - skyDist(sx, sy, other.x, other.y)) : 0.0f;
                }
                if (score < best && clear(sx, sy, need, level)) {
                    best = score;
                    bestX = sx;
                    bestY = sy;
                }
            }
            if (best < 1.0e8f) {
                keep(bestX, bestY, need);
                nests_.push_back({r.id, bestX, bestY, surfaceTop(r.id, column(r.id, bestX, bestY), r.topM + 5.0f), need, skyClamp01((need - 2.5f) / 3.5f)});
            }
        }
        // Lumps of rare ore, grown cell by cell.
        for (const SkyRockRules::Ore& ore : rules.ores) {
            const float share = main ? ore.mainLumps : ore.isleLumps;
            const int lumps = static_cast<int>(share + rng.unit());
            for (int n = 0; n < lumps; ++n) {
                const int size = ore.sizeMin + static_cast<int>(rng.below(static_cast<uint32_t>(ore.sizeMax - ore.sizeMin + 1)));
                for (int i = 0; i < 300; ++i) {
                    if (!spot(sx, sy) || !clear(sx, sy, 2.2f, 2.0f)) {
                        continue;
                    }
                    std::vector<std::array<int, 2>> lump{{static_cast<int>(sx), static_cast<int>(sy)}};
                    for (int guard = 0; guard < 400 && static_cast<int>(lump.size()) < size; ++guard) {
                        const std::array<int, 2> from = lump[rng.below(static_cast<uint32_t>(lump.size()))];
                        const uint32_t side = rng.below(4);
                        const std::array<int, 2> to{from[0] + (side == 0 ? 1 : side == 1 ? -1 : 0), from[1] + (side == 2 ? 1 : side == 3 ? -1 : 0)};
                        const size_t cell = at(to[0], to[1]);
                        if ((tops.ground[cell] == 1 || tops.ground[cell] == 2) && kept[cell] == 0 && std::find(lump.begin(), lump.end(), to) == lump.end()) {
                            lump.push_back(to);
                        }
                    }
                    for (const std::array<int, 2>& c : lump) {
                        tops.ground[at(c[0], c[1])] = 4;
                        kept[at(c[0], c[1])] = 1;
                        ores_.push_back({CellPos{c[0], c[1], 0}, ore.def});
                    }
                    break;
                }
            }
        }
        // Trees: the big ones first, thick in places with open glades between, and out over the rim.
        const float area = 3.14f * s.size * s.size * 0.72f;
        struct Kind {
            float per;      // square metres each
            float apart, trunk;
            float in;       // how far from the rim, metres
        };
        static constexpr Kind kKinds[4] = {{2600.0f, 26.0f, 0.95f, 9.0f}, {120.0f, 6.5f, 0.42f, 2.5f}, {70.0f, 4.0f, 0.26f, 1.4f}, {30.0f, 2.3f, 0.14f, 0.8f}};
        const size_t first = trees_.size();
        for (uint8_t k = 0; k < 4; ++k) {
            if (k == 0 && s.size < 30.0f) {
                continue;
            }
            const int count = static_cast<int>(area / kKinds[k].per + rng.unit());
            int grown = 0;
            for (int n = 0; n < count * 8 && grown < count; ++n) {
                const int tx = x0 + static_cast<int>(rng.below(static_cast<uint32_t>(x1 - x0 + 1)));
                const int ty = y0 + static_cast<int>(rng.below(static_cast<uint32_t>(y1 - y0 + 1)));
                const float px = static_cast<float>(tx) + rng.range(0.3f, 0.7f);
                const float py = static_cast<float>(ty) + rng.range(0.3f, 0.7f);
                const float scale = rng.range(0.8f, 1.2f);
                const float yaw = rng.range(0.0f, 360.0f);
                const uint8_t pick = static_cast<uint8_t>(rng.below(256));
                const size_t cell = at(tx, ty);
                const float glade = skyNoise2(s.seed ^ 14u, px, py, 17.0f);
                const float edge = inAt(tx, ty);
                if (edge < kKinds[k].in || kept[cell] != 0 || tops.ground[cell] == 3 || (glade < 0.42f && edge > s.brow && k > 0)) {
                    continue;
                }
                // Open sky over the lips of the falls, so the water is seen.
                bool room = std::none_of(s.grooves.begin(), s.grooves.end(), [&](const Groove& g) { return skyDist(px, py, g.path.back()[0], g.path.back()[1]) < 5.0f + g.half * 2.0f; });
                for (size_t i = first; i < trees_.size() && room; ++i) {
                    room = skyDist(px, py, trees_[i].x, trees_[i].y) >= std::max(kKinds[k].apart, 0.55f * kKinds[trees_[i].kind].apart);
                }
                const float z = room ? surfaceTop(r.id, column(r.id, px, py), r.topM + 5.0f) : kSkyNone;
                if (z != z) {
                    continue;
                }
                trees_.push_back({r.id, px, py, z, yaw, scale, kKinds[k].trunk * scale, k, pick});
                ++grown;
                const int wide = k == 0 ? 1 : 0;  // the giant's roots take the cells round it
                for (int dy = -wide; dy <= wide; ++dy) {
                    for (int dx = -wide; dx <= wide; ++dx) {
                        const size_t under = at(tx + dx, ty + dy);
                        kept[under] = 1;
                        if (tops.ground[under] == 1 || tops.ground[under] == 2) {
                            tops.ground[under] = 5;
                        }
                    }
                }
            }
        }
    }
    // The streams, now that the tops are final.
    for (const SkyRock& r : rocks_) {
        const Shape& s = shapes_[static_cast<size_t>(r.id)];
        for (const Groove& g : s.grooves) {
            SkyWater f;
            f.rock = r.id;
            f.widthM = g.half * 1.5f;
            f.poolRadiusM = g.pool;
            // On past the last corner, to where the rock ends.
            std::vector<std::array<float, 2>> line;
            for (size_t i = 0; i + 1 < g.path.size(); ++i) {
                for (int k = 0; k < 3; ++k) {
                    const float t = static_cast<float>(k) / 3.0f;
                    line.push_back({skyMix(g.path[i][0], g.path[i + 1][0], t), skyMix(g.path[i][1], g.path[i + 1][1], t)});
                }
            }
            float water = 1.0e9f;
            for (size_t i = 0; i < line.size(); ++i) {
                const std::array<float, 2>& p = line[i];
                const Column c = column(r.id, p[0], p[1]);
                const float z = c.in > 0.15f ? surfaceTop(r.id, c, r.topM + 5.0f) : kSkyNone;
                if (z != z || (!f.path.empty() && z < f.path.back()[2] - 4.0f)) {
                    break;
                }
                // It only runs down, and stands no higher than its lower bank.
                float high = z + 0.5f;
                const std::array<float, 2>& from = line[i > 0 ? i - 1 : 0];
                const std::array<float, 2>& to = line[std::min(i + 1, line.size() - 1)];
                const float along = std::max(0.01f, skyDist(from[0], from[1], to[0], to[1]));
                for (const float side : {-1.35f, 1.35f}) {
                    const Column bank = column(r.id, p[0] - (to[1] - from[1]) / along * side * g.half, p[1] + (to[0] - from[0]) / along * side * g.half);
                    const float top = bank.in > 0.15f ? surfaceTop(r.id, bank, r.topM + 5.0f) : kSkyNone;
                    high = top == top ? std::min(high, top - 0.06f) : high;
                }
                water = std::min(water, std::max(high, z + 0.1f));
                f.path.push_back({p[0], p[1], water});
            }
            if (f.path.size() < 5) {
                continue;
            }
            const std::array<float, 3>& lip = f.path.back();
            const std::array<float, 3>& before = f.path[f.path.size() - 4];
            const float len = std::max(0.01f, skyDist(lip[0], lip[1], before[0], before[1]));
            f.nx = (lip[0] - before[0]) / len;
            f.ny = (lip[1] - before[1]) / len;
            f.x = lip[0];
            f.y = lip[1];
            f.z = lip[2];
            falls_.push_back(std::move(f));
        }
    }
}

void SkyRocks::addRoots(const std::function<float(int, int)>& landTop, int mapWidth, int mapHeight, float clearM) {
    for (size_t i = 0; i < rocks_.size(); ++i) {
        for (size_t j = i + 1; j < rocks_.size(); ++j) {
            const SkyRock& a = rocks_[i];
            const SkyRock& b = rocks_[j];
            const float apart = skyDist(a.x, a.y, b.x, b.y);
            const float gap = apart - a.radiusM - b.radiusM;
            const bool fragment = b.kind == SkyRockKind::Fragment;
            if (a.kind == SkyRockKind::Fragment || gap > (fragment ? 16.0f : 34.0f) || (fragment && shapes_[static_cast<size_t>(b.id)].size < 2.6f)) {
                continue;
            }
            Rng rng(skyHash(shapes_[static_cast<size_t>(a.id)].seed, a.id, b.id, 3), 19);
            const int want = fragment ? 1 + static_cast<int>(rng.below(2)) : 4 + static_cast<int>(rng.below(4));
            const float ux = (b.x - a.x) / std::max(0.1f, apart);
            const float uy = (b.y - a.y) / std::max(0.1f, apart);
            const float reach = std::min(shapes_[static_cast<size_t>(a.id)].size, shapes_[static_cast<size_t>(b.id)].size);
            for (int n = 0; n < want; ++n) {
                SkyRoot root;
                root.from = a.id;
                root.to = b.id;
                root.seed = rng.next();
                root.radiusM = fragment ? rng.range(0.1f, 0.25f) : rng.range(0.22f, 0.75f);
                // Each end goes into its own rock's face, about where the two are nearest.
                const auto end = [&](const SkyRock& r, float side, std::array<float, 3>& out) {
                    const float lateral = rng.range(-0.6f, 0.6f) * reach;
                    const float z = skyMix(r.bottomM, r.topM, rng.range(0.5f, 0.84f));
                    for (float t = r.radiusM; t > 0.0f; t -= 0.4f) {
                        const float x = r.x + side * ux * t - uy * lateral;
                        const float y = r.y + side * uy * t + ux * lateral;
                        if (field(r.id, column(r.id, x, y), z) > 0.5f) {
                            out = {x, y, z};
                            return true;
                        }
                    }
                    return false;
                };
                if (!end(a, 1.0f, root.a) || !end(b, -1.0f, root.b)) {
                    continue;
                }
                const float len = std::sqrt((root.a[0] - root.b[0]) * (root.a[0] - root.b[0]) + (root.a[1] - root.b[1]) * (root.a[1] - root.b[1]) + (root.a[2] - root.b[2]) * (root.a[2] - root.b[2]));
                root.sagM = len * rng.range(0.08f, 0.24f);
                const int mx = std::clamp(static_cast<int>((root.a[0] + root.b[0]) * 0.5f), 0, mapWidth - 1);
                const int my = std::clamp(static_cast<int>((root.a[1] + root.b[1]) * 0.5f), 0, mapHeight - 1);
                if (len < 70.0f && std::min(root.a[2], root.b[2]) - root.sagM > landTop(mx, my) + clearM) {
                    roots_.push_back(root);
                }
            }
        }
    }
}

void SkyRocks::build(const SkyRockRules& rules, uint64_t seed, int mapWidth, int mapHeight, const std::function<float(int, int)>& landTop, Tops& tops,
                     const SkyRockPlan& plan) {
    *this = SkyRocks{};
    tops = Tops{};
    const float w = static_cast<float>(mapWidth);
    const float h = static_cast<float>(mapHeight);
    const float side = std::min(w, h);
    if (!rules.on || (std::min(mapWidth, mapHeight) < rules.minMap && !(plan.townRadius > 0.0f))) {  // a town's own island hangs over any map
        return;
    }
    Rng rng(splitMix64(seed ^ 0x5C71A0D5ULL), 7);
    // The highest land (with the rock on it) under a disc.
    const auto land = [&](float x, float y, float radius) {
        float high = -1.0e9f;
        const float step = std::max(1.0f, std::min(4.0f, radius * 0.25f));
        for (float dy = -radius; dy <= radius; dy += step) {
            for (float dx = -radius; dx <= radius; dx += step) {
                if (dx * dx + dy * dy <= radius * radius) {
                    high = std::max(high, landTop(std::clamp(static_cast<int>(x + dx), 0, mapWidth - 1), std::clamp(static_cast<int>(y + dy), 0, mapHeight - 1)));
                }
            }
        }
        return high;
    };
    const auto place = [&](float x, float y, float radius, float height, float clear, float least, SkyRockKind kind, float plateau = 0.0f) {
        // Built at height 0 first, then hung so its lowest tooth is clear of everything under it.
        const int id = addRock(makeShape(rng.next() | (static_cast<uint64_t>(rng.next()) << 32), x, y, radius, height, kind, plateau, rules.townCrags), kind);
        (kind == SkyRockKind::Distant ? distant_.back() : rocks_.back()).plateauM = plateau;
        SkyRock& r = kind == SkyRockKind::Distant ? distant_.back() : rocks_.back();
        const float lift = std::max(least, (kind == SkyRockKind::Distant ? 0.0f : land(x, y, r.radiusM)) + clear) - r.bottomM;
        r.topM += lift;
        r.bottomM += lift;
        Shape& s = shapes_[static_cast<size_t>(id)];
        s.top += lift;
        s.belt += lift;
        return id;
    };
    const auto inside = [&](float x, float y, float radius) { return x > radius + 4.0f && y > radius + 4.0f && x < w - radius - 4.0f && y < h - radius - 4.0f; };
    const auto freeOf = [&](float x, float y, float radius, float gap) {
        return std::none_of(rocks_.begin(), rocks_.end(), [&](const SkyRock& r) { return skyDist(x, y, r.x, r.y) < r.radiusM + radius + gap; });
    };

    // Over none of the ground the plan keeps clear, with room for the water that falls off a rock's edge.
    const auto offKept = [&](float x, float y, float radius) {
        if (!plan.keepClear) {
            return true;
        }
        const float reach = radius + 8.0f;
        for (float dy = -reach; dy <= reach; dy += 3.0f) {
            for (float dx = -reach; dx <= reach; dx += 3.0f) {
                if (dx * dx + dy * dy <= reach * reach && plan.keepClear(x + dx, y + dy)) {
                    return false;
                }
            }
        }
        return true;
    };

    // The biggest: off the map's middle, where a colony lands, over low land.
    const float wild = std::clamp(rules.mainPerMap * side, rules.mainMin, rules.mainMax) * rng.range(0.92f, 1.06f);
    // A town's island is as large as its town asks: the flat ground, a rim, and the brow where the rock bends down.
    const bool island = plan.townRadius > 0.0f;
    const float mainRadius = island ? (plan.townRadius + rules.townRimM) * 1.17f : wild;
    if (island) {
        float x = w * 0.5f;
        float y = h * 0.5f;
        const float room = std::max(0.0f, std::min(rules.townAway, side * 0.5f - mainRadius * 1.35f));
        const std::array<float, 2> dir = skyDirection(rng);
        x += dir[0] * room;
        y += dir[1] * room;
        place(x, y, mainRadius, mainRadius * rng.range(rules.townHeightMin, rules.townHeightMax), rng.range(rules.townClearMin, rules.townClearMax), 0.0f, SkyRockKind::Main,
              plan.townRadius);
    } else {
        const float away = std::min(1.0f, side / 700.0f);
        float bestX = w * 0.5f;
        float bestY = h * 0.5f + side * 0.25f;
        float best = 1.0e9f;
        for (int i = 0; i < 40; ++i) {
            const std::array<float, 2> dir = skyDirection(rng);
            const float at = rng.range(rules.awayMin, rules.awayMax) * away;
            const float x = w * 0.5f + dir[0] * at;
            const float y = h * 0.5f + dir[1] * at;
            const float score = inside(x, y, mainRadius * 1.1f) && offKept(x, y, mainRadius * 1.3f) ? land(x, y, mainRadius * 1.1f) + rng.range(0.0f, 12.0f) : 1.0e8f;
            if (score < best) {
                best = score;
                bestX = x;
                bestY = y;
            }
        }
        if (plan.hasMain) {
            bestX = plan.mainX;
            bestY = plan.mainY;
        }
        place(bestX, bestY, mainRadius, mainRadius * rng.range(1.65f, 2.0f), rng.range(rules.mainClearMin, rules.mainClearMax), 0.0f, SkyRockKind::Main);
    }
    const SkyRock main = rocks_[0];
    // Isles close to it, and loose ones at their own heights.
    const int nearIsles = rules.nearMin + static_cast<int>(rng.below(static_cast<uint32_t>(rules.nearMax - rules.nearMin + 1)));
    for (int n = 0; n < nearIsles; ++n) {
        const float radius = skyMix(rules.isleMin, rules.isleMax, n == 0 ? rng.range(0.7f, 1.0f) : rng.unit()) * std::min(1.0f, mainRadius / 50.0f);
        for (int i = 0; i < 60; ++i) {
            const std::array<float, 2> dir = skyDirection(rng);
            const float at = main.radiusM + radius * 1.25f + rng.range(rules.gapMin, rules.gapMax);
            const float x = main.x + dir[0] * at;
            const float y = main.y + dir[1] * at;
            if (inside(x, y, radius * 1.3f) && freeOf(x, y, radius * 1.25f, 3.0f) && offKept(x, y, radius * 1.25f)) {
                const float height = radius * rng.range(1.9f, 2.7f);
                place(x, y, radius, height, rules.clearM + 4.0f, main.topM - height - rng.range(4.0f, 46.0f), SkyRockKind::Isle);
                break;
            }
        }
    }
    const float hectares = w * h / 1.0e6f;  // of a hundred
    const int loose = std::max(1, static_cast<int>(rules.loosePer100Ha * hectares + rng.unit()));
    for (int n = 0; n < loose; ++n) {
        const float radius = skyMix(rules.isleMin, rules.isleMax, rng.unit() * rng.unit()) * std::min(1.0f, mainRadius / 50.0f);
        for (int i = 0; i < 60; ++i) {
            const float x = rng.range(0.0f, w);
            const float y = rng.range(0.0f, h);
            if (inside(x, y, radius * 1.3f) && freeOf(x, y, radius * 1.25f, 30.0f) && skyDist(x, y, w * 0.5f, h * 0.5f) > radius + 40.0f && offKept(x, y, radius * 1.25f)) {
                const float height = radius * rng.range(1.9f, 2.7f);
                place(x, y, radius, height, rules.clearM + 4.0f, rng.range(80.0f, std::max(81.0f, rules.looseTopMax - height)), SkyRockKind::Isle);
                break;
            }
        }
    }
    // Fragments, most of them in loose strings about the bigger rocks.
    const size_t big = rocks_.size();
    const int fragments = std::clamp(static_cast<int>(rules.fragPer100Ha * hectares), rules.fragMin, rules.fragMax);
    for (int n = 0; n < fragments; ++n) {
        const float u = rng.unit();
        const float radius = skyMix(rules.fragRadiusMin, rules.fragRadiusMax, u * u * u);
        const bool about = rng.unit() < 0.78f;
        const SkyRock host = rocks_[rng.unit() < 0.5f ? 0 : rng.below(static_cast<uint32_t>(big))];
        for (int i = 0; i < 40; ++i) {
            const std::array<float, 2> dir = skyDirection(rng);
            const float at = host.radiusM + radius + 1.5f + 34.0f * rng.unit() * rng.unit();
            const float x = about ? host.x + dir[0] * at : rng.range(0.0f, w);
            const float y = about ? host.y + dir[1] * at : rng.range(0.0f, h);
            if (!inside(x, y, radius * 1.4f) || !freeOf(x, y, radius * 1.3f, 1.0f) || !offKept(x, y, radius * 1.3f)) {
                continue;
            }
            const float height = radius * rng.range(1.5f, 2.6f);
            const float least = about ? skyMix(host.bottomM, host.topM, rng.range(0.05f, 0.9f)) - height * 0.5f : rng.range(75.0f, rules.looseTopMax);
            place(x, y, radius, height, rules.clearM, least, SkyRockKind::Fragment);
            break;
        }
    }

    for (const SkyRock& r : rocks_) {
        if (r.kind != SkyRockKind::Fragment) {
            addStream(r.id, shapes_[static_cast<size_t>(r.id)].seed, rules);
        }
    }
    tops.width = mapWidth;
    tops.height = mapHeight;
    layTops(rules, seed, tops);
    // The falling sheets: a big one runs further before the air takes it.
    for (SkyWater& f : falls_) {
        const float ground = landTop(std::clamp(static_cast<int>(f.x), 0, mapWidth - 1), std::clamp(static_cast<int>(f.y), 0, mapHeight - 1));
        f.dropM = std::min(34.0f + 22.0f * f.widthM, f.z - ground - 8.0f);
        // How far out it has to leap to clear the beds under the lip.
        for (float down = 1.0f; down < f.dropM; down += 1.0f) {
            for (float out = 7.0f; out > f.outM; out -= 0.5f) {
                if (field(f.rock, column(f.rock, f.x + f.nx * out, f.y + f.ny * out), f.z - down) > -0.4f) {
                    f.outM = out;
                    break;
                }
            }
        }
    }
    addRoots(landTop, mapWidth, mapHeight, 52.0f);
    for (const SkyRock& r : rocks_) {
        addLumps(r.id);
    }

    // The giants past the edge, in companies, further ones bigger and higher; only looked at.
    int left = rules.farCount;
    while (left > 0) {
        const std::array<float, 2> dir = skyDirection(rng);
        const float share = rng.unit();
        const float far = skyMix(rules.farNear, rules.farFar, share * share);
        const int company = std::min(left, 1 + static_cast<int>(rng.below(4)));
        for (int n = 0; n < company; ++n) {
            const float grow = far / rules.farFar;
            const float radius = std::max(rules.farRadiusMin, rules.farRadiusMax * (0.16f + 0.84f * grow) * (n == 0 ? rng.range(0.7f, 1.0f) : rng.range(0.22f, 0.5f)));
            const float spread = n == 0 ? 0.0f : rules.farRadiusMax * (0.2f + 0.8f * grow) * rng.range(0.9f, 2.4f);
            const std::array<float, 2> to = skyDirection(rng);
            const float x = w * 0.5f + dir[0] * far + to[0] * spread;
            const float y = h * 0.5f + dir[1] * far + to[1] * spread;
            const float height = radius * (n == 0 ? rng.range(1.2f, 1.8f) : rng.range(1.5f, 2.4f));
            place(x, y, radius, height, 0.0f, skyMix(rules.farLow, rules.farHigh, 0.25f * grow + 0.75f * grow * rng.unit()) + 30.0f * rng.unit(), SkyRockKind::Distant);
        }
        left -= company;
    }
}

uint64_t SkyRocks::contentHash() const {
    uint64_t h = 0xCBF29CE484222325ULL;
    const auto mix = [&h](float v) {
        h ^= static_cast<uint64_t>(static_cast<int64_t>(std::lround(v * 100.0f)));
        h *= 0x100000001B3ULL;
    };
    for (const SkyRock& r : rocks_) {
        for (const float v : {r.x, r.y, r.topM, r.bottomM, r.radiusM}) {
            mix(v);
        }
    }
    for (const SkyNest& n : nests_) {
        mix(n.x);
        mix(n.y);
        mix(n.z);
    }
    for (const SkyTree& t : trees_) {
        mix(t.x);
        mix(t.y);
    }
    for (const SkyOre& o : ores_) {
        mix(static_cast<float>(o.cell.x));
        mix(static_cast<float>(o.cell.y));
    }
    return h;
}

}  // namespace colony
