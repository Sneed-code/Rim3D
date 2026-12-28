#include "ColonySim/Loose.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace colony::loose {

namespace {

constexpr float kG = 9.81f;
constexpr float kFullStep = 1.0f / 120.0f;
constexpr int kMostSteps = 24;        // in one frame: slower than that it runs slow, never wild
constexpr int kFirstCorners = 14;      // of a hull, found by direction; the rest go where the model still sticks out of it
constexpr float kSticksOut = 0.003f;  // metres it may
constexpr float kSlop = 0.0015f;      // metres two things may sink into each other before they are pushed apart
constexpr float kQuietSpeed = 0.08f;  // metres a second
constexpr float kQuietSpin = 0.8f;    // radians a second
constexpr float kQuietFor = 0.25f;
constexpr float kScuff = 0.45f;       // what lies flat under a foot or a wheel goes this much of its speed
constexpr float kFlat = 0.11f;        // flat: from its middle down is less than this much of the foot's or wheel's height
constexpr float kLongest = 14.0f;     // seconds something may keep it moving
constexpr float kTiresAfter = 3.5f;   // seconds after which what bends at joints tires of trembling
constexpr float kHeapTires = 22.0f;    // how fast what only shuffles about in a heap comes to lie: per second, more for each second of it
constexpr float kEases = 0.004f;       // metres a step that two things which lie in one another ease apart, at most: 0.5 m/s, no jolt
constexpr float kLeastBounce = 0.45f; // metres a second: slower landings don't bounce
constexpr int kNone = -1;

V3 operator+(const V3& a, const V3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(const V3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
V3& operator+=(V3& a, const V3& b) { a = a + b; return a; }
V3& operator-=(V3& a, const V3& b) { a = a - b; return a; }
float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float length(const V3& a) { return std::sqrt(dot(a, a)); }
V3 unit(const V3& a, const V3& otherwise = {0.0f, 0.0f, 1.0f}) {
    const float l = length(a);
    return l > 1e-9f ? a * (1.0f / l) : otherwise;
}
V3 most(const V3& a, float limit) {
    const float l = length(a);
    return l > limit ? a * (limit / l) : a;
}

Quat times(const Quat& a, const Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
Quat unit(const Quat& q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (l < 1e-9f) return {};
    return {q.x / l, q.y / l, q.z / l, q.w / l};
}
// Turned on by `w` (radians, about the world's axes).
Quat turnedBy(const Quat& q, const V3& w) {
    const float a = length(w);
    if (a < 1e-7f) return q;
    const V3 n = w * (std::sin(a * 0.5f) / a);
    return unit(times(Quat{n.x, n.y, n.z, std::cos(a * 0.5f)}, q));
}
// The shortest turn that takes `a` to `b` (units), as an axis times an angle.
V3 between(const V3& a, const V3& b) {
    const V3 c = cross(a, b);
    const float s = length(c);
    const float d = dot(a, b);
    if (s < 1e-6f) {
        if (d > 0.0f) return {};
        return unit(cross(a, std::fabs(a.x) < 0.8f ? V3{1.0f, 0.0f, 0.0f} : V3{0.0f, 1.0f, 0.0f})) * 3.14159265f;
    }
    return c * (std::atan2(s, d) / s);
}
Quat blend(const Quat& a, const Quat& b, float t) {
    const float s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f ? -1.0f : 1.0f;
    return unit(Quat{a.x + (b.x * s - a.x) * t, a.y + (b.y * s - a.y) * t, a.z + (b.z * s - a.z) * t, a.w + (b.w * s - a.w) * t});
}

// A symmetric 3 x 3: xx yy zz xy xz yz.
using Sym = std::array<float, 6>;
V3 mul(const Sym& m, const V3& v) {
    return {m[0] * v.x + m[3] * v.y + m[4] * v.z, m[3] * v.x + m[1] * v.y + m[5] * v.z, m[4] * v.x + m[5] * v.y + m[2] * v.z};
}
Sym inverse(const Sym& m) {
    const float a = m[1] * m[2] - m[5] * m[5];
    const float b = m[4] * m[5] - m[3] * m[2];
    const float c = m[3] * m[5] - m[4] * m[1];
    const float det = m[0] * a + m[3] * b + m[4] * c;
    if (std::fabs(det) < 1e-24f) return {1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    const float k = 1.0f / det;
    return {a * k, (m[0] * m[2] - m[4] * m[4]) * k, (m[0] * m[1] - m[3] * m[3]) * k, b * k, c * k, (m[3] * m[4] - m[0] * m[5]) * k};
}

// The model's points thinned to the ones that stand out most.
std::vector<V3> standOut(const V3* points, size_t count) {
    std::vector<V3> kept;
    V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (size_t i = 0; i < count; ++i) {
        lo = {std::min(lo.x, points[i].x), std::min(lo.y, points[i].y), std::min(lo.z, points[i].z)};
        hi = {std::max(hi.x, points[i].x), std::max(hi.y, points[i].y), std::max(hi.z, points[i].z)};
    }
    if (count == 0) {
        lo = {-0.05f, -0.05f, -0.05f};
        hi = {0.05f, 0.05f, 0.05f};
    }
    const float size = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, 0.01f});
    const float close = size * 0.03f;
    const auto keep = [&kept, close](const V3& p) {
        for (const V3& k : kept) {
            if (dot(k - p, k - p) < close * close) return;
        }
        if (static_cast<int>(kept.size()) < kFirstCorners) kept.push_back(p);
    };
    const auto farthest = [points, count](const V3& way) {
        size_t best = 0;
        float far = -std::numeric_limits<float>::max();
        for (size_t i = 0; i < count; ++i) {
            const float d = dot(points[i], way);
            if (d > far) {
                far = d;
                best = i;
            }
        }
        return points[best];
    };
    if (count > 0) {
        // The corners of a box first (a crate keeps its true corners), then its sides, then all round.
        for (int i = 0; i < 8; ++i) keep(farthest({i & 1 ? 1.0f : -1.0f, i & 2 ? 1.0f : -1.0f, i & 4 ? 1.0f : -1.0f}));
        for (int i = 0; i < 6; ++i) {
            const float s = i & 1 ? 1.0f : -1.0f;
            keep(farthest({i / 2 == 0 ? s : 0.0f, i / 2 == 1 ? s : 0.0f, i / 2 == 2 ? s : 0.0f}));
        }
        constexpr int kWays = 48;
        for (int i = 0; i < kWays; ++i) {
            const float z = 1.0f - (2.0f * static_cast<float>(i) + 1.0f) / kWays;
            const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
            const float a = 2.39996323f * static_cast<float>(i);
            keep(farthest({r * std::cos(a), r * std::sin(a), z}));
        }
    }
    const V3 span = hi - lo;
    if (kept.size() < 4 || std::min({span.x, span.y, span.z}) < 0.008f) {
        // Flat or tiny: a box as big as it is, a little thick.
        const V3 mid = (lo + hi) * 0.5f;
        const V3 half{std::max(span.x * 0.5f, 0.006f), std::max(span.y * 0.5f, 0.006f), std::max(span.z * 0.5f, 0.006f)};
        kept.clear();
        for (int i = 0; i < 8; ++i) kept.push_back({mid.x + (i & 1 ? half.x : -half.x), mid.y + (i & 2 ? half.y : -half.y), mid.z + (i & 4 ? half.z : -half.z)});
    }
    return kept;
}

// The flat sides of the hull of a few points: every plane through three of them with all the others behind it.
void sides(std::vector<V3>& points, std::vector<Shape::Face>& faces) {
    faces.clear();
    const int n = static_cast<int>(points.size());
    float size = 0.0f;
    for (const V3& p : points) size = std::max(size, length(p - points[0]));
    const float flat = std::max(size * 0.004f, 1e-5f);
    std::vector<uint8_t> used(points.size(), 0);
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            for (int k = j + 1; k < n; ++k) {
                V3 out = cross(points[j] - points[i], points[k] - points[i]);
                const float l = length(out);
                if (l < size * size * 1e-5f) continue;
                out = out * (1.0f / l);
                float at = dot(out, points[i]);
                float least = 0.0f, greatest = 0.0f;
                for (const V3& p : points) {
                    const float d = dot(out, p) - at;
                    least = std::min(least, d);
                    greatest = std::max(greatest, d);
                    if (least < -flat && greatest > flat) break;
                }
                if (least < -flat && greatest > flat) continue;
                if (greatest > flat) {
                    out = out * -1.0f;
                    at = -at;
                }
                bool known = false;
                for (const Shape::Face& f : faces) known = known || (dot(f.out, out) > 0.9995f && std::fabs(f.at - at) < flat * 3.0f);
                if (known) continue;
                Shape::Face face;
                face.out = out;
                face.at = at;
                V3 mid;
                for (int m = 0; m < n; ++m) {
                    if (std::fabs(dot(out, points[m]) - at) <= flat * 1.5f) {
                        face.round.push_back(static_cast<uint8_t>(m));
                        mid += points[m];
                    }
                }
                mid = mid * (1.0f / static_cast<float>(face.round.size()));
                const V3 u = unit(points[face.round[0]] - mid, {1.0f, 0.0f, 0.0f});
                const V3 v = cross(out, u);
                std::sort(face.round.begin(), face.round.end(), [&](uint8_t a, uint8_t b) {
                    return std::atan2(dot(points[a] - mid, v), dot(points[a] - mid, u)) < std::atan2(dot(points[b] - mid, v), dot(points[b] - mid, u));
                });
                for (const uint8_t c : face.round) used[c] = 1;
                faces.push_back(std::move(face));
            }
        }
    }
    // Corners inside the hull tell nothing.
    std::vector<V3> kept;
    std::vector<uint8_t> now(points.size(), 0);
    for (size_t i = 0; i < points.size(); ++i) {
        if (used[i]) {
            now[i] = static_cast<uint8_t>(kept.size());
            kept.push_back(points[i]);
        }
    }
    for (Shape::Face& f : faces) {
        for (uint8_t& c : f.round) c = now[c];
    }
    points = std::move(kept);
}

// A solid as it stands in the world: the two sides of every collision.
struct Solid {
    std::vector<V3> corners;
    std::vector<std::pair<V3, float>> faces;
    V3 middle;
    float reach = 0.0f;
};

struct Spot {
    V3 at;
    float deep = 0.0f;
};

// At most four of them, the deepest and then the ones farthest apart: enough to stand on.
void spreadOut(std::vector<Spot>& spots) {
    if (spots.size() <= 4) return;
    std::array<Spot, 4> keep{};
    size_t first = 0;
    for (size_t i = 1; i < spots.size(); ++i) {
        if (spots[i].deep > spots[first].deep) first = i;
    }
    keep[0] = spots[first];
    for (size_t n = 1; n < 4; ++n) {
        float far = -1.0f;
        for (const Spot& s : spots) {
            float near = 1e9f;
            for (size_t k = 0; k < n; ++k) near = std::min(near, dot(s.at - keep[k].at, s.at - keep[k].at));
            if (near > far) {
                far = near;
                keep[n] = s;
            }
        }
    }
    spots.assign(keep.begin(), keep.end());
}

// Whether two solids are inside each other: the way out for `a`, and where they meet.
bool meet(const Solid& a, const Solid& b, V3& out, std::vector<Spot>& spots) {
    const float room = a.reach + b.reach;
    if (dot(a.middle - b.middle, a.middle - b.middle) > room * room) return false;
    float least = 1e9f;
    const auto test = [&least, &out](const Solid& with, const Solid& other, float sign) {
        for (const auto& [n, at] : with.faces) {
            float low = 1e9f;
            for (const V3& p : other.corners) low = std::min(low, dot(n, p));
            const float deep = at - low;
            if (deep <= 0.0f) return false;
            if (deep < least) {
                least = deep;
                out = n * sign;
            }
        }
        return true;
    };
    if (!test(b, a, 1.0f) || !test(a, b, -1.0f)) return false;
    spots.clear();
    const auto inside = [](const Solid& s, const V3& p, float slack) {
        for (const auto& [n, at] : s.faces) {
            if (dot(n, p) > at + slack) return false;
        }
        return true;
    };
    float top = -1e9f;  // how far `b` reaches along the way out
    for (const V3& p : b.corners) top = std::max(top, dot(out, p));
    float foot = 1e9f;
    for (const V3& p : a.corners) foot = std::min(foot, dot(out, p));
    for (const V3& p : a.corners) {
        if (inside(b, p, 0.004f)) spots.push_back({p, std::max(0.0f, std::min(top - dot(out, p), least))});
    }
    for (const V3& p : b.corners) {
        if (inside(a, p, 0.004f)) spots.push_back({p, std::max(0.0f, std::min(dot(out, p) - foot, least))});
    }
    if (spots.empty()) {
        // Edge across edge: between the two corners that reach deepest.
        V3 mine = a.corners[0], theirs = b.corners[0];
        for (const V3& p : a.corners) mine = dot(out, p) < dot(out, mine) ? p : mine;
        for (const V3& p : b.corners) theirs = dot(out, p) > dot(out, theirs) ? p : theirs;
        const float share = std::clamp(a.reach / std::max(room, 1e-4f), 0.0f, 1.0f);
        const V3 near = dot(mine - b.middle, mine - b.middle) < dot(theirs - a.middle, theirs - a.middle) ? mine : theirs;
        spots.push_back({near * 0.5f + (a.middle * (1.0f - share) + b.middle * share) * 0.5f, least});
    }
    spreadOut(spots);
    return true;
}

Solid solidOf(const Block& block) {
    Solid s;
    const size_t n = block.outline.size();
    for (const auto& p : block.outline) {
        s.corners.push_back({p[0], p[1], block.low});
        s.corners.push_back({p[0], p[1], block.high});
        s.middle += V3{p[0], p[1], (block.low + block.high) * 0.5f} * (1.0f / static_cast<float>(n));
    }
    for (size_t i = 0; i < n; ++i) {
        const auto& a = block.outline[i];
        const auto& b = block.outline[(i + 1) % n];
        V3 out = unit(V3{b[1] - a[1], a[0] - b[0], 0.0f}, {1.0f, 0.0f, 0.0f});
        float at = out.x * a[0] + out.y * a[1];
        if (out.x * s.middle.x + out.y * s.middle.y > at) {  // (whichever way round it was given)
            out = out * -1.0f;
            at = -at;
        }
        s.faces.push_back({out, at});
    }
    s.faces.push_back({{0.0f, 0.0f, 1.0f}, block.high});
    s.faces.push_back({{0.0f, 0.0f, -1.0f}, -block.low});
    for (const V3& p : s.corners) s.reach = std::max(s.reach, length(p - s.middle));
    return s;
}

// How well a tyre holds what it rolls onto, and how deep it sinks in.
float wheelGrip(const Stuff& stuff) { return 0.35f + 0.6f * stuff.friction; }
float sinkOf(Kind kind, float flesh) { return kind == Kind::Flesh ? flesh : kind == Kind::Cloth ? std::min(flesh * 2.5f, 0.6f) : 0.0f; }

// A wheel as a solid: `at` is where it would stand on bare ground.
Solid tyreOf(const Pusher& wheel, float lift) {
    constexpr int kRound = 18;
    Solid s;
    const float r = wheel.half;
    const V3 ahead{std::cos(wheel.facing), std::sin(wheel.facing), 0.0f}, side{-ahead.y, ahead.x, 0.0f};
    s.middle = wheel.at + V3{0.0f, 0.0f, r + lift};
    for (int i = 0; i < kRound; ++i) {
        const float a = 6.2831853f * (static_cast<float>(i) + 0.5f) / kRound, m = 6.2831853f * static_cast<float>(i) / kRound;
        const V3 rim = ahead * (std::sin(a) * r) + V3{0.0f, 0.0f, -std::cos(a) * r};
        s.corners.push_back(s.middle + rim + side * wheel.wide);
        s.corners.push_back(s.middle + rim - side * wheel.wide);
        const V3 out = ahead * std::sin(m) + V3{0.0f, 0.0f, -std::cos(m)};
        s.faces.push_back({out, dot(out, s.middle) + r * std::cos(3.14159265f / kRound)});
    }
    s.faces.push_back({side, dot(side, s.middle) + wheel.wide});
    s.faces.push_back({side * -1.0f, -dot(side, s.middle) + wheel.wide});
    s.reach = std::hypot(r, wheel.wide);
    return s;
}

}  // namespace

