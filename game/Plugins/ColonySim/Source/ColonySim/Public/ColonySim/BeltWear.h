#pragma once

// A shield belt on whoever wears it, whole (docs/design/shield-belts.md "On the body"): measured once from the drawn body and
// clothes in their rest pose (wear), then placed on the moving body every frame (pose), and the strap's and the cables'
// triangles (strapMesh, cableMesh). The rule itself is BeltFit.h. Pure looks: the sim never calls this. The game's side is
// WornBelt.cpp; tools/shieldbelt/fit.py runs this same code on test bodies and measures what goes into what.
// Metres; the wearer's frame at rest: x forward, y left, z up from the belt's middle (the joint spine_02 over the pelvis).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include "ColonySim/BeltFit.h"

namespace colony::beltfit {

// Where a bone has gone since the rest pose: rows of a 3 x 4 matrix.
struct Move3 {
    double m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
};
inline P3 moved(const Move3& t, const P3& p) {
    return P3{t.m[0] * p.x + t.m[1] * p.y + t.m[2] * p.z + t.m[3], t.m[4] * p.x + t.m[5] * p.y + t.m[6] * p.z + t.m[7],
              t.m[8] * p.x + t.m[9] * p.y + t.m[10] * p.z + t.m[11]};
}
inline P3 turned(const Move3& t, const P3& p) {
    return P3{t.m[0] * p.x + t.m[1] * p.y + t.m[2] * p.z, t.m[4] * p.x + t.m[5] * p.y + t.m[6] * p.z, t.m[8] * p.x + t.m[9] * p.y + t.m[10] * p.z};
}
inline P3 plus(const P3& a, const P3& b, double s = 1.0) { return P3{a.x + b.x * s, a.y + b.y * s, a.z + b.z * s}; }
inline double dot(const P3& a, const P3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline P3 across(const P3& a, const P3& b) { return P3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline P3 unit(const P3& a) {
    const double l = std::sqrt(std::max(1e-18, dot(a, a)));
    return P3{a.x / l, a.y / l, a.z / l};
}

// One drawn point of the body or of what is worn on it: up to four bones that carry it (-1: none), their shares adding up to
// 1, and how much of it the thighs carry. Leave out arms, heads and tails: only points mostly on the pelvis, spine and thighs.
struct BodyPoint {
    P3 at;
    std::array<int, 4> bone{-1, -1, -1, -1};
    std::array<float, 4> share{0, 0, 0, 0};
    float thigh = 0.0f;
};

inline constexpr int kSpots = 72;            // round the strap
inline constexpr double kStrapThick = 0.0052;
inline constexpr double kStrapGap = 0.002;   // from what it lies on
inline constexpr double kGiveMost = 0.08;    // how far the belt gives way at most
inline constexpr double kLiftMost = 0.12;    // and slides up
inline constexpr double kCableRadius = 0.0029;

struct UnitSpec {
    const char* model = "";
    double along = 0.0;  // metres round the strap from the front's middle, to the wearer's left
    double width = 0.0;
    double height = 0.0;
    double depth = 0.0;
};
// A cable from one unit's boot to another's: sideways, up and off the body from each unit's back.
struct CableSpec {
    int from = 0;
    P3 a;  // side, up, off
    int to = 0;
    P3 b;
};
struct BeltSpec {
    double high = 0.046;  // the strap's height
    std::vector<UnitSpec> units;
    std::vector<CableSpec> cables;
};

// The three sizes: 0 light, 1 ordinary, 2 heavy; sizeOf turns a def's `shield.size` into one.
inline int sizeOf(float beltSize) { return beltSize < 0.97f ? 0 : beltSize > 1.04f ? 2 : 1; }
inline const BeltSpec& beltSpec(int size) {
    static const BeltSpec specs[3] = {
        {0.036, {{"ShieldBeltGenLight", 0.0, 0.098, 0.064, 0.036}}, {}},
        {0.046,
         {{"ShieldBeltGen", 0.0, 0.146, 0.086, 0.045}, {"ShieldBeltPod", 0.122, 0.050, 0.062, 0.031}, {"ShieldBeltPod", -0.122, 0.050, 0.062, 0.031}},
         {{0, {0.085, -0.0255, 0.026}, 1, {-0.034, -0.023, 0.011}}, {0, {-0.085, -0.0255, 0.026}, 2, {0.034, -0.023, 0.011}}}},
        {0.056,
         {{"ShieldBeltGenHeavy", 0.074, 0.118, 0.108, 0.057}, {"ShieldBeltGenHeavy", -0.074, 0.118, 0.108, 0.057}, {"ShieldBeltPod", 0.163, 0.050, 0.062, 0.031},
          {"ShieldBeltPod", -0.163, 0.050, 0.062, 0.031}},
         {{0, {0.076, -0.024, 0.030}, 2, {-0.034, -0.023, 0.011}},
          {1, {-0.076, -0.024, 0.030}, 3, {0.034, -0.023, 0.011}},
          {1, {0.074, -0.024, 0.030}, 0, {-0.074, -0.024, 0.030}}}},
    };
    return specs[std::clamp(size, 0, 2)];
}

// A belt measured on one body in one outfit. Bones are counted anew (`bones` says which of the caller's each one is).
struct Worn {
    int size = 1;
    double scale = 1.0;  // the wearer's size over the 1.80 m man's, as gear follows it
    double high = 0.0;
    double length = 0.0;
    std::vector<int> bones;
    std::vector<Spot> spots;
    std::vector<float> spotShares;  // spots x bones
    struct Unit {
        Seat seat;
        double width = 0.0;
        double height = 0.0;
        double depth = 0.0;
        std::vector<float> shares;
    };
    std::vector<Unit> units;
    std::vector<BodyPoint> live;  // what it gives way to; bones by `bones`' order
    std::vector<int> spotOf;
    std::vector<BodyPoint> legs;
    bool valid() const { return spots.size() == static_cast<size_t>(kSpots); }
};

// Measures the belt on these points. `scale`: how big the body is, 1 the 1.80 m man. An invalid Worn when there is no waist.
inline Worn wear(const std::vector<BodyPoint>& points, int size, double scale) {
    Worn out;
    out.size = std::clamp(size, 0, 2);
    out.scale = std::clamp(scale, 0.8, 1.2);
    const double k = out.scale;
    const BeltSpec& spec = beltSpec(out.size);
    out.high = spec.high * k;
    std::vector<P3> at;
    at.reserve(points.size());
    for (const BodyPoint& p : points) {
        at.push_back(p.at);
    }
    const Loop loop = fitStrap(at, out.high * 0.62, kStrapGap + kStrapThick * 0.5, kSpots);
    if (!loop.valid() || loop.length < 0.2) {
        return out;
    }
    out.length = loop.length;
    // The bones that matter, counted anew.
    std::vector<int> order;
    const auto boneOf = [&out, &order](int bone) {
        if (static_cast<size_t>(bone) >= order.size()) {
            order.resize(static_cast<size_t>(bone) + 1, -1);
        }
        int& mine = order[static_cast<size_t>(bone)];
        if (mine < 0) {
            mine = static_cast<int>(out.bones.size());
            out.bones.push_back(bone);
        }
        return mine;
    };
    std::vector<int> band;
    for (size_t i = 0; i < points.size(); ++i) {
        if (std::abs(at[i].z) < 0.05) {
            band.push_back(static_cast<int>(i));
            for (const int b : points[i].bone) {
                if (b >= 0) {
                    boneOf(b);
                }
            }
        }
    }
    const size_t nb = out.bones.size();
    if (nb == 0) {
        return out;
    }
    // Each spot rides on what the body right behind it rides on: the twelve nearest points, evened out along the strap.
    std::vector<double> raw(static_cast<size_t>(kSpots) * nb, 0.0);
    std::vector<std::pair<double, int>> near;
    for (size_t s = 0; s < loop.spots.size(); ++s) {
        near.clear();
        for (const int i : band) {
            const P3& p = at[static_cast<size_t>(i)];
            const double dx = p.x - loop.spots[s].x;
            const double dy = p.y - loop.spots[s].y;
            near.emplace_back(dx * dx + dy * dy + p.z * p.z, i);
        }
        const size_t take = std::min<size_t>(12, near.size());
        std::partial_sort(near.begin(), near.begin() + static_cast<std::ptrdiff_t>(take), near.end());
        for (size_t n = 0; n < take; ++n) {
            const BodyPoint& p = points[static_cast<size_t>(near[n].second)];
            for (size_t j = 0; j < 4; ++j) {
                if (p.bone[j] >= 0) {
                    raw[s * nb + static_cast<size_t>(boneOf(p.bone[j]))] += static_cast<double>(p.share[j]) / static_cast<double>(take);
                }
            }
        }
    }
    out.spotShares.assign(raw.size(), 0.0f);
    for (int s = 0; s < kSpots; ++s) {
        for (size_t b = 0; b < nb; ++b) {
            double sum = 0.0;
            for (int j = -2; j <= 2; ++j) {
                sum += raw[static_cast<size_t>((s + j + kSpots) % kSpots) * nb + b];
            }
            out.spotShares[static_cast<size_t>(s) * nb + b] = static_cast<float>(sum / 5.0);
        }
    }
    for (const UnitSpec& u : spec.units) {
        Worn::Unit unitOut;
        unitOut.width = u.width * k;
        unitOut.height = u.height * k;
        unitOut.depth = u.depth * k;
        unitOut.seat = fitBox(at, loop, u.along * k, unitOut.width, unitOut.height, kStrapGap, kStrapThick * 0.5);
        const int mid = static_cast<int>(std::lround(u.along * k / loop.length * kSpots));
        const int reach = static_cast<int>(std::ceil(unitOut.width / loop.length * kSpots / 2.0));
        unitOut.shares.assign(nb, 0.0f);
        for (int s = mid - reach; s <= mid + reach; ++s) {
            for (size_t b = 0; b < nb; ++b) {
                unitOut.shares[b] += out.spotShares[static_cast<size_t>((s + 2 * kSpots) % kSpots) * nb + b] / static_cast<float>(2 * reach + 1);
            }
        }
        out.units.push_back(std::move(unitOut));
    }
    const auto keep = [&boneOf](BodyPoint p) {
        for (int& b : p.bone) {
            b = b >= 0 ? boneOf(b) : -1;
        }
        return p;
    };
    for (const int i : looseSample(at, out.high * 0.5 + 0.11, 0.018)) {
        const BodyPoint& p = points[static_cast<size_t>(i)];
        int best = -1;  // a thigh pushes no strap
        double least = 1e30;
        for (int s = 0; p.thigh <= 0.35f && s < kSpots; ++s) {
            const Spot& q = loop.spots[static_cast<size_t>(s)];
            const double d = (p.at.x - q.x) * (p.at.x - q.x) + (p.at.y - q.y) * (p.at.y - q.y);
            if (d < least) {
                least = d;
                best = s;
            }
        }
        out.live.push_back(keep(p));
        out.spotOf.push_back(best);
    }
    std::vector<P3> low;
    std::vector<int> lowOf;
    for (size_t i = 0; i < points.size(); ++i) {
        if (points[i].thigh > 0.35f && at[i].x > 0.0 && std::abs(at[i].z + 0.14 * k) < 0.20 * k) {
            low.push_back(P3{at[i].x, at[i].y, at[i].z + 0.14 * k});
            lowOf.push_back(static_cast<int>(i));
        }
    }
    for (const int i : looseSample(low, 0.20 * k, 0.024)) {
        out.legs.push_back(keep(points[static_cast<size_t>(lowOf[static_cast<size_t>(i)])]));
    }
    out.spots = loop.spots;
    // The points kept may ride on bones the strap itself doesn't: its shares get a nought for each.
    const size_t all = out.bones.size();
    if (all > nb) {
        std::vector<float> wide(static_cast<size_t>(kSpots) * all, 0.0f);
        for (size_t s = 0; s < static_cast<size_t>(kSpots); ++s) {
            std::copy_n(out.spotShares.begin() + static_cast<std::ptrdiff_t>(s * nb), nb, wide.begin() + static_cast<std::ptrdiff_t>(s * all));
        }
        out.spotShares = std::move(wide);
        for (Worn::Unit& u : out.units) {
            u.shares.resize(all, 0.0f);
        }
    }
    return out;
}

// The belt as it lies now.
struct Posed {
    std::vector<Frame3> spots;
    std::vector<Seat> units;
};

// `moves`: one per Worn::bones. `giving`: it also gives way to the bent body and slides up over raised thighs (up close; from
// afar its bones carry it well enough).
inline void pose(const Worn& worn, const std::vector<Move3>& moves, bool giving, Posed& out) {
    const size_t nb = worn.bones.size();
    out.spots.clear();
    out.units.clear();
    if (!worn.valid() || moves.size() < nb) {
        return;
    }
    const auto blend = [&moves, nb](const float* shares) {
        Move3 sum;
        std::fill(sum.m, sum.m + 12, 0.0);
        for (size_t b = 0; b < nb; ++b) {
            if (shares[b] > 0.0f) {
                for (size_t i = 0; i < 12; ++i) {
                    sum.m[i] += static_cast<double>(shares[b]) * moves[b].m[i];
                }
            }
        }
        return sum;
    };
    for (size_t s = 0; s < worn.spots.size(); ++s) {
        const Move3 t = blend(&worn.spotShares[s * nb]);
        Frame3 f;
        f.at = moved(t, P3{worn.spots[s].x, worn.spots[s].y, 0.0});
        f.up = unit(turned(t, P3{0.0, 0.0, 1.0}));
        f.out = unit(turned(t, P3{worn.spots[s].ox, worn.spots[s].oy, 0.0}));
        f.out = unit(plus(f.out, f.up, -dot(f.out, f.up)));
        out.spots.push_back(f);
    }
    for (const Worn::Unit& u : worn.units) {
        const Move3 t = blend(u.shares.data());
        Seat q;
        q.at = moved(t, u.seat.at);
        q.up = unit(turned(t, u.seat.up));
        q.out = unit(turned(t, u.seat.out));
        q.out = unit(plus(q.out, q.up, -dot(q.out, q.up)));
        q.left = across(q.up, q.out);
        out.units.push_back(q);
    }
    if (!giving) {
        return;
    }
    const auto now = [&moves](const std::vector<BodyPoint>& from) {
        std::vector<P3> to;
        to.reserve(from.size());
        for (const BodyPoint& p : from) {
            P3 sum;
            for (size_t j = 0; j < 4; ++j) {
                if (p.bone[j] >= 0) {
                    sum = plus(sum, moved(moves[static_cast<size_t>(p.bone[j])], p.at), static_cast<double>(p.share[j]));
                }
            }
            to.push_back(sum);
        }
        return to;
    };
    const std::vector<P3> live = now(worn.live);
    const std::vector<P3> legs = now(worn.legs);
    std::vector<double> give;
    std::vector<Frame3> inside = out.spots;  // the strap's face against the body
    for (Frame3& f : inside) {
        f.at = plus(f.at, f.out, -0.5 * kStrapThick);
    }
    giveStrap(live, worn.spotOf, inside, worn.high, kStrapGap, kGiveMost, give);
    double lift = 0.0;
    P3 up;
    for (const Frame3& f : out.spots) {
        up = plus(up, f.up, 1.0 / kSpots);
    }
    for (size_t u = 0; u < out.units.size(); ++u) {
        const Worn::Unit& w = worn.units[u];
        lift = std::max(lift, liftBox(legs, out.units[u], w.width, w.height, w.depth, kStrapGap, kLiftMost));
    }
    for (size_t s = 0; s < out.spots.size(); ++s) {
        out.spots[s].at = plus(plus(out.spots[s].at, up, lift), out.spots[s].out, give[s]);
    }
    for (size_t u = 0; u < out.units.size(); ++u) {
        const Worn::Unit& w = worn.units[u];
        Seat& q = out.units[u];
        q.at = plus(q.at, up, lift);
        q.at = plus(q.at, q.out, giveBox(live, q, w.width, w.height, w.depth, kStrapGap, kGiveMost));
    }
}

// How deep (metres) the points it gives way to lie inside its units now: for tests of the drawn belt.
inline double deepest(const Worn& worn, const std::vector<Move3>& moves, const Posed& at) {
    double deep = 0.0;
    for (const BodyPoint& p : worn.live) {
        P3 now;
        for (size_t j = 0; j < 4; ++j) {
            if (p.bone[j] >= 0) {
                now = plus(now, moved(moves[static_cast<size_t>(p.bone[j])], p.at), static_cast<double>(p.share[j]));
            }
        }
        for (size_t u = 0; u < at.units.size(); ++u) {
            const P3 d = plus(now, at.units[u].at, -1.0);
            const double out = dot(d, at.units[u].out);
            if (std::abs(dot(d, at.units[u].left)) < worn.units[u].width * 0.5 && std::abs(dot(d, at.units[u].up)) < worn.units[u].height * 0.5 && out < worn.units[u].depth) {
                deep = std::max(deep, out);
            }
        }
    }
    return deep;
}

// Triangles, counter-clockwise from outside in this right-handed frame. The same count and order for a belt every time, so a
// moving one only needs new places.
struct Skin3 {
    struct Corner {
        P3 at;
        P3 normal;
        P3 along;
        double u = 0.0;
        double v = 0.0;
    };
    std::vector<Corner> corners;
    std::vector<int> triangles;
};

// The webbing: a flat band with a raised hem along both edges and a rib down its middle; one picture is 10 cm of it.
inline void strapMesh(const Worn& worn, const Posed& at, Skin3& out) {
    out.corners.clear();
    out.triangles.clear();
    const int n = static_cast<int>(at.spots.size());
    if (n < 8) {
        return;
    }
    const double t = kStrapThick;
    const double h = worn.high;
    constexpr double c = 0.0012;
    const double ring[15][2] = {{-t / 2, -h / 2 + c}, {-t / 2, h / 2 - c}, {-t / 2 + c, h / 2}, {t / 2 - c, h / 2}, {t / 2 + .0004, h / 2 - c},
                                {t / 2 + .0004, h * .36}, {t / 2 - .0006, h * .33}, {t / 2 - .0004, h * .06}, {t / 2 + .0005, 0.0}, {t / 2 - .0004, -h * .06},
                                {t / 2 - .0006, -h * .33}, {t / 2 + .0004, -h * .36}, {t / 2 + .0004, -h / 2 + c}, {t / 2 - c, -h / 2}, {-t / 2 + c, -h / 2}};
    constexpr int kRing = 15;
    // Each corner's normal leans to the wider of its two faces, so flats look flat and the edges rounded.
    double normal[kRing][2] = {};
    for (int j = 0; j < kRing; ++j) {
        const int k = (j + 1) % kRing;
        const double a = ring[j][1] - ring[k][1];
        const double b = ring[k][0] - ring[j][0];
        const double l = std::hypot(a, b);
        for (const int e : {j, k}) {
            normal[e][0] += a * l;
            normal[e][1] += b * l;
        }
    }
    for (int j = 0; j < kRing; ++j) {
        const double l = std::hypot(normal[j][0], normal[j][1]);
        normal[j][0] /= l;
        normal[j][1] /= l;
    }
    const double tiles = std::max(1.0, std::round(worn.length / 0.10));
    for (int i = 0; i <= n; ++i) {
        const Frame3& f = at.spots[static_cast<size_t>(i % n)];
        const P3 along = unit(plus(at.spots[static_cast<size_t>((i + 1) % n)].at, at.spots[static_cast<size_t>((i + n - 1) % n)].at, -1.0));
        for (int j = 0; j <= kRing; ++j) {
            const int r = j % kRing;
            Skin3::Corner corner;
            corner.at = plus(plus(f.at, f.out, ring[r][0]), f.up, ring[r][1]);
            corner.normal = plus(P3{f.out.x * normal[r][0], f.out.y * normal[r][0], f.out.z * normal[r][0]}, f.up, normal[r][1]);
            corner.along = along;
            corner.u = tiles * i / n;
            corner.v = ring[r][1] / h + 0.5;
            out.corners.push_back(corner);
        }
    }
    constexpr int w = kRing + 1;
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < kRing; ++j) {
            const int a = i * w + j;
            for (const int v : {a, a + 1, a + w, a + 1, a + w + 1, a + w}) {
                out.triangles.push_back(v);
            }
        }
    }
}

// The cables between the units: out of one boot, sagging a little, into the next.
inline std::vector<std::vector<P3>> cableLines(const Worn& worn, const Posed& at) {
    std::vector<std::vector<P3>> lines;
    const double k = worn.scale;
    for (const CableSpec& c : beltSpec(worn.size).cables) {
        if (static_cast<size_t>(std::max(c.from, c.to)) >= at.units.size()) {
            continue;
        }
        const auto end = [k](const Seat& q, const P3& p) { return plus(plus(plus(q.at, q.left, k * p.x), q.up, k * p.y), q.out, k * p.z); };
        const Seat& qa = at.units[static_cast<size_t>(c.from)];
        const Seat& qb = at.units[static_cast<size_t>(c.to)];
        const P3 a = end(qa, c.a);
        const P3 b = end(qb, c.b);
        const P3 ab = plus(b, a, -1.0);
        const double span = std::sqrt(dot(ab, ab));
        const P3 a1 = plus(a, qa.left, (c.a.x > 0.0 ? 0.45 : -0.45) * span);
        const P3 b1 = plus(b, qb.left, (c.b.x > 0.0 ? 0.45 : -0.45) * span);
        std::vector<P3> line;
        for (int i = 0; i <= 12; ++i) {
            const double t = i / 12.0;
            const double s = 1.0 - t;
            P3 p = plus(plus(plus(plus(P3{}, a, s * s * s), a1, 3.0 * t * s * s), b1, 3.0 * t * t * s), b, t * t * t);
            p = plus(p, qa.up, -std::sin(3.14159265358979 * t) * std::min(0.006, span * 0.15));
            line.push_back(p);
        }
        lines.push_back(std::move(line));
    }
    return lines;
}

inline void cableMesh(const Worn& worn, const Posed& at, Skin3& out) {
    out.corners.clear();
    out.triangles.clear();
    constexpr int kSides = 8;
    const double r = kCableRadius * worn.scale;
    for (const std::vector<P3>& line : cableLines(worn, at)) {
        const int first = static_cast<int>(out.corners.size());
        const int n = static_cast<int>(line.size());
        double far = 0.0;
        for (int i = 0; i < n; ++i) {
            const P3& p = line[static_cast<size_t>(i)];
            const P3 way = unit(plus(line[static_cast<size_t>(std::min(i + 1, n - 1))], line[static_cast<size_t>(std::max(i - 1, 0))], -1.0));
            const P3 side = unit(across(way, at.units[0].up));
            const P3 over = across(side, way);
            if (i > 0) {
                const P3 step = plus(p, line[static_cast<size_t>(i - 1)], -1.0);
                far += std::sqrt(dot(step, step));
            }
            for (int j = 0; j <= kSides; ++j) {
                const double turn = 2.0 * 3.14159265358979 * j / kSides;
                Skin3::Corner corner;
                corner.normal = plus(P3{side.x * std::cos(turn), side.y * std::cos(turn), side.z * std::cos(turn)}, over, std::sin(turn));
                corner.at = plus(p, corner.normal, r);
                corner.along = way;
                corner.u = far / 0.10;
                corner.v = 0.02 + 0.10 * j / kSides;  // the hem's plain dark weave
                out.corners.push_back(corner);
            }
        }
        for (int i = 0; i + 1 < n; ++i) {
            for (int j = 0; j < kSides; ++j) {
                const int a = first + i * (kSides + 1) + j;
                const int b = a + kSides + 1;
                for (const int v : {a, b, a + 1, a + 1, b, b + 1}) {
                    out.triangles.push_back(v);
                }
            }
        }
    }
}

}  // namespace colony::beltfit
