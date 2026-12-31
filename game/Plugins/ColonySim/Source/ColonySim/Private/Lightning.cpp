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

std::vector<BoltStrand> lightningLeap(uint64_t seed, int stroke, float ax, float ay, float az, float bx, float by, float bz, float full) {
    std::vector<BoltStrand> out;
    const BoltVec a{ax, ay, az}, b{bx, by, bz};
    const float left = std::clamp(full, 0.0f, 1.0f);
    const float strays = 0.40f + 0.60f * left * left;
    const BoltVec way = b - a;
    const float length = boltLen(way);
    if (length < 0.05f) {
        return out;
    }
    Rng same(seed);
    Rng own(seed * 0x9e3779b97f4a7c15ull + static_cast<uint64_t>(stroke + 1) * 0x2545f4914f6cdd1dull);
    const float finest = std::clamp(length * 0.012f, 0.02f, 0.06f);
    // The big bends: where they are is the leap's own, a hand's breadth off each time.
    std::vector<BoltVec> bends{a};
    const int count = length > 2.5f ? 4 : 3;
    for (int i = 1; i < count; ++i) {
        const float u = (static_cast<float>(i) + same.range(-0.22f, 0.22f)) / static_cast<float>(count);
        const BoltVec big = boltAside(same, way) * (length * same.range(0.05f, 0.13f) * strays);
        bends.push_back(a + way * u + big + boltAside(own, way) * (length * own.range(0.01f, 0.05f) * strays));
    }
    bends.push_back(b);
    const auto run = [&](Rng& rng, const std::vector<BoltVec>& through, float rough) {
        std::vector<BoltVec> points{through.front()};
        for (size_t i = 0; i + 1 < through.size(); ++i) {
            boltSplit(rng, through[i], through[i + 1], rough, finest, 0.0f, 8, points);
        }
        return points;
    };
    const auto strand = [&](const std::vector<BoltVec>& points, int depth, auto&& width, float from, float to) {
        BoltStrand s;
        s.depth = depth;
        s.points.reserve(points.size());
        for (size_t k = 0; k < points.size(); ++k) {
            const float share = static_cast<float>(k) / static_cast<float>(points.size() - 1);
            BoltStrand::Point q;
            q.x = points[k].x;
            q.y = points[k].y;
            q.z = points[k].z;
            q.width = width(share);
            q.at = from + (to - from) * share;
            s.points.push_back(q);
        }
        out.push_back(std::move(s));
    };
    const std::vector<BoltVec> channel = run(own, bends, 0.17f);
    // As thick all along as the current is, but for a waver.
    const float waver = own.range(0.0f, 6.28f);
    strand(channel, 0, [&](float u) { return 0.86f + 0.14f * std::sin(waver + u * 11.0f); }, 0.0f, 1.0f);
    // Beside it, parting from it and coming back: the other ways the air gave.
    const int beside = 1 + (left > 0.65f ? 1 : 0) + (own.range(0.0f, 1.0f) < 0.5f * left ? 1 : 0);
    for (int i = 0; i < beside; ++i) {
        const float leaves = i == 0 ? 0.0f : own.range(0.0f, 0.45f);
        const float back = i == 0 ? 1.0f : std::min(1.0f, leaves + own.range(0.35f, 0.7f));
        const auto on = [&](float u) { return channel[static_cast<size_t>(u * static_cast<float>(channel.size() - 1))]; };
        std::vector<BoltVec> through{on(leaves)};
        for (int k = 1; k <= 3; ++k) {
            const float u = leaves + (back - leaves) * 0.25f * static_cast<float>(k);
            through.push_back(on(u) + boltAside(own, way) * (length * own.range(0.015f, 0.06f) * strays));
        }
        through.push_back(on(back));
        const float thin = own.range(0.16f, 0.32f);
        strand(run(own, through, 0.20f), 1, [&](float) { return thin; }, leaves, back);
    }
    // Branches: on and outward, most of them short, each forked once or twice.
    const int branches = std::clamp(static_cast<int>((2.5f + length * own.range(0.7f, 1.1f)) * left * left), 2, 11);
    for (int i = 0; i < branches; ++i) {
        const float u = std::clamp((static_cast<float>(i) + own.range(0.1f, 0.9f)) / static_cast<float>(branches), 0.03f, 0.95f);
        const BoltVec root = channel[static_cast<size_t>(u * static_cast<float>(channel.size() - 1))];
        const float small = own.range(0.0f, 1.0f);
        const float reach = std::min(1.9f, length * (0.07f + 0.27f * small * small)) * strays;
        const BoltVec ahead = way * (1.0f / length);
        BoltVec to = ahead * own.range(0.35f, 1.0f) + boltAside(own, way) * own.range(0.45f, 1.0f);
        to = to * (reach / std::max(1.0e-4f, boltLen(to)));
        const std::vector<BoltVec> limb = run(own, {root, root + to}, 0.21f);
        const float thick = 0.22f + 0.24f * small;
        const float end = std::min(1.0f, u + reach / length);
        strand(limb, 2, [&](float v) { return thick * (1.0f - v * v); }, u, end);
        const int twigs = small > 0.35f ? 2 : 1;
        for (int k = 0; k < twigs && limb.size() > 4; ++k) {
            const float v = own.range(0.25f, 0.75f);
            const BoltVec from = limb[static_cast<size_t>(v * static_cast<float>(limb.size() - 1))];
            BoltVec twig = to * own.range(0.4f, 0.9f) + boltAside(own, to) * (reach * own.range(0.4f, 0.8f));
            twig = twig * own.range(0.35f, 0.65f);
            strand(run(own, {from, from + twig}, 0.22f), 2, [&](float w) { return 0.55f * thick * (1.0f - w * w); }, u + (end - u) * v, end);
        }
    }
    return out;
}