V3 turn(const Quat& q, const V3& v) {
    const V3 u{q.x, q.y, q.z};
    const V3 t = cross(u, v) * 2.0f;
    return v + t * q.w + cross(u, t);
}

V3 unturn(const Quat& q, const V3& v) { return turn(Quat{-q.x, -q.y, -q.z, q.w}, v); }

// Weighs a hull (corners and sides in any frame): the volume, the spread and the middle, `own` where that is known better.
static void weighHull(Shape& s, const V3* own) {
    // The hull in slices from one point inside: its volume, middle and spread.
    V3 in;
    for (const V3& p : s.corners) in += p * (1.0f / static_cast<float>(s.corners.size()));
    double volume = 0.0;
    std::array<double, 3> sum{};
    std::array<double, 6> squares{};  // about `in`
    for (const Shape::Face& f : s.faces) {
        const V3 a = s.corners[f.round[0]] - in;
        for (size_t i = 1; i + 1 < f.round.size(); ++i) {
            const V3 b = s.corners[f.round[i]] - in;
            const V3 c = s.corners[f.round[i + 1]] - in;
            const double v = std::fabs(static_cast<double>(dot(a, cross(b, c)))) / 6.0;
            const V3 all = a + b + c;
            volume += v;
            sum[0] += v * static_cast<double>(all.x) / 4.0;
            sum[1] += v * static_cast<double>(all.y) / 4.0;
            sum[2] += v * static_cast<double>(all.z) / 4.0;
            const auto second = [v](float a1, float b1, float c1, float s1, float a2, float b2, float c2, float s2) {
                return v / 20.0 * (static_cast<double>(a1) * a2 + static_cast<double>(b1) * b2 + static_cast<double>(c1) * c2 + static_cast<double>(s1) * s2);
            };
            squares[0] += second(a.x, b.x, c.x, all.x, a.x, b.x, c.x, all.x);
            squares[1] += second(a.y, b.y, c.y, all.y, a.y, b.y, c.y, all.y);
            squares[2] += second(a.z, b.z, c.z, all.z, a.z, b.z, c.z, all.z);
            squares[3] += second(a.x, b.x, c.x, all.x, a.y, b.y, c.y, all.y);
            squares[4] += second(a.x, b.x, c.x, all.x, a.z, b.z, c.z, all.z);
            squares[5] += second(a.y, b.y, c.y, all.y, a.z, b.z, c.z, all.z);
        }
    }
    volume = std::max(volume, 1e-9);
    s.volume = static_cast<float>(volume);
    V3 hullMiddle{static_cast<float>(sum[0] / volume), static_cast<float>(sum[1] / volume), static_cast<float>(sum[2] / volume)};
    const V3 middle = own != nullptr ? *own - in : hullMiddle;
    // The spread about the weight's own middle, never less than a small ball's (a thin rod must not spin up without end).
    const std::array<double, 3> m{middle.x, middle.y, middle.z}, h{hullMiddle.x, hullMiddle.y, hullMiddle.z};
    const auto about = [&](size_t k, size_t a, size_t b) {
        return squares[k] / volume - h[a] * h[b] + (m[a] - h[a]) * (m[b] - h[b]);
    };
    const double xx = about(0, 0, 0), yy = about(1, 1, 1), zz = about(2, 2, 2);
    const double floor = 2e-5 + 0.04 * std::max({xx, yy, zz});
    s.spread = {static_cast<float>(yy + zz + floor), static_cast<float>(xx + zz + floor), static_cast<float>(xx + yy + floor),
                static_cast<float>(-about(3, 0, 1)), static_cast<float>(-about(4, 0, 2)), static_cast<float>(-about(5, 1, 2))};
    s.centre = in + middle;
    s.reach = 0.0f;
    s.inner = 1e9f;
    for (V3& p : s.corners) {
        p -= s.centre;
        s.reach = std::max(s.reach, length(p));
    }
    for (Shape::Face& f : s.faces) {
        f.at -= dot(f.out, s.centre);
        s.inner = std::min(s.inner, f.at);
    }
    s.inner = std::clamp(s.inner, 0.0f, s.reach);
}

namespace {

// What still sticks out through its flat sides becomes corners too, the farthest first: a cheek or a knuckle between two corners
// would lie in the ground.
void closeIn(Shape& s, const V3* points, size_t count) {
    constexpr size_t kEach = 5;
    constexpr int kRounds = 7;
    const size_t room = static_cast<size_t>(kMaxCorners);
    std::vector<size_t> outside(count);  // what is in once stays in: the hull only grows
    for (size_t i = 0; i < count; ++i) outside[i] = i;
    for (int round = 0; round < kRounds && s.corners.size() < room; ++round) {
        std::vector<std::pair<float, size_t>> out;
        for (const Shape::Face& f : s.faces) {
            float most = kSticksOut;
            size_t best = count;
            for (const size_t i : outside) {
                const float d = dot(f.out, points[i]) - f.at;
                if (d > most) {
                    most = d;
                    best = i;
                }
            }
            if (best < count) out.emplace_back(most, best);
        }
        if (out.empty()) return;
        outside.erase(std::remove_if(outside.begin(), outside.end(), [&](size_t i) {
            return std::none_of(s.faces.begin(), s.faces.end(), [&](const Shape::Face& f) { return dot(f.out, points[i]) - f.at > kSticksOut; });
        }), outside.end());
        std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
        // (One bump shows through several sides: once.)
        std::vector<V3> added;
        for (const auto& o : out) {
            const V3 p = points[o.second];
            const bool same = std::any_of(added.begin(), added.end(), [&](const V3& q) { return dot(q - p, q - p) < o.first * o.first * 9.0f; });
            if (added.size() >= kEach || s.corners.size() + added.size() >= room) break;
            if (same) continue;
            added.push_back(p);
        }
        s.corners.insert(s.corners.end(), added.begin(), added.end());
        sides(s.corners, s.faces);
    }
}

}  // namespace

Shape makeShape(const V3* points, size_t count, const uint32_t* triangles, size_t indices) {
    Shape s;
    s.corners = standOut(points, count);
    sides(s.corners, s.faces);
    closeIn(s, points, count);
    V3 in;
    for (const V3& p : s.corners) in += p * (1.0f / static_cast<float>(s.corners.size()));
    // The model's own weight, where its skin is closed: a hammer's hull is even, the hammer is not. An open one: its skin's middle.
    V3 middle;
    bool known = false;
    float filled = 0.0f;
    if (triangles != nullptr && indices >= 12) {
        Shape hull = s;
        weighHull(hull, nullptr);
        const double hullVolume = static_cast<double>(hull.volume);
        double solid = 0.0, skin = 0.0;
        std::array<double, 3> solidSum{}, skinSum{};
        for (size_t i = 0; i + 2 < indices; i += 3) {
            if (triangles[i] >= count || triangles[i + 1] >= count || triangles[i + 2] >= count) continue;
            const V3 a = points[triangles[i]] - in, b = points[triangles[i + 1]] - in, c = points[triangles[i + 2]] - in;
            const double v = static_cast<double>(dot(a, cross(b, c))) / 6.0;
            const double area = static_cast<double>(length(cross(b - a, c - a))) * 0.5;
            const V3 all = a + b + c;
            solid += v;
            skin += area;
            const std::array<double, 3> part{all.x, all.y, all.z};
            for (size_t k = 0; k < 3; ++k) {
                solidSum[k] += v * part[k] / 4.0;
                skinSum[k] += area * part[k] / 3.0;
            }
        }
        const double share = std::fabs(solid) / hullVolume;
        const bool closed = share > 0.08 && share < 1.15;
        if (closed) filled = static_cast<float>(std::fabs(solid));
        const auto& from = closed ? solidSum : skinSum;
        const double over = closed ? solid : skin;
        if (std::fabs(over) > 1e-12) {
            const V3 own{static_cast<float>(from[0] / over), static_cast<float>(from[1] / over), static_cast<float>(from[2] / over)};
            bool within = true;
            for (const Shape::Face& f : s.faces) within = within && dot(f.out, own + in) < f.at;
            if (within) {
                middle = own + in;
                known = true;
            }
        }
    }
    weighHull(s, known ? &middle : nullptr);
    // An open skin (a severed limb's): a head fills its hull, a bent arm about half of it.
    s.solid = filled > 0.0f ? filled : s.volume * std::clamp(1.25f - 0.36f * s.reach / std::cbrt(s.volume), 0.5f, 0.95f);
    return s;
}

Shape scaled(const Shape& shape, const V3& by) {
    Shape s = shape;
    const V3 k{std::max(std::fabs(by.x), 1e-3f), std::max(std::fabs(by.y), 1e-3f), std::max(std::fabs(by.z), 1e-3f)};
    const auto grow = [&k](const V3& v) { return V3{v.x * k.x, v.y * k.y, v.z * k.z}; };
    for (V3& p : s.corners) p = grow(p + shape.centre);
    for (Shape::Face& f : s.faces) {
        f.out = unit(V3{f.out.x / k.x, f.out.y / k.y, f.out.z / k.z});
        f.at = dot(f.out, s.corners[f.round[0]]);
    }
    const V3 middle = grow(shape.centre);
    weighHull(s, &middle);
    s.solid = shape.solid * k.x * k.y * k.z;
    return s;
}

Kind kindFromName(const std::string& name) {
    static constexpr std::array<const char*, static_cast<size_t>(Kind::Count)> kNames{"hard", "wood", "metal", "stone", "glass", "flesh", "cloth"};
    for (size_t i = 0; i < kNames.size(); ++i) {
        if (name == kNames[i]) return static_cast<Kind>(i);
    }
    return Kind::Hard;
}

Kind kindOf(const Def& def) {
    const std::string own = def.text("looseKind", "");
    if (!own.empty()) return kindFromName(own);
    const auto has = [&def](const char* list, const char* word) {
        for (size_t i = 0; i < def.count(list); ++i) {
            if (def.textAt(list, i).find(word) != std::string::npos) return true;
        }
        return false;
    };
    for (const char* stuff : {"stuffProps.categories", "stuffCategories"}) {
        if (has(stuff, "Metallic")) return Kind::Metal;
        if (has(stuff, "Woody")) return Kind::Wood;
        if (has(stuff, "Stony")) return Kind::Stone;
        if (has(stuff, "Fabric") || has(stuff, "Leathery")) return Kind::Cloth;
    }
    if (has("thingCategories", "Meat") || has("thingCategories", "BodyParts") || has("thingCategories", "MechBody")) return Kind::Flesh;
    if (has("thingCategories", "Stone") || has("thingCategories", "Chunk") || def.defName().rfind("Chunk", 0) == 0) return Kind::Stone;
    if (has("thingCategories", "Textile") || has("thingCategories", "Leather") || def.has("apparel")) return Kind::Cloth;
    if (has("thingCategories", "Weapon") || has("thingCategories", "Metal") || def.has("verbs") || def.has("weaponSlot")) return Kind::Metal;
    return Kind::Hard;
}

Rules readRules(const DefDatabase& defs) {
    Rules r;
    const Def* def = defs.find("Rules", "LooseRules");
    if (def == nullptr) return r;
    static constexpr std::array<const char*, static_cast<size_t>(Kind::Count)> kNames{"hard", "wood", "metal", "stone", "glass", "flesh", "cloth"};
    for (size_t i = 0; i < kNames.size(); ++i) {
        Stuff& s = r.stuff[i];
        const std::string base = std::string("kinds.") + kNames[i] + ".";
        const auto read = [def, &base](const char* name, float& to) { to = static_cast<float>(def->number((base + name).c_str(), to)); };
        read("friction", s.friction);
        read("bounce", s.bounce);
        read("rolls", s.rolls);
        read("grips", s.grips);
        read("density", s.density);
        read("squash", s.squash);
        read("wobbleHz", s.wobbleHz);
        read("wobbleFade", s.wobbleFade);
        read("flop", s.flop);
    }
    const auto whole = [def](const char* name, int& to) { to = static_cast<int>(def->number(name, to)); };
    const auto real = [def](const char* name, float& to) { to = static_cast<float>(def->number(name, to)); };
    whole("fullAwake", r.fullAwake);
    whole("maxAwake", r.maxAwake);
    whole("maxThings", r.maxThings);
    real("fullMetres", r.fullMetres);
    real("nearMetres", r.nearMetres);
    real("maxSpeed", r.maxSpeed);
    real("shotNs", r.shotNs);
    real("shotMaxNs", r.shotMaxNs);
    real("blowNs", r.blowNs);
    real("kickNs", r.kickNs);
    real("blastNs", r.blastNs);
    real("footForce", r.footForce);
    real("leash", r.leash);
    whole("jointedFull", r.jointedFull);
    whole("jointedAwake", r.jointedAwake);
    real("sink", r.sink);
    for (size_t i = 0; i < def->count("joints"); ++i) {
        const std::string base = "joints." + std::to_string(i) + ".";
        JointKind kind;
        const std::string way = def->text((base + "way").c_str(), "ball");
        kind.way = way == "hinge" ? JointKind::Way::Hinge : way == "finger" ? JointKind::Way::Finger : way == "fixed" ? JointKind::Way::Fixed : way == "drape" ? JointKind::Way::Drape : JointKind::Way::Ball;
        kind.bend = static_cast<float>(def->number((base + "bend").c_str(), 35.0)) * 0.01745329f;
        kind.twist = static_cast<float>(def->number((base + "twist").c_str(), 15.0)) * 0.01745329f;
        for (size_t k = 0; k < def->count((base + "words").c_str()); ++k) kind.words.push_back(def->textAt((base + "words").c_str(), k));
        r.joints.push_back(std::move(kind));
    }
    for (size_t i = 0; i < def->count("hangs"); ++i) {
        const std::string base = "hangs." + std::to_string(i) + ".";
        HangKind kind;
        kind.name = def->text((base + "name").c_str(), "");
        kind.on = def->text((base + "on").c_str(), "");
        for (size_t w = 0; w < def->count((base + "ways").c_str()); ++w) {
            const std::string at = base + "ways." + std::to_string(w) + ".";
            HangKind::Way way;
            const auto part = [def, &at](const char* name, float& to) { to = static_cast<float>(def->number((at + name).c_str(), static_cast<double>(to))); };
            for (size_t k = 0; k < def->count((at + "words").c_str()); ++k) way.words.push_back(def->textAt((at + "words").c_str(), k));
            part("low", way.low);
            part("high", way.high);
            part("rest", way.rest);
            part("hold", way.hold);
            part("fade", way.fade);
            part("needs", way.needs);
            kind.ways.push_back(std::move(way));
        }
        r.hangs.push_back(std::move(kind));
    }
    return r;
}

