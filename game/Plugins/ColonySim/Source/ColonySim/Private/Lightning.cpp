#include "ColonySim/Lightning.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

struct BoltVec {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

BoltVec operator+(BoltVec a, BoltVec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
BoltVec operator-(BoltVec a, BoltVec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
BoltVec operator*(BoltVec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float boltDot(BoltVec a, BoltVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float boltLen(BoltVec a) { return std::sqrt(boltDot(a, a)); }

BoltVec boltCross(BoltVec a, BoltVec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// A push square to `along`, in any direction round it.
BoltVec boltAside(Rng& rng, BoltVec along) {
    const float l = std::max(1.0e-5f, boltLen(along));
    const BoltVec d = along * (1.0f / l);
    BoltVec side = boltCross(d, std::abs(d.z) > 0.8f ? BoltVec{1.0f, 0.0f, 0.0f} : BoltVec{0.0f, 0.0f, 1.0f});
    side = side * (1.0f / std::max(1.0e-5f, boltLen(side)));
    const BoltVec other = boltCross(d, side);
    const float turn = rng.range(0.0f, 6.2831853f);
    return side * std::cos(turn) + other * std::sin(turn);
}

// Halved again and again, each middle pushed aside: as crooked close to as from afar, which is what makes it lightning. The
// pieces are finest near the ground, where somebody may stand beside it.
void boltSplit(Rng& rng, BoltVec a, BoltVec b, float rough, float finest, float perHeight, int depth, std::vector<BoltVec>& out) {
    const BoltVec way = b - a;
    const float length = boltLen(way);
    if (depth <= 0 || length <= std::max(finest, perHeight * std::max(0.0f, std::min(a.z, b.z)))) {
        out.push_back(b);
        return;
    }
    // Most bends are slight and a few are sharp.
    const float bend = rng.range(0.25f, 1.0f);
    const float where = rng.range(0.38f, 0.62f);
    const BoltVec middle = a + way * where + boltAside(rng, way) * (length * rough * bend);
    boltSplit(rng, a, middle, rough, finest, perHeight, depth - 1, out);
    boltSplit(rng, middle, b, rough, finest, perHeight, depth - 1, out);
}

void boltBranches(Rng& rng, const BoltStrand& from, int depth, float height, const BoltStyle& style, BoltShape& shape) {
    const int count = static_cast<int>(from.points.size());
    if (count < 6) {
        return;
    }
    float whole = 0.0f;
    for (int i = 1; i < count; ++i) {
        const BoltStrand::Point& a = from.points[static_cast<size_t>(i - 1)];
        const BoltStrand::Point& b = from.points[static_cast<size_t>(i)];
        whole += boltLen(BoltVec{b.x - a.x, b.y - a.y, b.z - a.z});
    }
    // They fork off all the way down, always down and outward, where the leader felt its way: the closer to the ground the
    // shorter and the more of them, so somebody standing near sees the last few feel for it.
    const float every = (depth == 1 ? height * 0.052f : height * 0.034f) / std::max(0.2f, style.forks);
    float next = every * rng.range(0.3f, 1.3f);
    float gone = 0.0f;
    for (int i = 1; i + 2 < count; ++i) {
        const BoltStrand::Point& p = from.points[static_cast<size_t>(i)];
        const BoltStrand::Point& before = from.points[static_cast<size_t>(i - 1)];
        const BoltVec here{p.x, p.y, p.z};
        gone += boltLen(here - BoltVec{before.x, before.y, before.z});
        if (gone < next) {
            continue;
        }
        const bool low = depth == 1 && p.z < height * 0.12f;
        next += every * rng.range(0.45f, 1.7f) * (low ? 0.28f : 1.0f);
        if (p.z < height * (depth == 1 ? 0.018f : 0.07f) || (depth > 1 && gone > whole * 0.8f)) {
            continue;
        }
        const BoltStrand::Point& far = from.points[static_cast<size_t>(std::min(count - 1, i + 6))];
        BoltVec along = BoltVec{far.x, far.y, far.z} - here;
        along = along * (1.0f / std::max(1.0e-4f, boltLen(along)));
        const float open = rng.range(0.35f, 1.05f);  // how far it opens from the channel
        BoltVec way = along + boltAside(rng, along) * open + BoltVec{0.0f, 0.0f, -0.25f};
        way = way * (1.0f / std::max(1.0e-4f, boltLen(way)));
        const float small = rng.range(0.0f, 1.0f);
        float length = depth == 1 ? height * (0.05f + 0.30f * small * small) : height * (0.02f + 0.07f * small);
        if (way.z < 0.0f) {
            length = std::min(length, (p.z - height * (low ? 0.008f : 0.03f)) / -way.z);  // none of them gets to the ground
        }
        if (length < 1.0f) {
            continue;
        }
        std::vector<BoltVec> run{here};
        // A thicket is drawn a little coarser far up, where nobody can tell, so it costs no more than a usual one.
        const float perHeight = 0.014f * std::max(1.0f, style.forks);
        boltSplit(rng, here, here + way * length, style.rough + 0.02f, 0.5f, perHeight, 9, run);
        BoltStrand strand;
        strand.depth = depth;
        const float thick = p.width * (depth == 1 ? 0.30f + 0.35f * small : 0.55f);
        strand.points.reserve(run.size());
        for (size_t k = 0; k < run.size(); ++k) {
            const float share = static_cast<float>(k) / static_cast<float>(run.size() - 1);
            BoltStrand::Point q;
            q.x = run[k].x;
            q.y = run[k].y;
            q.z = std::max(run[k].z, 1.6f);
            q.width = thick * (1.0f - share * share);
            q.at = std::min(1.0f, p.at + share * length / height);
            strand.points.push_back(q);
        }
        if (depth < 2) {
            boltBranches(rng, strand, depth + 1, height, style, shape);
        }
        shape.strands.push_back(std::move(strand));
    }
}

}  // namespace

BoltStyle boltStyle(uint64_t seed) {
    Rng rng(seed ^ 0x9e3779b97f4a7c15ull);
    BoltStyle s;
    s.lean = rng.range(0.15f, 1.0f);
    s.rough = rng.range(0.125f, 0.195f);
    // Mostly the usual tree, now and then a bare rod or a whole thicket.
    const float kind = rng.range(0.0f, 1.0f);
    s.forks = kind < 0.22f ? rng.range(0.35f, 0.6f) : kind < 0.80f ? rng.range(0.8f, 1.25f) : rng.range(1.5f, 2.0f);
    s.wide = rng.range(0.75f, 1.35f) * (s.forks < 0.7f ? 1.15f : 1.0f);
    s.hue = rng.range(0.0f, 1.0f);
    const float again = rng.range(0.0f, 1.0f);
    s.strokes = 1 + static_cast<int>(5.0f * again * again + 0.8f);  // one to six, mostly two or three
    s.gaps = rng.range(0.055f, 0.13f);
    s.burnsOn = rng.range(0.0f, 1.0f) < 0.34f ? rng.range(0.18f, 0.42f) : 0.0f;
    return s;
}

BoltShape lightningBolt(uint64_t seed, float height, float lean) {
    return lightningBolt(seed, height, lean, boltStyle(seed));
}

BoltShape lightningBolt(uint64_t seed, float height, float lean, const BoltStyle& style) {
    Rng rng(seed);
    BoltShape shape;
    height = std::max(10.0f, height);
    const float turn = rng.range(0.0f, 6.2831853f);
    const float aside = lean * style.lean;
    const BoltVec top{std::cos(turn) * aside, std::sin(turn) * aside, height};
    std::vector<BoltVec> run{top};
    boltSplit(rng, top, BoltVec{}, style.rough, 0.22f, 0.011f, 12, run);
    BoltStrand channel;
    channel.points.reserve(run.size());
    for (size_t k = 0; k < run.size(); ++k) {
        BoltStrand::Point q;
        q.x = run[k].x;
        q.y = run[k].y;
        q.z = std::max(0.0f, run[k].z);
        q.at = std::clamp(1.0f - q.z / height, 0.0f, 1.0f);
        q.width = std::min(1.0f, 0.12f + q.at * 9.0f);  // it comes out of the cloud, not out of a cut end
        channel.points.push_back(q);
    }
    shape.strands.push_back(std::move(channel));
    const BoltStrand trunk = shape.strands.front();
    boltBranches(rng, trunk, 1, height, style, shape);
    return shape;
}

BoltStrand lightningArc(uint64_t seed, float x0, float y0, float z0, float x1, float y1, float z1, float rough, float finest) {
    Rng rng(seed);
    std::vector<BoltVec> run{BoltVec{x0, y0, z0}};
    boltSplit(rng, run.front(), BoltVec{x1, y1, z1}, rough, std::max(0.005f, finest), 0.0f, 7, run);
    BoltStrand strand;
    strand.points.reserve(run.size());
    for (size_t k = 0; k < run.size(); ++k) {
        const float share = static_cast<float>(k) / static_cast<float>(std::max<size_t>(1, run.size() - 1));
        BoltStrand::Point q;
        q.x = run[k].x;
        q.y = run[k].y;
        q.z = run[k].z;
        q.width = 1.0f - 0.75f * share;
        q.at = share;
        strand.points.push_back(q);
    }
    return strand;
}

}  // namespace colony