LeapBeat leapBeat(uint64_t seed, float age) {
    LeapBeat out;
    if (age < 0.0f || age >= kLeapSeconds) {
        return out;
    }
    Rng rng(seed ^ 0xd1b54a32d192ed03ull);
    const int strokes = 4 + (rng.range(0.0f, 1.0f) < 0.45f ? 1 : 0);
    float when = 0.0f, bright = 1.0f, last = 0.0f;
    for (int i = 0; i < strokes; ++i) {
        const float since = age - when;
        if (since >= 0.0f) {
            // There at once, gone in a few hundredths; a thinner current runs on after it, trembling.
            const float tremble = 0.75f + 0.25f * std::sin(since * 390.0f + static_cast<float>(i) * 2.1f);
            out.stroke = i;
            out.lit = bright * (0.74f * std::exp(-since / 0.034f) + 0.26f * tremble * std::exp(-since / 0.10f));
            out.side = out.lit * (i == 0 ? 1.0f : 0.55f);
        }
        last = when;
        when += rng.range(0.055f, 0.125f);
        bright = rng.range(0.50f, 0.90f) * (1.0f - 0.11f * static_cast<float>(i));
    }
    out.cool = age < last ? 1.0f : std::clamp(1.0f - (age - last) / 0.42f, 0.0f, 1.0f);
    if (age > last + 0.45f) {
        out = LeapBeat{};
    }
    return out;
}

std::vector<LeapArc> leapArcs(uint64_t seed, float age, float strong, const std::vector<LeapLimb>& limbs) {
    std::vector<LeapArc> out;
    if (limbs.empty() || age < 0.0f || age >= kLeapArcSeconds) {
        return out;
    }
    const float left = 1.0f - age / kLeapArcSeconds;
    const float beats = age * 17.0f;
    const uint64_t beat = static_cast<uint64_t>(beats);
    const float into = beats - static_cast<float>(beat);
    const int count = static_cast<int>(std::ceil((3.0f + 10.0f * std::clamp(strong, 0.0f, 1.0f)) * left * left + 1.0f));
    const auto skin = [&](Rng& rng, const LeapLimb& l, float u) {
        const BoltVec a{l.ax, l.ay, l.az}, b{l.bx, l.by, l.bz};
        return a + (b - a) * u + boltAside(rng, b - a) * (l.radius * 1.08f);
    };
    for (int i = 0; i < count; ++i) {
        // Every other one stays for two beats, so that they don't all change at once.
        const uint64_t own = (i % 2 == 0 ? beat : beat / 2 + 977u) * 7919u + static_cast<uint64_t>(i) * 104729u + seed * 31u;
        Rng rng(own);
        if (rng.range(0.0f, 1.0f) < 0.25f) {
            continue;  // it comes and goes
        }
        const size_t on = std::min(limbs.size() - 1, static_cast<size_t>(rng.range(0.0f, static_cast<float>(limbs.size()))));
        const BoltVec from = skin(rng, limbs[on], rng.range(0.0f, 1.0f));
        // On to the nearest of a few places: along the same limb or over to the next.
        BoltVec to = from;
        float near = 1.0e9f;
        for (int k = 0; k < 6; ++k) {
            const size_t at = k < 2 ? on : std::min(limbs.size() - 1, static_cast<size_t>(rng.range(0.0f, static_cast<float>(limbs.size()))));
            const BoltVec place = skin(rng, limbs[at], rng.range(0.0f, 1.0f));
            const float far = boltLen(place - from);
            const float odd = std::abs(far - 0.34f);  // neither a dot nor right across them
            if (odd < near) {
                near = odd;
                to = place;
            }
        }
        LeapArc arc;
        arc.ax = from.x;
        arc.ay = from.y;
        arc.az = from.z;
        arc.bx = to.x;
        arc.by = to.y;
        arc.bz = to.z;
        arc.bright = std::sqrt(left) * rng.range(0.35f, 1.0f) * (1.0f - 0.55f * (i % 2 == 0 ? into : 0.5f * (into + static_cast<float>(beat % 2))));
        arc.wide = rng.range(0.012f, 0.026f);
        arc.seed = static_cast<uint32_t>(own);
        out.push_back(arc);
    }
    return out;
}

}  // namespace colony