Quat restTurn(const Shape& shape, const Quat& any, const V3& groundUp) {
    const Quat now = unit(any);
    if (shape.faces.empty()) return now;
    const V3 down = unturn(now, groundUp) * -1.0f;
    const V3 fall = unturn(now, V3{0.0f, 0.0f, -1.0f});  // (nearly `down`; a slope's own way of tipping things)
    // Which side it is going down on: the one nearly down already, else of the sides that meet in its lowest corner the one its
    // weight tips it towards. Then over its edges for as long as its weight hangs past one. Each turn brings the weight lower.
    size_t face = 0;
    for (size_t i = 1; i < shape.faces.size(); ++i) {
        if (dot(shape.faces[i].out, down) > dot(shape.faces[face].out, down)) face = i;
    }
    if (dot(shape.faces[face].out, down) < 0.9994f) {
        size_t low = 0;
        for (size_t i = 1; i < shape.corners.size(); ++i) {
            if (dot(shape.corners[i], down) > dot(shape.corners[low], down)) low = i;
        }
        const V3 tips = cross(shape.corners[low] * -1.0f, fall);  // the way its weight turns it about that corner
        float best = -2.0f;
        for (size_t i = 0; i < shape.faces.size(); ++i) {
            const auto& round = shape.faces[i].round;
            if (std::find(round.begin(), round.end(), static_cast<uint8_t>(low)) == round.end()) continue;
            const float level = dot(shape.faces[i].out, down);
            if (dot(cross(shape.faces[i].out, down), tips) > 0.0f && level > best) {
                best = level;
                face = i;
            }
        }
    }
    const V3 lean = fall - down;
    for (size_t guard = 0; guard < shape.faces.size() + 4; ++guard) {
        const Shape::Face& f = shape.faces[face];
        const V3 weigh = unit(f.out + lean * 0.7f);
        const V3 under = weigh * (f.at / std::max(dot(weigh, f.out), 0.2f));
        float worst = shape.reach * 0.004f;
        size_t from = 0, to = 0;
        for (size_t i = 0; i < f.round.size(); ++i) {
            const V3& a = shape.corners[f.round[i]];
            const V3& b = shape.corners[f.round[(i + 1) % f.round.size()]];
            V3 side = unit(cross(b - a, f.out));
            V3 mid;
            for (const uint8_t c : f.round) mid += shape.corners[c] * (1.0f / static_cast<float>(f.round.size()));
            if (dot(side, mid - a) > 0.0f) side = side * -1.0f;
            const float past = dot(side, under - a);
            if (past > worst) {
                worst = past;
                from = f.round[i];
                to = f.round[(i + 1) % f.round.size()];
            }
        }
        size_t next = face;
        for (size_t i = 0; i < shape.faces.size(); ++i) {
            if (i == face || shape.faces[i].at >= f.at - 1e-5f) continue;
            const Shape::Face& other = shape.faces[i];
            const auto has = [&other](size_t c) { return std::find(other.round.begin(), other.round.end(), static_cast<uint8_t>(c)) != other.round.end(); };
            if (from != to) {
                if (has(from) && has(to)) next = i;
                continue;
            }
            // Side by side at a slight angle they stand for a round side: it rolls on down to the lowest.
            if (dot(other.out, f.out) > 0.68f && (next == face || other.at < shape.faces[next].at)) next = i;
        }
        if (next == face) break;
        face = next;
    }
    return turnedBy(now, between(turn(now, shape.faces[face].out), groundUp * -1.0f));
}

float restHeight(const Shape& shape, const Quat& turned, const V3& groundUp) {
    float low = 0.0f;
    for (const V3& c : shape.corners) low = std::min(low, dot(turn(turned, c), groundUp));
    return -low;
}

struct LooseWorld::Body {
    Id id = 0;
    std::shared_ptr<const Shape> shape;
    Kind kind = Kind::Hard;
    How how = How::Rest;
    float kg = 1.0f;
    float light = 1.0f;  // one over its weight
    Sym easy{};          // one over its spread, in its own frame
    V3 at;               // its centre of mass
    Quat turned;
    V3 speed, spin;
    V3 shift;            // out of what it is in, this step
    V3 wasAt;            // a step ago, to draw between two
    Quat wasTurned;
    float quiet = 0.0f;
    bool grounded = false;
    bool leaning = false;  // on something other than the ground
    bool pressed = false;  // somebody walks or drives into it
    bool leashed = false;
    float homeX = 0.0f, homeY = 0.0f, leash = 0.36f;
    std::shared_ptr<Whole> whole;  // one of the parts of a thing with joints
    int part = 0;
    float flown = 0.0f;    // seconds since it was let go
    float shuffled = 0.0f; // seconds it has moved only a little, on and among others
    bool easing = false;   // rolling over the last of the way to `lies`
    Quat lies;
    // What is round it, looked up again as it moves.
    bool looked = false;
    V3 lookedAt;
    V3 groundUp{0.0f, 0.0f, 1.0f};
    float groundZ = 0.0f;  // under lookedAt
    std::vector<Solid> blocks;
    std::vector<uint32_t> near;
    Solid solid;
    bool solidNow = false;
    // Soft: a spring along `soft` (its own frame), and a limp end's swing.
    V3 soft{0.0f, 0.0f, 1.0f};
    float give = 0.0f, giveSpeed = 0.0f;
    V3 flop, flopSpeed;
    // What hangs on it, and how each of its ways stands and swings now.
    struct Hung {
        Hang hang;
        std::vector<float> on, speed;
        V3 rootSpeed, rootAt;
    };
    std::vector<Hung> hung;
    bool swinging = false;  // it lies still, what hangs on it does not yet
    float hungStill = 0.0f, hungFor = 0.0f;
    V3 spinWas;
    float struck = 0.0f;
    V3 struckAt;
    uint64_t since = 0;    // when it was last knocked, for what is forgotten first
    float away = 0.0f;
    // The worked-out arc.
    V3 from, sent, stop;
    Quat arcTurn;
    float arcLand = 0.0f, arcEnd = 0.0f, arcNow = 0.0f;

    V3 pointSpeed(const V3& p) const { return speed + cross(spin, p - at); }
    V3 ease(const V3& v) const { return turn(turned, mul(easy, unturn(turned, v))); }
    void push(const V3& ns, const V3& p) {
        speed += ns * light;
        spin += ease(cross(p - at, ns));
    }
    const Solid& placed() {
        if (!solidNow) {
            solid.corners.resize(shape->corners.size());
            for (size_t i = 0; i < shape->corners.size(); ++i) solid.corners[i] = at + turn(turned, shape->corners[i]);
            solid.faces.resize(shape->faces.size());
            for (size_t i = 0; i < shape->faces.size(); ++i) {
                const V3 out = turn(turned, shape->faces[i].out);
                solid.faces[i] = {out, shape->faces[i].at + dot(out, at)};
            }
            solid.middle = at;
            solid.reach = shape->reach;
            solidNow = true;
        }
        return solid;
    }
    float groundAt(const V3& p) const {
        return groundZ - ((p.x - lookedAt.x) * groundUp.x + (p.y - lookedAt.y) * groundUp.y) / std::max(groundUp.z, 0.2f);
    }
};

// Parts held together by joints. The first one's id is the thing's.
struct LooseWorld::Whole {
    struct Link {
        Body* a = nullptr;  // the part it hangs from
        Body* b = nullptr;
        V3 onA, onB;        // from their middles, in their own frames
        V3 axis;            // the same in both as it was taken up
        float low = 0.0f, high = 0.0f, swing = 0.0f;
        // This step's.
        V3 ra, rb, drift;
        Sym hold{};
        V3 held;            // newton seconds, kept from step to step
        V3 pin, lean;       // the axes the two limits work about, in the world
        float pinWeigh = 0.0f, leanWeigh = 0.0f;
        float lowWant = 0.0f, highWant = 0.0f, leanWant = 0.0f;
        float lowPush = 0.0f, highPush = 0.0f, leanPush = 0.0f;
        V3 dragged;
        float drag = 0.0f, dragWeigh = 0.0f;
    };
    std::vector<Body*> parts;
    std::vector<Link> links;
    std::vector<uint8_t> apart;  // whether two of its parts may touch: not neighbours, nor what was drawn overlapping
    float kg = 0.0f;
    bool mayTouch(int a, int b) const { return apart[static_cast<size_t>(a) * parts.size() + static_cast<size_t>(b)] != 0; }
    V3 middle() const {
        V3 sum;
        for (const Body* p : parts) sum += p->at * (p->kg / kg);
        return sum;
    }
    // Far off it is one stiff piece in the pose it had, and each part's place in it.
    std::unique_ptr<Body> stiff;
    std::vector<std::pair<V3, Quat>> places;
};

struct LooseWorld::Touch {
    Body* a = nullptr;
    Body* b = nullptr;        // null: the ground, a block, a pusher
    int pusher = kNone;
    V3 at, out, side, cross2;
    V3 pushSpeed;             // a pusher's own
    float pushLight = 0.0f;
    float normal = 0.0f, slide1 = 0.0f, slide2 = 0.0f;  // newton seconds so far
    float weigh = 1.0f, weigh1 = 1.0f, weigh2 = 1.0f;
    float want = 0.0f;        // the speed apart it must end with
    float grip = 0.6f;
    float limit = 1e9f;
    float hit = 0.0f;
};

LooseWorld::LooseWorld(const Rules& rules) : rules_(rules) {
    place_.ground = [](float, float, float) { return 0.0f; };
    place_.blocks = [](float, float, float, float, float, std::vector<Block>&) {};
}
LooseWorld::~LooseWorld() = default;

void LooseWorld::setPlace(Place place) {
    if (place.ground) place_.ground = std::move(place.ground);
    if (place.blocks) place_.blocks = std::move(place.blocks);
}

LooseWorld::Body* LooseWorld::find(Id id) {
    const uint32_t slot = (id & 0xffffu);
    if (slot == 0 || slot > index_.size() || turns_[slot - 1] != static_cast<uint16_t>(id >> 16)) return nullptr;
    const uint32_t at = index_[slot - 1];
    return at < bodies_.size() ? bodies_[at].get() : nullptr;
}
const LooseWorld::Body* LooseWorld::find(Id id) const { return const_cast<LooseWorld*>(this)->find(id); }

LooseWorld::Body* LooseWorld::make(const Lump& thing, const std::shared_ptr<const Shape>& shape, float kg) {
    uint32_t slot = 0;
    if (!free_.empty()) {
        slot = free_.back();
        free_.pop_back();
    } else {
        index_.push_back(0);
        turns_.push_back(0);
        slot = static_cast<uint32_t>(index_.size());
    }
    auto body = std::make_unique<Body>();
    body->id = (static_cast<uint32_t>(turns_[slot - 1]) << 16) | slot;
    body->shape = shape;
    body->kind = thing.kind;
    body->kg = std::max(kg, 0.02f);
    body->light = 1.0f / body->kg;
    Sym heavy = shape->spread;
    for (float& v : heavy) v *= body->kg;
    body->easy = inverse(heavy);
    body->turned = unit(thing.turned);
    body->at = thing.at + turn(body->turned, shape->centre);
    body->wasAt = body->at;
    body->wasTurned = body->turned;
    body->leashed = thing.leashed;
    body->homeX = thing.homeX;
    body->homeY = thing.homeY;
    body->leash = thing.leash > 0.0f ? thing.leash : rules_.leash;
    body->since = ++clock_;
    index_[slot - 1] = static_cast<uint32_t>(bodies_.size());
    bodies_.push_back(std::move(body));
    return bodies_.back().get();
}

Id LooseWorld::add(const Lump& thing) {
    if (!thing.shape || thing.shape->corners.empty()) return 0;
    if (static_cast<int>(bodies_.size()) - wholeParts_ + wholes_ >= std::min(rules_.maxThings, 30000) || bodies_.size() > 60000) {
        const Body* oldest = nullptr;
        for (const auto& b : bodies_) {
            if (b->how == How::Rest && (oldest == nullptr || b->since < oldest->since)) oldest = b.get();
        }
        if (oldest == nullptr) return 0;
        remove(oldest->id);
    }
    return make(thing, thing.shape, thing.kg)->id;
}

Id LooseWorld::addJointed(const std::vector<Part>& parts, const Lump& thing, const std::vector<Pose>* posed) {
    float volume = 0.0f;
    for (const Part& p : parts) {
        if (!p.shape || p.shape->corners.empty()) return 0;
        volume += p.shape->solid;
    }
    if (parts.empty() || parts.size() > 200 || (posed != nullptr && posed->size() != parts.size())) return 0;
    Lump first = thing;
    first.shape = parts[0].shape;
    if (posed != nullptr) {
        first.at = posed->front().at;
        first.turned = posed->front().turned;
    }
    if (parts.size() == 1) return add(first);
    const Id id = add(first);  // (it makes room)
    if (id == 0) return 0;
    auto whole = std::make_shared<Whole>();
    // By what each takes up, but none so light that its neighbour throws it about.
    std::vector<float> weights;
    for (const Part& p : parts) weights.push_back(std::max(p.shape->solid / std::max(volume, 1e-9f), 0.012f));
    float all = 0.0f;
    for (const float w : weights) all += w;
    drop(id);
    for (size_t i = 0; i < parts.size(); ++i) {
        Lump one = thing;
        if (posed != nullptr) {
            one.at = (*posed)[i].at;
            one.turned = (*posed)[i].turned;
        }
        Body* body = make(one, parts[i].shape, std::max(thing.kg, 0.02f) * weights[i] / all);
        body->whole = whole;
        body->part = static_cast<int>(i);
        body->leashed = thing.leashed && i == 0;
        whole->parts.push_back(body);
        whole->kg += body->kg;
    }
    const size_t n = parts.size();
    whole->apart.assign(n * n, 1);
    std::vector<Spot> spots;
    V3 out;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j) {
            const bool tied = i == j || parts[i].joint.parent == static_cast<int>(j) || parts[j].joint.parent == static_cast<int>(i);
            if (tied || meet(whole->parts[i]->placed(), whole->parts[j]->placed(), out, spots)) whole->apart[i * n + j] = whole->apart[j * n + i] = 0;
        }
    }
    for (size_t i = 1; i < n; ++i) {
        const Joint& joint = parts[i].joint;
        Whole::Link link;
        link.a = whole->parts[static_cast<size_t>(std::clamp(joint.parent, 0, static_cast<int>(i) - 1))];
        link.b = whole->parts[i];
        link.onA = joint.at - link.a->shape->centre;
        link.onB = joint.at - link.b->shape->centre;
        link.axis = unit(joint.axis);
        link.low = std::min(joint.low, 0.0f);
        link.high = std::max(joint.high, 0.0f);
        link.swing = std::max(joint.swing, 0.02f);
        whole->links.push_back(link);
    }
    ++wholes_;
    wholeParts_ += static_cast<int>(n);
    return whole->parts[0]->id;
}

void LooseWorld::remove(Id id) {
    const Body* body = find(id);
    if (body == nullptr) return;
    if (const std::shared_ptr<Whole> whole = body->whole) {
        --wholes_;
        wholeParts_ -= static_cast<int>(whole->parts.size());
        for (const Body* part : whole->parts) drop(part->id);
        return;
    }
    drop(id);
}

void LooseWorld::drop(Id id) {
    if (find(id) == nullptr) return;
    const uint32_t slot = id & 0xffffu;
    const uint32_t at = index_[slot - 1];
    if (at + 1 != bodies_.size()) {
        bodies_[at] = std::move(bodies_.back());
        index_[(bodies_[at]->id & 0xffffu) - 1] = at;
    }
    bodies_.pop_back();
    index_[slot - 1] = 0xffffffffu;
    ++turns_[slot - 1];
    free_.push_back(slot);
}

void LooseWorld::clear() {
    while (!bodies_.empty()) remove(bodies_.back()->id);
    moved_.clear();
}

void LooseWorld::wake(Body& body) {
    body.quiet = 0.0f;
    body.easing = false;
    if (body.how != How::Rest) return;
    body.how = How::Full;
    body.flown = 0.0f;
    body.looked = false;
    body.wasAt = body.at;
    body.wasTurned = body.turned;
    body.since = ++clock_;
    if (body.whole) {
        for (Body* part : body.whole->parts) wake(*part);
    }
    // What lay on it falls after it.
    const float reach = body.shape->reach;
    for (const auto& other : bodies_) {
        if (other->how != How::Rest || other->at.z < body.at.z) continue;
        const float room = reach + other->shape->reach;
        if (dot(other->at - body.at, other->at - body.at) < room * room * 0.9f) wake(*other);
    }
}

void LooseWorld::restrain(Body& body) const {
    body.speed = most(body.speed, rules_.maxSpeed);
    body.spin = most(body.spin, 34.0f);
    if (!body.leashed) return;
    // It has to come down where the sim has it: it may hop, not travel.
    body.speed.z = std::min(body.speed.z, 3.4f);
    const float air = 2.0f * std::max(body.speed.z, 0.0f) / kG + 0.22f;
    const float flat = std::hypot(body.speed.x, body.speed.y);
    const float allowed = body.leash * 1.5f / air;
    if (flat > allowed) {
        body.speed.x *= allowed / flat;
        body.speed.y *= allowed / flat;
    }
}

void LooseWorld::fling(Id id, const V3& speed, const V3& spin) {
    Body* body = find(id);
    if (body == nullptr) return;
    wake(*body);
    leaveArc(*body);
    ++knocks_;
    if (!body->whole) {
        body->speed = speed;
        body->spin = spin;
        restrain(*body);
        return;
    }
    const V3 middle = body->whole->middle();
    for (Body* part : body->whole->parts) {
        part->speed = speed + cross(spin, part->at - middle);
        part->spin = spin;
        restrain(*part);
    }
}

// The part of a jointed thing that is at a point, or nearest it.
LooseWorld::Body* LooseWorld::struckPart(Body& body, const V3& at) const {
    if (!body.whole) return &body;
    Body* best = &body;
    float least = 1e9f;
    for (Body* part : body.whole->parts) {
        const V3 p = unturn(part->turned, at - part->at);
        float off = -1e9f;
        for (const Shape::Face& f : part->shape->faces) off = std::max(off, dot(f.out, p) - f.at);
        if (off < least) {
            least = off;
            best = part;
        }
    }
    return best;
}

void LooseWorld::knock(Id id, const V3& ns, const V3& at) {
    Body* body = find(id);
    if (body != nullptr) hit(*struckPart(*body, at), ns, at);
}

void LooseWorld::hit(Body& body, const V3& ns, const V3& at) {
    const float gain = length(ns) * body.light;
    // Too light a touch for its weight: the ground holds it.
    if (body.how == How::Rest && gain < 0.12f) return;
    wake(body);
    leaveArc(body);
    const float share = gain > rules_.maxSpeed ? rules_.maxSpeed / gain : 1.0f;
    V3 where = at - body.at;
    where = most(where, body.shape->reach);
    body.push(ns * share, body.at + where);
    if (body.whole && share < 1.0f) {
        // More than the hand alone can take goes into all that hangs on it.
        const V3 rest = most(ns * ((1.0f - share) / body.whole->kg), rules_.maxSpeed);
        for (Body* part : body.whole->parts) part->speed += rest;
    }
    strike(body, std::min(gain, 6.0f) * 0.6f, body.at + where, unit(ns) * 1.0f);
    restrain(body);
    ++knocks_;
}

Id LooseWorld::shot(const V3& from, const V3& to, float ns) {
    const V3 way = to - from;
    const float far = length(way);
    if (far < 1e-4f) return 0;
    const V3 dir = way * (1.0f / far);
    float best = far;
    Body* struck = nullptr;
    for (const auto& b : bodies_) {
        const V3 off = b->at - from;
        const float along = std::clamp(dot(off, dir), 0.0f, far);
        const V3 miss = off - dir * along;
        const float reach = b->shape->reach;
        if (dot(miss, miss) > reach * reach) continue;
        // Its hull, in its own frame.
        const V3 o = unturn(b->turned, from - b->at);
        const V3 d = unturn(b->turned, dir);
        float in = 0.0f, out = far;
        for (const Shape::Face& f : b->shape->faces) {
            const float closing = dot(f.out, d);
            const float gap = f.at + 0.01f - dot(f.out, o);  // (a finger's width of kindness)
            if (std::fabs(closing) < 1e-6f) {
                if (gap < 0.0f) out = -1.0f;
            } else if (closing < 0.0f) {
                in = std::max(in, gap / closing);
            } else {
                out = std::min(out, gap / closing);
            }
            if (in > out) break;
        }
        if (in <= out && in < best) {
            best = in;
            struck = b.get();
        }
    }
    if (struck == nullptr) return 0;
    const float push = std::min(ns, rules_.shotMaxNs);
    // A little up off the ground, as a thing on the ground can only go up or along.
    hit(*struck, (dir + V3{0.0f, 0.0f, 0.18f}) * push, from + dir * best);
    return struck->whole ? struck->whole->parts[0]->id : struck->id;
}

int LooseWorld::blast(const V3& at, float metres, float strength) {
    int count = 0;
    std::vector<Id> near;
    std::vector<const Whole*> whole;
    const float reach = std::max(metres, 0.1f) * 2.0f;
    for (const auto& b : bodies_) {
        if (dot(b->at - at, b->at - at) < reach * reach) near.push_back(b->id);
    }
    for (const Id id : near) {
        Body* b = find(id);
        const V3 off = b->at - (at - V3{0.0f, 0.0f, 0.35f});
        const float away = length(off);
        const float share = std::clamp(1.0f - away / (reach + 0.35f), 0.0f, 1.0f);
        const V3 out = unit(off);
        // The wave pushes on what it sees of the thing.
        const V3 own = unturn(b->turned, out);
        float seen = 0.0f;
        for (const Shape::Face& f : b->shape->faces) {
            V3 area;
            for (size_t i = 1; i + 1 < f.round.size(); ++i) {
                area += cross(b->shape->corners[f.round[i]] - b->shape->corners[f.round[0]], b->shape->corners[f.round[i + 1]] - b->shape->corners[f.round[0]]) * 0.5f;
            }
            seen += std::max(0.0f, -dot(f.out, own)) * length(area);
        }
        const V3 up = unit(out + V3{0.0f, 0.0f, 0.45f});
        // Not through its middle: nothing is blown away without turning over.
        const V3 low = b->at - V3{0.0f, 0.0f, b->shape->inner * 0.5f} - out * (b->shape->reach * 0.3f);
        const uint64_t before = knocks_;
        hit(*b, up * (rules_.blastNs * strength * share * share * std::clamp(metres / 3.0f, 0.5f, 2.5f) * seen), low);
        if (b->whole && knocks_ != before) {
            // Every part feels it, the thing counts once.
            if (std::find(whole.begin(), whole.end(), b->whole.get()) != whole.end()) continue;
            whole.push_back(b->whole.get());
        }
        count += knocks_ != before ? 1 : 0;
    }
    return count;
}

int LooseWorld::blow(const V3& at, float metres, const V3& way, float ns) {
    int count = 0;
    std::vector<Id> near;
    for (const auto& b : bodies_) {
        const float room = metres + b->shape->reach * 0.7f;
        if (dot(b->at - at, b->at - at) >= room * room) continue;
        // Of a thing with joints the part nearest the blow takes it.
        bool nearest = true;
        if (b->whole) {
            for (const Body* part : b->whole->parts) {
                const float theirs = length(part->at - at) - part->shape->reach * 0.7f, mine = length(b->at - at) - b->shape->reach * 0.7f;
                nearest = nearest && (theirs > mine || (theirs == mine && part->part >= b->part));
            }
        }
        if (nearest) near.push_back(b->id);
    }
    const V3 dir = unit(way, {1.0f, 0.0f, 0.0f});
    for (const Id id : near) {
        Body* b = find(id);
        const V3 where = b->at - dir * (b->shape->reach * 0.6f) + V3{0.0f, 0.0f, -b->shape->inner * 0.3f};
        const uint64_t before = knocks_;
        hit(*b, unit(dir + V3{0.0f, 0.0f, 0.35f}) * ns, where);
        count += knocks_ != before ? 1 : 0;
    }
    return count;
}

int LooseWorld::gale(const std::function<V3(const V3&)>& air, float seconds) {
    if (seconds <= 0.0f) return 0;
    int count = 0;
    for (size_t i = 0; i < bodies_.size(); ++i) {
        Body& b = *bodies_[i];
        if (b.how == How::Arc) continue;  // far off: its way is worked out already
        const V3 wind = air(b.at);
        const V3 past = wind - b.speed;
        const float fast = length(past);
        if (dot(wind, wind) < 25.0f || fast < 0.5f) continue;
        // Half the air's density times its drag, on what it shows the wind.
        const float wide = 0.5f * (b.shape->reach + b.shape->inner);
        const V3 push = past * (0.6f * 1.1f * 3.14159f * wide * b.shape->inner * fast);
        const float whole = b.whole ? b.whole->kg : b.kg;
        const float holds = rules_.stuff[static_cast<size_t>(b.kind)].friction * std::max(0.0f, whole * kG - push.z * (b.whole ? static_cast<float>(b.whole->parts.size()) : 1.0f));
        if (b.how == How::Rest) {
            if (std::hypot(push.x, push.y) * (b.whole ? static_cast<float>(b.whole->parts.size()) : 1.0f) <= holds) continue;
            wake(b);
        }
        // Never faster than the wind, however light it is.
        const V3 gain = push * (seconds / std::max(b.kg, 0.01f));
        b.speed += length(gain) > fast * 0.5f ? past * 0.5f : gain;
        b.spin += V3{-past.y, past.x, 0.0f} * (std::min(seconds, 0.1f) * 0.4f);
        restrain(b);
        b.quiet = 0.0f;
        ++count;
    }
    return count;
}

int LooseWorld::stir(const V3& at, float metres) {
    int count = 0;
    for (const auto& b : bodies_) {
        const float room = metres + b->shape->reach;
        if (b->how == How::Rest && dot(b->at - at, b->at - at) < room * room) {
            wake(*b);
            ++count;
        }
    }
    return count;
}

int LooseWorld::recheck() {
    int count = 0;
    for (const auto& b : bodies_) {
        if (b->how != How::Rest) continue;
        const float under = b->at.z - place_.ground(b->at.x, b->at.y, b->at.z);
        // Higher than it can lie, or in the ground. (An arm may lie up on its own body: all of that has to hang.)
        bool high = under > b->shape->reach + 0.05f;
        if (high && b->whole) {
            for (const Body* part : b->whole->parts) high = high && part->at.z - place_.ground(part->at.x, part->at.y, part->at.z) > part->shape->reach + 0.05f;
        }
        if (high || under < b->shape->inner * 0.5f) {
            wake(*b);
            ++count;
        }
    }
    return count;
}

void LooseWorld::lift(Id id, const V3& by) {
    Body* body = find(id);
    if (body == nullptr) return;
    wake(*body);
    leaveArc(*body);
    const auto raise = [&by](Body& b) {
        b.at += by;
        b.wasAt = b.at;
        b.looked = false;
        b.solidNow = false;
    };
    if (!body->whole) return raise(*body);
    for (Body* part : body->whole->parts) raise(*part);
}

void LooseWorld::strike(Body& body, float speed, const V3& where, const V3& out) const {
    if (speed > body.struck) {
        body.struck = speed;
        body.struckAt = where;
    }
    const Stuff& s = rules_.stuff[static_cast<size_t>(body.kind)];
    const float omega = 6.2831853f * s.wobbleHz;
    if (s.squash > 0.0f && speed > 0.25f) {
        const float give = std::min(s.squash * speed / 3.0f, s.squash * 1.6f);
        if (give > std::fabs(body.give)) {
            body.soft = unturn(body.turned, out);
            body.giveSpeed = std::min(body.giveSpeed, -give * omega);
        }
    }
    if (s.flop > 0.0f && speed > 0.25f && !body.whole) {
        V3 longest;
        for (const V3& c : body.shape->corners) longest = dot(c, c) > dot(longest, longest) ? c : longest;
        const V3 swing = cross(unit(longest), unturn(body.turned, out)) * (s.flop * std::min(speed / 3.0f, 1.5f) * omega * 0.6f);
        body.flopSpeed += swing;
    }
}

void LooseWorld::soften(Body& body, float seconds) const {
    const Stuff& s = rules_.stuff[static_cast<size_t>(body.kind)];
    if (s.squash <= 0.0f && s.flop <= 0.0f) return;
    const float omega = 6.2831853f * s.wobbleHz;
    int steps = std::clamp(static_cast<int>(std::ceil(seconds * omega * 1.5f)), 1, 12);
    const float h = std::min(seconds / static_cast<float>(steps), 0.7f / omega);
    const float slow = omega * 0.6f;
    const V3 lag = unturn(body.turned, body.spin) * -0.05f;
    for (; steps > 0; --steps) {
        body.giveSpeed += (-omega * omega * body.give - 2.0f * s.wobbleFade * body.giveSpeed) * h;
        body.give = std::clamp(body.give + body.giveSpeed * h, -s.squash * 1.6f, s.squash * 1.2f);
        const V3 pull = most(lag, s.flop) - body.flop;
        body.flopSpeed += (pull * (slow * slow) - body.flopSpeed * (1.4f * s.wobbleFade)) * h;
        body.flop = most(body.flop + body.flopSpeed * h, s.flop * 1.5f);
    }
}

void LooseWorld::hang(Id id, std::vector<Hang> hangs) {
    Body* first = find(id);
    if (first == nullptr) return;
    const size_t parts = first->whole ? first->whole->parts.size() : 1;
    // All on one part each: a tongue goes where its jaw is.
    for (size_t i = 0; i < hangs.size(); ++i) {
        Hang& h = hangs[i];
        h.on = h.on >= 0 && h.on < static_cast<int>(i) ? h.on : -1;
        h.part = h.on >= 0 ? hangs[static_cast<size_t>(h.on)].part : std::clamp(h.part, 0, static_cast<int>(parts) - 1);
    }
    for (size_t p = 0; p < parts; ++p) {
        Body& body = first->whole ? *first->whole->parts[p] : *first;
        body.hung.clear();
        for (const Hang& h : hangs) {
            // (Every part knows them all by their numbers, and moves its own.)
            Body::Hung one;
            one.hang = h;
            for (const Hang::Way& w : h.ways) one.on.push_back(std::clamp(w.kind.rest, w.kind.low, w.kind.high));
            one.speed.assign(h.ways.size(), 0.0f);
            one.rootSpeed = body.pointSpeed(body.at + turn(body.turned, h.tip - body.shape->centre));
            one.rootAt = body.at + turn(body.turned, h.tip - body.shape->centre);
            body.hung.push_back(std::move(one));
        }
        body.spinWas = body.spin;
        body.swinging = !body.hung.empty();
    }
}

bool LooseWorld::hung(Id id, size_t which, size_t way, float& on) const {
    const Body* body = find(id);
    if (body == nullptr || which >= body->hung.size()) return false;
    if (body->whole) body = body->whole->parts[static_cast<size_t>(body->hung[which].hang.part)];
    const Body::Hung& one = body->hung[which];
    if (way >= one.on.size()) return false;
    on = one.on[way];
    return true;
}

// Each way is a pendulum of its own along the line it takes the tip: pulled by gravity less what the thing itself does (so in a free
// fall nothing hangs), jerked on by every knock, held back by its own flesh, and stopped by the ground.
void LooseWorld::swing(Body& body, float seconds) const {
    const V3 turned = body.spin - body.spinWas;
    body.spinWas = body.spin;
    const int steps = std::clamp(static_cast<int>(std::ceil(seconds * 120.0f)), 1, 12);
    const float h = std::min(seconds, 0.1f) / static_cast<float>(steps);
    const V3 spin = unturn(body.turned, body.spin);
    const V3 up = unturn(body.turned, body.groundUp);
    const V3 lies = body.at - body.lookedAt;
    // The ground was measured under where it was last looked at.
    const float ground = body.looked ? body.groundZ - (lies.x * body.groundUp.x + lies.y * body.groundUp.y) / std::max(body.groundUp.z, 0.2f)
                                     : place_.ground(body.at.x, body.at.y, body.at.z);
    const float high = (body.at.z - ground) * body.groundUp.z;
    float busy = 0.0f;
    // What still quivers a while after the thing itself lies dies away faster and faster, and then it is over.
    body.hungFor = body.how == How::Rest ? body.hungFor + seconds : 0.0f;
    const float tired = 1.0f + 3.0f * body.hungFor * body.hungFor;
    const auto tipOf = [&body](const Body::Hung& one) {
        V3 tip = one.hang.tip - body.shape->centre;
        for (size_t w = 0; w < one.on.size(); ++w) tip += one.hang.ways[w].moves * one.on[w];
        if (one.hang.on >= 0) tip += one.hang.carried * body.hung[static_cast<size_t>(one.hang.on)].on[0];
        return tip;
    };
    // How far the deepest of it is under the ground, and where its first way takes that point.
    const auto deepOf = [high, &up, &tipOf, &body](const Body::Hung& one, V3* moves = nullptr) {
        float deep = 0.002f - (high + dot(tipOf(one), up));
        for (const auto& edge : one.hang.edges) {
            const float d = 0.002f - (high + dot(edge[0] - body.shape->centre + edge[1] * one.on[0], up));
            if (d <= deep) continue;
            deep = d;
            if (moves != nullptr) *moves = edge[1];
        }
        return deep;
    };
    for (size_t i = 0; i < body.hung.size(); ++i) {
        Body::Hung& one = body.hung[i];
        if (one.hang.part != body.part) continue;
        const std::vector<float> was = one.on;
        const V3 root = one.hang.tip - body.shape->centre;
        const V3 rootAt = body.at + turn(body.turned, root);
        // (On a flight worked out whole nothing keeps its speed: from where it was.)
        const V3 now = body.how == How::Arc ? (rootAt - one.rootAt) * (1.0f / seconds) : body.pointSpeed(rootAt);
        one.rootAt = rootAt;
        // What it feels: how its root's speed changed, less a fall's.
        const V3 jerk = most(unturn(body.turned, (now - one.rootSpeed) * -1.0f - V3{0.0f, 0.0f, kG * seconds}), 7.0f);
        const V3 lag = cross(unturn(body.turned, turned) * -1.0f, root) * 0.35f;
        one.rootSpeed = now;
        for (int step = 0; step < steps; ++step) {
            const V3 flung = cross(cross(spin, root), spin);
            for (size_t w = 0; w < one.on.size(); ++w) {
                const Hang::Way& way = one.hang.ways[w];
                const float far = std::max(dot(way.moves, way.moves), 1e-6f);
                const float omega = 6.2831853f * way.kind.hold;
                float& on = one.on[w];
                float& speed = one.speed[w];
                speed += dot((jerk + lag) * (1.0f / static_cast<float>(steps)) + flung * h, way.moves) / far;
                speed = (speed + omega * omega * (way.kind.rest - on) * h) / (1.0f + 2.0f * way.kind.fade * tired * h);
                speed = std::clamp(speed, -30.0f, 30.0f);
                on += speed * h;
                if (on < way.kind.low || on > way.kind.high) {
                    // Against its end: flesh doesn't bounce much.
                    on = std::clamp(on, way.kind.low, way.kind.high);
                    speed *= -0.15f;
                }
            }
            // Its tip on the ground, not in it: back along the ways that lift it.
            for (int again = 0; again < 2; ++again) {
                V3 first = one.hang.ways[0].moves;
                const float deep = deepOf(one, &first);
                if (deep <= 0.0f) break;
                const auto lifts = [&](size_t w) { return dot(w == 0 ? first : one.hang.ways[w].moves, up); };
                float all = 0.0f;
                for (size_t w = 0; w < one.on.size(); ++w) all += lifts(w) * lifts(w);
                if (all < 1e-8f) break;
                for (size_t w = 0; w < one.on.size(); ++w) {
                    const Hang::Way& way = one.hang.ways[w];
                    const float lift = lifts(w);
                    one.on[w] = std::clamp(one.on[w] + deep * lift / all, way.kind.low, way.kind.high);
                    if (one.speed[w] * lift < 0.0f) one.speed[w] = 0.0f;
                }
            }
            // Between the teeth: they stand open for it, or it goes back.
            if (one.hang.on >= 0) {
                Body::Hung& under = body.hung[static_cast<size_t>(one.hang.on)];
                float needs = 0.0f;
                for (size_t w = 0; w < one.on.size(); ++w) needs += std::max(one.on[w], 0.0f) * one.hang.ways[w].kind.needs;
                if (needs > under.on[0]) {
                    const float stood = under.on[0];
                    under.on[0] = needs;
                    if (deepOf(under) > 0.0f) {
                        under.on[0] = stood;
                        for (size_t w = 0; w < one.on.size(); ++w) {
                            const HangKind::Way& kind = one.hang.ways[w].kind;
                            if (kind.needs > 0.0f && one.on[w] > 0.0f) one.on[w] = std::max(one.on[w] * std::max(stood, 0.0f) / needs, kind.low);
                        }
                    }
                }
            }
        }
        for (size_t w = 0; w < one.on.size(); ++w) busy = std::max(busy, std::fabs(one.on[w] - was[w]) / seconds);
    }
    body.hungStill = busy > 0.05f ? 0.0f : body.hungStill + seconds;
    body.swinging = body.hungStill < 0.3f && body.hungFor < 3.0f;
}

void LooseWorld::look(Body& body) const {
    const float step = std::max(0.06f, body.shape->reach * 0.35f);
    if (body.looked && dot(body.at - body.lookedAt, body.at - body.lookedAt) < step * step) return;
    body.looked = true;
    body.lookedAt = body.at;
    const float r = std::max(0.08f, body.shape->reach * 0.7f);
    const float z = body.at.z;
    body.groundZ = place_.ground(body.at.x, body.at.y, z);
    const float dx = place_.ground(body.at.x + r, body.at.y, z) - place_.ground(body.at.x - r, body.at.y, z);
    const float dy = place_.ground(body.at.x, body.at.y + r, z) - place_.ground(body.at.x, body.at.y - r, z);
    const float limit = 1.6f * r;  // a step or a drop is no slope
    body.groundUp = std::fabs(dx) > limit || std::fabs(dy) > limit ? V3{0.0f, 0.0f, 1.0f}
                                                                     : unit(V3{-dx / (2.0f * r), -dy / (2.0f * r), 1.0f});
    std::vector<Block> found;
    const float room = body.shape->reach + step + 0.15f;
    place_.blocks(body.at.x - room, body.at.y - room, body.at.x + room, body.at.y + room, body.at.z, found);
    body.blocks.clear();
    for (const Block& b : found) {
        if (b.outline.size() >= 3 && b.high > b.low) body.blocks.push_back(solidOf(b));
    }
    body.near.clear();
    for (size_t i = 0; i < bodies_.size(); ++i) {
        const Body& other = *bodies_[i];
        const float both = room + other.shape->reach + 0.3f;
        if (body.whole && other.whole == body.whole && !body.whole->mayTouch(body.part, other.part)) continue;
        if (&other != &body && other.how != How::Arc && dot(other.at - body.at, other.at - body.at) < both * both) {
            body.near.push_back(other.id);
        }
    }
}

void LooseWorld::gather(Body& body, const std::vector<Pusher>& pushers, float h, bool plain) {
    const Stuff& stuff = rules_.stuff[static_cast<size_t>(body.kind)];
    const Solid& mine = body.placed();
    body.leaning = false;
    body.pressed = false;
    std::vector<Spot> spots;
    const auto touch = [&](const V3& at, const V3& out, float deep, Body* other, int pusher, float part = 1.0f, const V3* own = nullptr) {
        Touch t;
        t.a = &body;
        t.b = other;
        t.pusher = pusher;
        t.at = at;
        t.out = out;
        t.grip = stuff.friction;
        V3 against;
        float light = body.light + dot(cross(body.ease(cross(at - body.at, out)), at - body.at), out);
        if (other != nullptr) {
            against = other->pointSpeed(at);
            light += other->light + dot(cross(other->ease(cross(at - other->at, out)), at - other->at), out);
            t.grip = std::sqrt(t.grip * rules_.stuff[static_cast<size_t>(other->kind)].friction);
        } else if (pusher != kNone) {
            const Pusher& p = pushers[static_cast<size_t>(pusher)];
            t.pushSpeed = own != nullptr ? *own : p.speed * part;
            t.pushLight = 1.0f / std::max(p.kg, 0.1f);
            light += t.pushLight;
            against = t.pushSpeed;
            t.limit = p.force * h;
            t.grip = p.wheel ? wheelGrip(stuff) : t.grip * 0.5f;
        }
        const V3 rel = body.pointSpeed(at) - against;
        const float closing = -dot(rel, out);
        t.hit = closing;
        t.want = closing > kLeastBounce ? closing * stuff.bounce : 0.0f;
        if (deep < 0.0f) t.want = std::max(t.want, 0.0f) + deep / h;  // not there yet: only as fast as it gets there
        t.weigh = 1.0f / std::max(light, 1e-6f);
        V3 slide = rel + out * closing;
        t.side = unit(slide, unit(cross(out, std::fabs(out.x) < 0.8f ? V3{1.0f, 0.0f, 0.0f} : V3{0.0f, 1.0f, 0.0f})));
        t.cross2 = cross(out, t.side);
        const auto weigh = [&](const V3& w) {
            float l = body.light + dot(cross(body.ease(cross(at - body.at, w)), at - body.at), w);
            if (other != nullptr) l += other->light + dot(cross(other->ease(cross(at - other->at, w)), at - other->at), w);
            return 1.0f / std::max(l + t.pushLight, 1e-6f);
        };
        t.weigh1 = weigh(t.side);
        t.weigh2 = weigh(t.cross2);
        touches_.push_back(t);
    };
    const auto shove = [&](const V3& out, float deep, float share, float limit = 0.03f) {
        const float by = std::min(std::max(0.0f, deep - kSlop) * 0.35f, limit) * share;
        // The farthest any one of them asks, not all of them added up.
        const float have = dot(body.shift, out);
        if (by > have) body.shift += out * (by - have);
    };
    // The ground.
    body.grounded = false;
    if (body.at.z - body.groundAt(body.at) < body.shape->reach * 1.1f + 0.05f) {
        const float ahead = std::max(0.004f, length(body.speed) * h);
        for (const V3& c : mine.corners) {
            const float gap = (c.z - body.groundAt(c)) * body.groundUp.z;
            if (gap < ahead) spots.push_back({c, -gap});
        }
        spreadOut(spots);
        for (const Spot& s : spots) {
            touch(s.at, body.groundUp, s.deep, nullptr, kNone);
            if (s.deep > -0.004f) body.grounded = true;
            shove(body.groundUp, s.deep, 1.0f);
        }
    }
    // What stands there.
    V3 out;
    for (const Solid& block : body.blocks) {
        if (!meet(mine, block, out, spots)) continue;
        body.leaning = true;
        for (const Spot& s : spots) {
            touch(s.at, out, s.deep, nullptr, kNone);
            shove(out, s.deep, 1.0f);
        }
    }
    // Whoever walks or drives into it.
    for (size_t i = 0; i < pushers.size(); ++i) {
        const Pusher& p = pushers[i];
        const float size = std::max({p.half, p.wide, p.high * 0.5f}) * 1.8f + body.shape->reach;
        const V3 mid = p.at + V3{0.0f, 0.0f, p.high * 0.5f};
        if (dot(mid - body.at, mid - body.at) > size * size) continue;
        if (p.wheel) {
            const float lift = wheelLift(p.key);
            const Solid tyre = tyreOf(p, lift);
            if (!meet(mine, tyre, out, spots)) continue;
            float needs = 0.0f;
            const bool under = climbs(p, lift, body, needs);
            const float speed = p.speed.x * std::cos(p.facing) + p.speed.y * std::sin(p.facing);
            const V3 ahead{std::cos(p.facing), std::sin(p.facing), 0.0f};
            const size_t first = touches_.size();
            const float gives = under ? sinkOf(body.kind, rules_.sink) * body.shape->inner * 2.0f : 0.0f;
            for (const Spot& s : spots) {
                // The tyre's own skin: still where it stands on the ground, twice as fast as the car at its top.
                const V3 r = s.at - tyre.middle;
                const V3 skin = p.speed + (ahead * r.z - V3{0.0f, 0.0f, dot(r, ahead)}) * (speed / std::max(p.half, 0.05f));
                const float deep = std::max(0.0f, s.deep - gives);
                touch(s.at, out, deep, nullptr, static_cast<int>(i), 1.0f, &skin);
                if (!under) shove(out, deep, 1.0f);
            }
            const float each = 1.0f / static_cast<float>(std::max<size_t>(spots.size(), 1));
            for (size_t k = first; k < touches_.size(); ++k) touches_[k].limit *= each;
            if (under && stuff.squash > 0.0f && lift > 0.0f) {
                // Pressed flat for as long as it has the weight on it.
                body.soft = unturn(body.turned, V3{0.0f, 0.0f, 1.0f});
                body.give = std::min(body.give, -stuff.squash);
                body.giveSpeed = 0.0f;
            }
            if (std::fabs(speed) > 0.3f) {
                body.quiet = 0.0f;
                body.easing = false;
                body.pressed = true;
            } else {
                body.leaning = true;
            }
            continue;
        }
        const float c = std::cos(p.facing), sn = std::sin(p.facing);
        Block b;
        for (const auto& [f, w] : {std::pair{1.0f, 1.0f}, {-1.0f, 1.0f}, {-1.0f, -1.0f}, {1.0f, -1.0f}}) {
            b.outline.push_back({p.at.x + c * p.half * f - sn * p.wide * w, p.at.y + sn * p.half * f + c * p.wide * w});
        }
        b.low = p.at.z;
        b.high = p.at.z + p.high;
        if (!meet(mine, solidOf(b), out, spots)) continue;
        const float hold = stuff.friction * body.kg * kG;
        const bool moves = p.force > hold;
        float under = body.at.z;
        for (const V3& corner : mine.corners) under = std::min(under, corner.z);
        const bool low = p.at.z < body.at.z && body.at.z - under < p.high * kFlat;
        if (out.z < -0.3f) {
            // It lies flat, so the foot or wheel is over it as much as against it (a rifle, an arm, a plate): never pressed down
            // or carried along, but scuffed on a little slower than what goes over it. A foot on top of a crate does nothing.
            if (p.at.z >= body.at.z && body.speed.z > 0.0f) {
                for (const Spot& s : spots) touch(s.at, out, s.deep, nullptr, static_cast<int>(i));  // bounced up under a car
                continue;
            }
            const V3 flat{p.speed.x, p.speed.y, 0.0f};
            if (!moves || spots.empty() || p.at.z >= body.at.z || length(flat) < 0.3f) continue;
            V3 at;
            for (const Spot& s : spots) at += s.at * (1.0f / static_cast<float>(spots.size()));
            at.z = body.at.z;
            touch(at, unit(flat), 0.0f, nullptr, static_cast<int>(i), kScuff);
            body.quiet = 0.0f;
            body.easing = false;
            body.pressed = true;
            continue;
        }
        const int first = static_cast<int>(touches_.size());
        for (const Spot& s : spots) {
            touch(s.at, out, s.deep, nullptr, static_cast<int>(i), low ? kScuff : 1.0f);
            if (moves) shove(out, s.deep, 1.0f);
        }
        const float share = 1.0f / static_cast<float>(std::max<size_t>(spots.size(), 1));
        for (size_t k = static_cast<size_t>(first); k < touches_.size(); ++k) touches_[k].limit *= share;
        body.quiet = 0.0f;
        body.easing = false;
        body.pressed = true;
    }
    if (plain) return;
    // Other loose things.
    for (const uint32_t id : body.near) {
        Body* other = find(id);
        if (other == nullptr || other->how == How::Arc) continue;
        const bool lies = other->how == How::Rest;
        if (!lies && (other->how != How::Full || other->id < body.id)) continue;  // each pair once
        if (!meet(mine, other->placed(), out, spots)) continue;
        if (lies && (length(body.speed) > 0.35f || (out.z < -0.5f && length(body.speed) > 2.0f * kQuietSpeed + kG * h))) {
            wake(*other);  // struck: it joins in from the next step
        }
        body.leaning = true;
        other->leaning = other->leaning || !lies;
        const float all = body.light + (lies ? 0.0f : other->light);
        for (const Spot& s : spots) {
            touch(s.at, out, s.deep, lies ? nullptr : other, kNone);
            shove(out, s.deep, body.light / all, kEases);
        }
        if (!lies) {
            float deep = 0.0f;
            for (const Spot& s : spots) deep = std::max(deep, s.deep);
            other->shift -= out * (std::min(std::max(0.0f, deep - kSlop) * 0.35f, kEases) * other->light / all);
        }
    }
}

void LooseWorld::advance(const std::vector<Body*>& live, const std::vector<Pusher>& pushers, float h, bool plain) {
    touches_.clear();
    for (Body* b : live) {
        b->wasAt = b->at;
        b->wasTurned = b->turned;
        b->shift = {};
        look(*b);
        b->speed.z -= kG * h;
        b->speed = b->speed * (1.0f - 0.06f * h);
        b->spin = b->spin * (1.0f - 0.25f * h);
    }
    for (Body* b : live) gather(*b, pushers, h, plain);
    std::vector<Whole*> jointed;
    for (Body* b : live) {
        if (b->whole && b->part == 0) jointed.push_back(b->whole.get());
    }
    for (Whole* w : jointed) readyJoints(*w, h);
    // The ground has the last word: nothing is pressed into it by what drives over it.
    std::stable_partition(touches_.begin(), touches_.end(), [](const Touch& t) { return t.pusher != kNone; });
    contacts_ += static_cast<int>(touches_.size());
    const int rounds = plain ? 5 : 10;
    for (int round = 0; round < rounds; ++round) {
        for (Whole* w : jointed) solveJoints(*w);
        for (Touch& t : touches_) {
            const auto apart = [&t]() {
                V3 v = t.a->pointSpeed(t.at);
                if (t.b != nullptr) v -= t.b->pointSpeed(t.at);
                if (t.pusher != kNone) v -= t.pushSpeed;
                return v;
            };
            const auto give = [&t](const V3& ns) {
                t.a->push(ns, t.at);
                if (t.b != nullptr) t.b->push(ns * -1.0f, t.at);
                if (t.pusher != kNone) t.pushSpeed -= ns * t.pushLight;
            };
            const float want = std::clamp(t.normal + (t.want - dot(apart(), t.out)) * t.weigh, 0.0f, t.limit);
            give(t.out * (want - t.normal));
            t.normal = want;
            const float hold = t.grip * t.normal;
            const V3 v = apart();
            const float s1 = std::clamp(t.slide1 - dot(v, t.side) * t.weigh1, -hold, hold);
            const float s2 = std::clamp(t.slide2 - dot(v, t.cross2) * t.weigh2, -hold, hold);
            give(t.side * (s1 - t.slide1) + t.cross2 * (s2 - t.slide2));
            t.slide1 = s1;
            t.slide2 = s2;
        }
    }
    for (const Touch& t : touches_) {
        if (t.normal <= 0.0f || t.hit < 0.25f) continue;
        strike(*t.a, std::min(t.hit, t.normal * t.a->light * 2.0f), t.at, t.out);
        if (t.b != nullptr) strike(*t.b, std::min(t.hit, t.normal * t.b->light * 2.0f), t.at, t.out * -1.0f);
        if (t.pusher != kNone && t.normal > 0.5f && t.hit > 0.8f) ++knocks_;
    }
    for (Body* b : live) {
        const Stuff& stuff = rules_.stuff[static_cast<size_t>(b->kind)];
        if (b->easing && !b->leaning && !b->pressed) {
            // Rolling over the last of the way: nothing but its own weight is at work, and that is what the way was found by.
            b->speed = b->spin = {};
            b->flown += h;
            quieten(*b, h);
            continue;
        }
        b->spin = most(b->spin, 40.0f);
        b->speed = most(b->speed, rules_.maxSpeed * 1.5f);
        if (b->grounded || b->leaning) {
            b->spin = b->spin * std::max(0.0f, 1.0f - stuff.rolls * h);
            // The flat it presses into itself holds against rolling, the same however slow it goes.
            const float turning = length(b->spin);
            if (stuff.grips > 0.0f && turning > 1e-5f) {
                const float held = 2.5f * kG * stuff.grips * h / std::max(b->shape->reach, 0.02f);
                b->spin = b->spin * std::max(0.0f, 1.0f - held / turning);
            }
        }
        if (!b->whole) {
            // In a heap each one's push wakes the next one's for ever. Real rubble grinds to a halt: so does this, the sooner the longer it only shuffles.
            const float pace = length(b->speed) + length(b->spin) * b->shape->reach;
            if (b->leaning && !b->pressed && pace < 1.1f) {
                b->shuffled += h;
                const float left = 1.0f / (1.0f + kHeapTires * std::min(b->shuffled, 1.0f) * h);
                b->speed = b->speed * left;
                b->spin = b->spin * left;
            } else if (pace > 1.6f || b->pressed) {
                b->shuffled = 0.0f;
            }
        }
        b->at += b->speed * h + b->shift;
        b->turned = turnedBy(b->turned, b->spin * h);
        b->flown += h;
        if (b->leashed) {
            const float dx = b->at.x - b->homeX, dy = b->at.y - b->homeY;
            const float far = std::hypot(dx, dy);
            if (far > b->leash) {
                const float ox = dx / far, oy = dy / far;
                b->at.x = b->homeX + ox * b->leash;
                b->at.y = b->homeY + oy * b->leash;
                const float leaving = b->speed.x * ox + b->speed.y * oy;
                if (leaving > 0.0f) {
                    b->speed.x -= ox * leaving;
                    b->speed.y -= oy * leaving;
                }
            }
        }
        // Whatever went wrong, never under the ground.
        const float ground = place_.ground(b->at.x, b->at.y, b->at.z);
        if (b->at.z < ground + b->shape->inner * 0.3f) {
            b->at.z = ground + b->shape->inner;
            b->speed.z = std::max(b->speed.z, 0.0f);
            b->looked = false;
        }
        b->solidNow = false;
        quieten(*b, h);
    }
    for (Whole* w : jointed) {
        // It rests when every part of it does, in the pose it has: nothing is laid out straight.
        bool quiet = true, held = false, pressed = false;
        float fastest = 0.0f;
        for (const Body* part : w->parts) {
            quiet = quiet && part->quiet > kQuietFor;
            held = held || part->grounded || part->leaning;
            pressed = pressed || part->pressed;
            fastest = std::max(fastest, length(part->speed));
        }
        // Limbs caught under a heavy trunk tremble on: flesh gives that up, more the longer it has lain.
        const float tired = w->parts[0]->flown - kTiresAfter;
        if (tired > 0.0f && held && !pressed && fastest < 1.0f) {
            const float left = 1.0f / (1.0f + 25.0f * tired * h);
            for (Body* part : w->parts) {
                part->speed = part->speed * left;
                part->spin = part->spin * left;
            }
            quiet = quiet || tired > 1.5f;
        }
        if ((quiet && held) || w->parts[0]->flown > kLongest) settleWhole(*w);
    }
}

void LooseWorld::quieten(Body& body, float h) {
    if (body.whole) {
        if (length(body.speed) > 1.5f * (kQuietSpeed + kG * h) || length(body.spin) > 1.5f * kQuietSpin || body.pressed) {
            body.quiet = 0.0f;
            return;
        }
        body.quiet += h;
        body.speed = body.speed * std::max(0.0f, 1.0f - 5.0f * h);
        body.spin = body.spin * std::max(0.0f, 1.0f - 5.0f * h);
        return;
    }
    const float patient = body.shuffled > 0.5f ? 2.0f : 1.0f;
    const bool slow = length(body.speed) < patient * (kQuietSpeed + kG * h) && length(body.spin) < patient * kQuietSpin;
    if (!slow || (!body.grounded && !body.leaning)) {
        body.quiet = 0.0f;
        body.easing = false;
        if (body.flown < kLongest) return;
        // Something keeps it going (a pocket between two blocks): it has had its time.
    }
    if (!body.leaning) {
        // On the ground alone it may not stay up on an edge or on one of the flats that stand for its round side: it rolls over
        // the last of the way as its weight has it, slower the nearer it is.
        if (!body.easing) {
            body.easing = true;
            body.lies = restTurn(*body.shape, body.turned, body.groundUp);
        }
        Quat off = times(body.lies, Quat{-body.turned.x, -body.turned.y, -body.turned.z, body.turned.w});
        if (off.w < 0.0f) off = {-off.x, -off.y, -off.z, -off.w};
        const float half = std::sqrt(off.x * off.x + off.y * off.y + off.z * off.z);
        const float angle = 2.0f * std::atan2(half, off.w);
        const V3 about = half > 1e-6f ? V3{off.x, off.y, off.z} * (1.0f / half) : V3{0.0f, 0.0f, 1.0f};
        const float by = std::min(angle, std::clamp(angle * 7.0f, 0.25f, 3.0f) * h);
        body.turned = turnedBy(body.turned, about * by);
        const float high = restHeight(*body.shape, body.turned, body.groundUp);
        const V3 along = cross(about * by, body.groundUp * high);
        body.at.x += along.x;
        body.at.y += along.y;
        const float z = body.groundAt(body.at) + high / std::max(body.groundUp.z, 0.2f);
        body.at.z += (z - body.at.z) * std::min(1.0f, 14.0f * h);
        body.solidNow = false;
        if (angle > 0.01f && body.flown < kLongest) {
            body.quiet = 0.0f;
            return;
        }
    }
    body.speed = body.speed * std::max(0.0f, 1.0f - 10.0f * h);
    body.spin = body.spin * std::max(0.0f, 1.0f - 10.0f * h);
    body.quiet += h;
    if (body.quiet > kQuietFor || body.flown > kLongest) settle(body);
}

void LooseWorld::settle(Body& body) {
    if (!body.leaning) {
        body.turned = body.easing ? body.lies : restTurn(*body.shape, body.turned, body.groundUp);
        body.at.z = body.groundAt(body.at) + restHeight(*body.shape, body.turned, body.groundUp) / std::max(body.groundUp.z, 0.2f);
    }
    body.how = How::Rest;
    body.easing = false;
    body.speed = body.spin = {};
    body.give = body.giveSpeed = 0.0f;
    body.flop = body.flopSpeed = {};
    body.wasAt = body.at;
    body.wasTurned = body.turned;
    body.solidNow = false;
    body.blocks.clear();
    body.blocks.shrink_to_fit();
    body.near.clear();
    body.looked = false;
    body.since = ++clock_;
    ++settled_;
}

void LooseWorld::settleWhole(Whole& whole) {
    for (Body* part : whole.parts) {
        const bool was = part->leaning;
        part->leaning = true;  // (it lies as it is)
        settle(*part);
        part->leaning = was;
    }
    settled_ -= whole.parts.size() - 1;
    for (Whole::Link& link : whole.links) link.held = {};
}

// What the joints work with this step: how far each is out of place, and how near its limits.
void LooseWorld::readyJoints(Whole& whole, float h) {
    for (Whole::Link& l : whole.links) {
        Body& a = *l.a;
        Body& b = *l.b;
        l.ra = turn(a.turned, l.onA);
        l.rb = turn(b.turned, l.onB);
        l.drift = most((a.at + l.ra - b.at - l.rb) * (0.2f / h), 3.0f);
        Sym k{};
        const std::array<V3, 3> ways{V3{1.0f, 0.0f, 0.0f}, V3{0.0f, 1.0f, 0.0f}, V3{0.0f, 0.0f, 1.0f}};
        std::array<V3, 3> moves{};
        for (size_t i = 0; i < 3; ++i) {
            moves[i] = ways[i] * (a.light + b.light) + cross(a.ease(cross(l.ra, ways[i])), l.ra) + cross(b.ease(cross(l.rb, ways[i])), l.rb);
        }
        k = {moves[0].x, moves[1].y, moves[2].z, moves[0].y, moves[0].z, moves[1].z};
        l.hold = inverse(k);
        // How the one is turned against the other: a lean of the axis, after a turn about it.
        Quat rel = times(Quat{-a.turned.x, -a.turned.y, -a.turned.z, a.turned.w}, b.turned);
        if (rel.w < 0.0f) rel = {-rel.x, -rel.y, -rel.z, -rel.w};
        const float about = rel.x * l.axis.x + rel.y * l.axis.y + rel.z * l.axis.z;
        const float turned = 2.0f * std::atan2(about, rel.w);
        const V3 there = turn(rel, l.axis);
        const V3 lean = between(l.axis, there);
        const float leans = length(lean);
        l.pin = unit(turn(a.turned, l.axis) + turn(b.turned, l.axis), turn(b.turned, l.axis));
        l.lean = turn(a.turned, unit(lean));
        const auto weigh = [&a, &b](const V3& w) { return 1.0f / std::max(dot(a.ease(w) + b.ease(w), w), 1e-6f); };
        l.pinWeigh = weigh(l.pin);
        l.leanWeigh = weigh(l.lean);
        // Room left: it may close that and no more. Past it: back, gently.
        const auto want = [h](float room) { return room > 0.0f ? room / h : std::max(room * 0.2f / h, -6.0f); };
        l.highWant = want(l.high - turned);
        l.lowWant = want(turned - l.low);
        l.leanWant = want(l.swing - leans);
        l.lowPush = l.highPush = l.leanPush = 0.0f;
        // Limp, not oiled: the flesh round a joint takes the swing out of it.
        l.dragWeigh = 1.0f / std::max((a.easy[0] + a.easy[1] + a.easy[2] + b.easy[0] + b.easy[1] + b.easy[2]) / 3.0f, 1e-6f);
        l.drag = (0.05f * kG * b.kg * length(l.onB)) * h;
        l.dragged = {};
        const V3 kept = l.held * 0.9f;
        l.held = kept;
        a.push(kept * -1.0f, a.at + l.ra);
        b.push(kept, b.at + l.rb);
    }
}

void LooseWorld::solveJoints(Whole& whole) {
    for (Whole::Link& l : whole.links) {
        Body& a = *l.a;
        Body& b = *l.b;
        const auto twist = [&a, &b](const V3& ns) {
            a.spin -= a.ease(ns);
            b.spin += b.ease(ns);
        };
        const V3 slow = most(l.dragged - (b.spin - a.spin) * l.dragWeigh, l.drag);
        twist(slow - l.dragged);
        l.dragged = slow;
        const float high = std::min(0.0f, l.highPush + (l.highWant - dot(b.spin - a.spin, l.pin)) * l.pinWeigh);
        twist(l.pin * (high - l.highPush));
        l.highPush = high;
        const float low = std::max(0.0f, l.lowPush + (-l.lowWant - dot(b.spin - a.spin, l.pin)) * l.pinWeigh);
        twist(l.pin * (low - l.lowPush));
        l.lowPush = low;
        const float lean = std::min(0.0f, l.leanPush + (l.leanWant - dot(b.spin - a.spin, l.lean)) * l.leanWeigh);
        twist(l.lean * (lean - l.leanPush));
        l.leanPush = lean;
        const V3 apart = b.speed + cross(b.spin, l.rb) - a.speed - cross(a.spin, l.ra);
        const V3 ns = mul(l.hold, l.drift - apart);
        l.held += ns;
        a.push(ns * -1.0f, a.at + l.ra);
        b.push(ns, b.at + l.rb);
    }
}

// Far off: one piece in the pose it has.
void LooseWorld::wholeArc(Whole& whole) {
    std::vector<V3> corners;
    const V3 middle = whole.middle();
    auto stiff = std::make_unique<Body>();
    V3 turning;
    for (const Body* part : whole.parts) {
        for (const V3& c : part->shape->corners) corners.push_back(part->at + turn(part->turned, c) - middle);
        stiff->speed += part->speed * (part->kg / whole.kg);
        turning += part->spin * (part->kg / whole.kg);
    }
    const Body& lead = *whole.parts[0];
    auto shape = std::make_shared<Shape>(makeShape(corners.data(), corners.size()));
    stiff->shape = shape;
    stiff->kind = lead.kind;
    stiff->kg = whole.kg;
    stiff->light = 1.0f / whole.kg;
    stiff->at = middle + shape->centre;
    stiff->spin = most(turning, 8.0f);
    stiff->leashed = lead.leashed;
    stiff->homeX = lead.homeX;
    stiff->homeY = lead.homeY;
    stiff->leash = lead.leash;
    startArc(*stiff);
    whole.places.clear();
    for (Body* part : whole.parts) {
        whole.places.push_back({part->at - stiff->from, part->turned});
        part->how = How::Arc;
    }
    whole.stiff = std::move(stiff);
}

void LooseWorld::spreadArc(Whole& whole) {
    Body& stiff = *whole.stiff;
    for (size_t i = 0; i < whole.parts.size(); ++i) {
        Body& part = *whole.parts[i];
        part.at = stiff.at + turn(stiff.turned, whole.places[i].first);
        part.turned = unit(times(stiff.turned, whole.places[i].second));
        part.wasAt = part.at;
        part.wasTurned = part.turned;
        part.speed = stiff.speed;
        part.solidNow = false;
        part.looked = false;
    }
    if (stiff.how != How::Rest) return;
    --settled_;  // (the stiff piece has been counted)
    settleWhole(whole);
    whole.stiff.reset();
}

// Knocked in the middle of an arc it is worked out again from where it is.
void LooseWorld::leaveArc(Body& body) {
    if (body.how != How::Arc) return;
    if (!body.whole) {
        body.how = How::Plain;
        return;
    }
    Whole& whole = *body.whole;
    V3 speed;
    if (whole.stiff) {
        const Body& stiff = *whole.stiff;
        speed = stiff.arcNow < stiff.arcLand ? V3{stiff.sent.x, stiff.sent.y, stiff.sent.z - kG * stiff.arcNow} : V3{};
        whole.stiff.reset();
    }
    for (Body* part : whole.parts) {
        part->how = How::Plain;
        part->speed = speed;
        part->spin = {};
        part->looked = false;
    }
}

float LooseWorld::wheelLift(uint64_t key) const {
    for (const Wheel& w : wheels_) {
        if (w.key == key) return w.lift;
    }
    return 0.0f;
}

// How high a wheel has to stand to be on top of a thing instead of in it. False: too tall to be drawn under, it is shoved.
bool LooseWorld::climbs(const Pusher& wheel, float lift, Body& body, float& needs) const {
    needs = 0.0f;
    const Solid& solid = body.placed();
    const float r = wheel.half;
    const V3 ahead{std::cos(wheel.facing), std::sin(wheel.facing), 0.0f}, side{-ahead.y, ahead.x, 0.0f};
    const float rolls = dot(wheel.speed, ahead) < 0.0f ? -1.0f : 1.0f;
    float tall = 0.0f;
    const float sinks = sinkOf(body.kind, rules_.sink);
    for (int i = -5; i <= 5; ++i) {
        const float x = static_cast<float>(i) * 0.19f * r;
        const float rim = r - std::sqrt(std::max(0.0f, r * r - x * x));
        for (int j = -1; j <= 1; ++j) {
            const V3 p = wheel.at + ahead * x + side * (static_cast<float>(j) * 0.8f * wheel.wide);
            // The thing's top and underside on this upright line.
            float low = -1e9f, high = 1e9f;
            for (const auto& [n, at] : solid.faces) {
                const float gap = at - n.x * p.x - n.y * p.y;
                if (n.z > 1e-4f) {
                    high = std::min(high, gap / n.z);
                } else if (n.z < -1e-4f) {
                    low = std::max(low, gap / n.z);
                } else if (gap < 0.0f) {
                    high = -1e9f;
                }
            }
            if (high <= low) continue;
            const float top = high - wheel.at.z;
            if (static_cast<float>(i) * rolls >= 0.0f) tall = std::max(tall, top);
            needs = std::max(needs, top - (high - low) * sinks - rim);
        }
    }
    if (needs <= 0.0f && tall <= 0.0f) return true;
    if (lift > 0.35f * tall && lift > 0.02f) return true;  // it is on it already
    if (tall >= r * 1.3f) return false;
    // Drawn under while the tyre's grip on it is more than the slope of the tyre where they meet.
    const float grips = wheelGrip(rules_.stuff[static_cast<size_t>(body.kind)]);
    return tall < grips * grips * (2.0f * r - tall);
}

void LooseWorld::liftWheels(const std::vector<Pusher>& pushers, float h) {
    for (const Pusher& p : pushers) {
        if (!p.wheel) continue;
        Wheel* wheel = nullptr;
        for (Wheel& w : wheels_) wheel = w.key == p.key ? &w : wheel;
        if (wheel == nullptr) {
            wheels_.push_back({p.key, 0.0f, 0.0f, true});
            wheel = &wheels_.back();
        }
        wheel->seen = true;
        float needs = 0.0f;
        for (const auto& b : bodies_) {
            if (b->how == How::Arc) continue;
            const float room = p.half * 1.2f + p.wide + b->shape->reach;
            const V3 off = b->at - p.at;
            if (off.x * off.x + off.y * off.y > room * room || off.z - b->shape->reach > p.half || off.z + b->shape->reach < 0.0f) continue;
            float asks = 0.0f;
            if (climbs(p, wheel->lift, *b, asks)) needs = std::max(needs, asks);
        }
        // Up as fast as what it rolls onto lifts it; down with the spring behind it.
        wheel->falls += 32.0f * h;
        const float down = wheel->lift - wheel->falls * h;
        if (needs >= down) {
            const float up = std::min(needs, wheel->lift + (4.0f + 2.0f * std::hypot(p.speed.x, p.speed.y)) * h);
            wheel->falls = std::clamp((wheel->lift - up) / h, 0.0f, 2.0f);
            wheel->lift = up;
        } else {
            wheel->lift = std::max(down, 0.0f);
        }
    }
}

// Too many at once, or too far to tell: where it will come to rest is worked out now, and it only flies there.
void LooseWorld::startArc(Body& body) {
    const Stuff& stuff = rules_.stuff[static_cast<size_t>(body.kind)];
    body.how = How::Arc;
    body.from = body.at;
    body.sent = body.speed;
    V3 p = body.at, v = body.speed;
    constexpr float kTick = 0.04f;
    float t = 0.0f;
    std::vector<Block> found;
    const auto blocked = [&](const V3& q) {
        found.clear();
        const float r = body.shape->inner + 0.05f;
        place_.blocks(q.x - r, q.y - r, q.x + r, q.y + r, q.z, found);
        for (const Block& b : found) {
            if (b.outline.size() < 3 || q.z > b.high || q.z < b.low) continue;
            bool in = true;
            const Solid s = solidOf(b);
            for (const auto& [n, at] : s.faces) in = in && dot(n, q) < at + (std::fabs(n.z) < 0.5f ? r : 0.0f);
            if (in) return true;
        }
        return false;
    };
    for (; t < 4.0f; t += kTick) {
        v.z -= kG * kTick;
        V3 next = p + v * kTick;
        if (blocked(next) && !blocked(p)) {
            next.x = p.x;
            next.y = p.y;
            v.x = v.y = 0.0f;
            body.sent.x = t > 0.0f ? (p.x - body.from.x) / t : 0.0f;
            body.sent.y = t > 0.0f ? (p.y - body.from.y) / t : 0.0f;
        }
        p = next;
        if (p.z <= place_.ground(p.x, p.y, p.z) + body.shape->inner) {
            t += kTick;
            break;
        }
    }
    body.arcLand = std::max(t, 0.01f);
    // It slides and rolls on until the ground has its speed.
    const float flat = std::hypot(v.x, v.y);
    float slides = flat * flat / (2.0f * std::max(stuff.friction, 0.2f) * kG) * 0.8f;
    const float seconds = std::max(0.12f, flat > 0.05f ? 2.0f * slides / flat : 0.12f);
    V3 end = p;
    if (flat > 0.05f) {
        const V3 dir{v.x / flat, v.y / flat, 0.0f};
        for (float gone = 0.0f; gone < slides; gone += 0.15f) {
            const V3 next = end + dir * std::min(0.15f, slides - gone);
            if (blocked(next)) break;
            end = next;
        }
    }
    if (body.leashed) {
        const float dx = end.x - body.homeX, dy = end.y - body.homeY, far = std::hypot(dx, dy);
        if (far > body.leash) {
            end.x = body.homeX + dx * body.leash / far;
            end.y = body.homeY + dy * body.leash / far;
        }
    }
    body.at = end;
    body.looked = false;
    look(body);
    body.arcTurn = restTurn(*body.shape, turnedBy(body.turned, most(body.spin * (body.arcLand * 0.8f), 9.0f)), body.groundUp);
    end.z = body.groundAt(end) + restHeight(*body.shape, body.arcTurn, body.groundUp) / std::max(body.groundUp.z, 0.2f);
    body.blocks.clear();
    body.near.clear();
    body.at = body.from;
    body.stop = end;
    body.arcEnd = body.arcLand + seconds;
    body.arcNow = 0.0f;
}

void LooseWorld::stepArc(Body& body, float seconds) {
    body.arcNow += seconds;
    body.wasAt = body.at;
    body.wasTurned = body.turned;
    const float t = body.arcNow;
    if (t >= body.arcEnd) {
        body.at = body.stop;
        body.turned = body.arcTurn;
        body.leaning = true;  // (it lies as worked out)
        settle(body);
        body.leaning = false;
        return;
    }
    const V3 land = body.from + V3{body.sent.x * body.arcLand, body.sent.y * body.arcLand, 0.0f};
    if (t < body.arcLand) {
        const float k = t / body.arcLand;
        // The true fall, bent to end at its resting height.
        const float fallen = body.from.z + body.sent.z * t - 0.5f * kG * t * t;
        const float last = body.from.z + body.sent.z * body.arcLand - 0.5f * kG * body.arcLand * body.arcLand;
        body.at = {body.from.x + (land.x - body.from.x) * k, body.from.y + (land.y - body.from.y) * k, fallen + (body.stop.z - last) * k * k};
        body.turned = turnedBy(body.turned, body.spin * seconds);
    } else {
        const float k = (t - body.arcLand) / std::max(body.arcEnd - body.arcLand, 0.01f);
        const float e = 1.0f - (1.0f - k) * (1.0f - k);
        body.at = land + (body.stop - land) * e;
        body.at.z = body.stop.z;
        body.turned = blend(body.turned, body.arcTurn, std::min(1.0f, seconds * 6.0f / std::max(1.0f - k, 0.1f)));
        body.spin = {};
    }
    body.solidNow = false;
}

void LooseWorld::rank() {
    std::vector<Body*> awake;
    for (const auto& b : bodies_) {
        if ((b->how == How::Full || b->how == How::Plain) && (!b->whole || b->part == 0)) {
            // What is worked out in full stays so unless something is a good deal nearer. Two lumps of one heap that swapped places in the
            // order from frame to frame sank into each other and were thrown apart again, for ever.
            b->away = length(b->at - eye_);
            awake.push_back(b.get());
        }
    }
    std::sort(awake.begin(), awake.end(), [](const Body* a, const Body* b) {
        const float da = a->away * (a->how == How::Full ? 0.7f : 1.0f), db = b->away * (b->how == How::Full ? 0.7f : 1.0f);
        return da != db ? da < db : a->id < b->id;
    });
    // Things with joints have a purse of their own, by their parts: a heap of bodies must not take the rubble's.
    int full = 0, all = 0, limbsFull = 0, limbs = 0;
    for (Body* b : awake) {
        if (b->whole) {
            const int parts = static_cast<int>(b->whole->parts.size());
            if (limbs + parts > rules_.jointedAwake || b->away > rules_.nearMetres) {
                wholeArc(*b->whole);
                continue;
            }
            limbs += parts;
            const bool close = limbsFull + parts <= rules_.jointedFull && b->away <= rules_.fullMetres;
            limbsFull += close ? parts : 0;
            for (Body* part : b->whole->parts) part->how = close ? How::Full : How::Plain;
            continue;
        }
        if (all >= rules_.maxAwake || b->away > rules_.nearMetres) {
            startArc(*b);
            continue;
        }
        ++all;
        const bool isFull = full < rules_.fullAwake && b->away <= rules_.fullMetres;
        b->how = isFull ? How::Full : How::Plain;
        full += isFull ? 1 : 0;
    }
}

void LooseWorld::step(float seconds, const std::vector<Pusher>& pushers) {
    moved_.clear();
    contacts_ = 0;
    if (seconds <= 0.0f) return;
    // Walked or driven into: whatever a pusher that moves reaches, wakes.
    std::vector<Pusher> moving;
    for (const Pusher& p : pushers) {
        if (p.wheel || std::hypot(p.speed.x, p.speed.y) > 0.3f) moving.push_back(p);
    }
    for (Wheel& w : wheels_) w.seen = false;
    for (const Pusher& p : moving) {
        if (std::hypot(p.speed.x, p.speed.y) <= 0.3f) continue;
        const float ahead = std::hypot(p.speed.x, p.speed.y) * seconds;
        const float size = std::max(p.half, p.wide) * 1.42f + ahead;
        const V3 way = unit(p.speed);
        for (size_t i = 0; i < bodies_.size(); ++i) {
            Body& b = *bodies_[i];
            if (b.how != How::Rest || p.force <= rules_.stuff[static_cast<size_t>(b.kind)].friction * b.kg * kG) continue;
            const float room = size + b.shape->reach;
            const V3 off = b.at - p.at;
            if (off.x * off.x + off.y * off.y > room * room || off.z - b.shape->reach > p.high || off.z + b.shape->reach < 0.0f) continue;
            // In its way, not only beside it.
            const float along = off.x * way.x + off.y * way.y;
            const float beside = std::fabs(off.x * way.y - off.y * way.x);
            if (along < -b.shape->reach - p.half || beside > std::max(p.half, p.wide) + b.shape->reach) continue;
            wake(b);
        }
    }
    rank();
    owed_ += seconds;
    int steps = static_cast<int>(owed_ / kFullStep);
    if (steps > kMostSteps) {
        steps = kMostSteps;
        owed_ = static_cast<float>(steps) * kFullStep;
    }
    owed_ -= static_cast<float>(steps) * kFullStep;
    std::vector<Body*> live;
    std::vector<Id> awake;
    for (const auto& b : bodies_) {
        if (b->how != How::Rest) awake.push_back(b->id);
    }
    std::vector<Pusher> now = moving;
    // Pushers are where they end this frame; they swept there.
    for (Pusher& p : now) p.at -= p.speed * (static_cast<float>(steps) * kFullStep);
    for (int s = 0; s < steps; ++s) {
        for (Pusher& p : now) p.at += p.speed * kFullStep;
        liftWheels(now, kFullStep);
        live.clear();
        for (const auto& b : bodies_) {
            if (b->how == How::Full) live.push_back(b.get());
        }
        if (!live.empty()) advance(live, now, kFullStep, false);
        if (s % 2 == 1 || steps == 1) {
            live.clear();
            for (const auto& b : bodies_) {
                if (b->how == How::Plain) live.push_back(b.get());
            }
            if (!live.empty()) advance(live, now, steps == 1 ? kFullStep : kFullStep * 2.0f, true);
        }
    }
    for (const auto& b : bodies_) {
        if (b->how == How::Arc && !b->whole) stepArc(*b, seconds);
        if (b->how == How::Arc && b->whole && b->part == 0) {
            stepArc(*b->whole->stiff, seconds);
            spreadArc(*b->whole);
        }
        if (b->how != How::Rest) {
            soften(*b, seconds);
            b->swinging = !b->hung.empty();
            b->hungStill = 0.0f;
            awake.push_back(b->id);
        }
        if (b->swinging) {
            swing(*b, seconds);
            awake.push_back(b->id);
        }
    }
    if (steps > 0) wheels_.erase(std::remove_if(wheels_.begin(), wheels_.end(), [](const Wheel& w) { return !w.seen; }), wheels_.end());
    for (Id& id : awake) {
        const Body* b = find(id);
        if (b != nullptr && b->whole) id = b->whole->parts[0]->id;
    }
    std::sort(awake.begin(), awake.end());
    awake.erase(std::unique(awake.begin(), awake.end()), awake.end());
    moved_ = std::move(awake);
}

How LooseWorld::how(Id id) const {
    const Body* b = find(id);
    return b != nullptr ? b->how : How::Rest;
}

bool LooseWorld::pose(Id id, Pose& out) const {
    const Body* b = find(id);
    if (b == nullptr) return false;
    posed(*b, out);
    return true;
}

int LooseWorld::parts(Id id) const {
    const Body* b = find(id);
    return b == nullptr ? 0 : b->whole ? static_cast<int>(b->whole->parts.size()) : 1;
}

bool LooseWorld::partPose(Id id, int part, Pose& out) const {
    const Body* b = find(id);
    if (b == nullptr || part < 0 || part >= parts(id)) return false;
    posed(b->whole ? *b->whole->parts[static_cast<size_t>(part)] : *b, out);
    return true;
}

void LooseWorld::posed(const Body& body, Pose& out) const {
    const Body* b = &body;
    // Between the last two steps, by the time still owed.
    const float k = b->how == How::Full || b->how == How::Plain ? std::clamp(owed_ / kFullStep, 0.0f, 1.0f) : 1.0f;
    V3 at = b->wasAt + (b->at - b->wasAt) * k;
    out.turned = k < 1.0f ? blend(b->wasTurned, b->turned, k) : b->turned;
    const V3 n{b->soft.x * b->soft.x, b->soft.y * b->soft.y, b->soft.z * b->soft.z};
    const float g = b->give;
    out.swell = {g * (1.5f * n.x - 0.5f), g * (1.5f * n.y - 0.5f), g * (1.5f * n.z - 0.5f)};
    out.flop = b->flop;
    if (g != 0.0f) {
        // Pressed flat it stays on what it lies on.
        float down = 0.0f;
        for (const V3& c : b->shape->corners) down = std::min(down, dot(c, b->soft));
        at += turn(b->turned, b->soft) * (g * -down);
    }
    const V3& c = b->shape->centre;
    out.at = at - turn(out.turned, V3{c.x * (1.0f + out.swell.x), c.y * (1.0f + out.swell.y), c.z * (1.0f + out.swell.z)});
}

V3 LooseWorld::middle(Id id) const {
    const Body* b = find(id);
    return b == nullptr ? V3{} : b->whole ? b->whole->middle() : b->at;
}
V3 LooseWorld::speed(Id id) const {
    const Body* b = find(id);
    if (b == nullptr || !b->whole) return b != nullptr ? b->speed : V3{};
    V3 all;
    for (const Body* part : b->whole->parts) all += part->speed * (part->kg / b->whole->kg);
    return all;
}
float LooseWorld::kg(Id id) const {
    const Body* b = find(id);
    return b == nullptr ? 0.0f : b->whole ? b->whole->kg : b->kg;
}

float LooseWorld::takeStrike(Id id, V3* where) {
    Body* b = find(id);
    if (b == nullptr) return 0.0f;
    if (b->whole) {
        for (Body* part : b->whole->parts) b = part->struck > b->struck ? part : b;
    }
    const float was = b->struck;
    if (where != nullptr) *where = b->struckAt;
    b->struck = 0.0f;
    if (b->whole) {
        for (Body* part : b->whole->parts) part->struck = 0.0f;
    }
    return was;
}

Counts LooseWorld::counts() const {
    Counts c;
    c.things = static_cast<int>(bodies_.size()) - wholeParts_ + wholes_;
    for (const auto& b : bodies_) {
        if (b->whole && b->part != 0) continue;
        c.full += b->how == How::Full ? 1 : 0;
        c.plain += b->how == How::Plain ? 1 : 0;
        c.arcs += b->how == How::Arc ? 1 : 0;
    }
    c.contacts = contacts_;
    c.knocks = knocks_;
    c.settled = settled_;
    return c;
}

bool Ride::still() const {
    return std::fabs(rise) + std::fabs(pitch) + std::fabs(roll) < 0.002f && std::fabs(riseSpeed) + std::fabs(pitchSpeed) + std::fabs(rollSpeed) < 0.01f;
}

void stepRide(Ride& ride, const std::vector<float>& lifts, float seconds) {
    const size_t n = std::min(ride.legs.size(), lifts.size());
    if (n == 0 || seconds <= 0.0f) return;
    V3 middle;
    for (size_t i = 0; i < n; ++i) middle += V3{ride.legs[i].x, ride.legs[i].y, 0.0f} * (1.0f / static_cast<float>(n));
    float xx = 0.0f, yy = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        xx += (ride.legs[i].x - middle.x) * (ride.legs[i].x - middle.x) / static_cast<float>(n);
        yy += (ride.legs[i].y - middle.y) * (ride.legs[i].y - middle.y) / static_cast<float>(n);
    }
    // A heavy one is sprung slower: it rolls over what makes a light one hop. Per kilogram, so the weight is in the pace.
    const float omega = 6.2831853f * std::clamp(1.9f * std::pow(900.0f / std::max(ride.kg, 50.0f), 0.2f), 1.1f, 3.0f);
    const float fade = 2.0f * 0.32f * omega;
    constexpr float kTravel = 0.16f;  // the spring's way; then the stop lifts the body itself
    const int steps = std::clamp(static_cast<int>(std::ceil(seconds / 0.004f)), 1, 50);
    const float h = std::min(seconds, 0.2f) / static_cast<float>(steps);
    for (int s = 0; s < steps; ++s) {
        float up = 0.0f, nose = 0.0f, side = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            const Ride::Leg& leg = ride.legs[i];
            const float x = leg.x - middle.x, y = leg.y - middle.y;
            const float gap = lifts[i] - ride.over(leg);
            const float speed = ride.riseSpeed + ride.pitchSpeed * leg.x + ride.rollSpeed * leg.y;
            const float stop = std::fabs(gap) > kTravel ? (gap - std::copysign(kTravel, gap)) * omega * omega * 6.0f : 0.0f;
            const float push = (gap * omega * omega + stop - speed * fade) / static_cast<float>(n);
            up += push;
            nose += push * x;
            side += push * y;
        }
        // (its weight lies out about as far as its wheels stand)
        ride.pitchSpeed += xx > 1e-3f ? nose / (xx * 1.1f) * h : 0.0f;
        ride.rollSpeed += yy > 1e-3f ? side / (yy * 1.3f) * h : 0.0f;
        ride.riseSpeed += (up - (xx > 1e-3f ? nose / (xx * 1.1f) * middle.x : 0.0f) - (yy > 1e-3f ? side / (yy * 1.3f) * middle.y : 0.0f)) * h;
        ride.rise += ride.riseSpeed * h;
        ride.pitch += ride.pitchSpeed * h;
        ride.roll += ride.rollSpeed * h;
    }
}

void LooseWorld::moved(const std::function<void(Id)>& each) const {
    for (const Id id : moved_) each(id);
}

}  // namespace colony::loose
