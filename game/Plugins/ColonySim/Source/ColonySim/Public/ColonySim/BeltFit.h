#pragma once

// How a belt lies round whoever wears it (docs/design/shield-belts.md "On the body"). One rule for every body, build, race
// and outfit, nothing set by hand: a tight strap spans the hollows and touches what sticks out, which is the outline's convex
// hull; and a flat box on it rests against the hull's straight edge, so neither can go into the body. Pure looks: the sim
// never calls this. The game measures the points from what is drawn (WornBelt.cpp), tools/shieldbelt from test bodies.
// Header only, any length unit, the wearer's own frame: x forward, y left, z up from the belt's middle.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace colony::beltfit {

struct P3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

// One place along the strap: its middle line, and which way is away from the body there (level).
struct Spot {
    double x = 0.0;
    double y = 0.0;
    double ox = 1.0;
    double oy = 0.0;
};

// The strap's middle line as a closed loop of evenly spaced spots, the first at the front's middle, going to the wearer's left.
struct Loop {
    std::vector<Spot> spots;
    double length = 0.0;
    bool valid() const { return spots.size() >= 8; }
};

// A box on the strap: the middle of its back, away from the body, and how it leans (up along the body).
struct Seat {
    P3 at;
    P3 out{1.0, 0.0, 0.0};
    P3 left{0.0, 1.0, 0.0};
    P3 up{0.0, 0.0, 1.0};
};

inline double cross(const P3& o, const P3& a, const P3& b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }

// The convex outline of the points, seen from above, going round to the left (counter-clockwise).
inline std::vector<P3> outline(std::vector<P3> p) {
    std::sort(p.begin(), p.end(), [](const P3& a, const P3& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    if (p.size() < 3) {
        return p;
    }
    std::vector<P3> h(2 * p.size());
    size_t k = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], p[i]) <= 0.0) {
            --k;
        }
        h[k++] = p[i];
    }
    const size_t lower = k + 1;
    for (size_t i = p.size() - 1; i-- > 0;) {
        while (k >= lower && cross(h[k - 2], h[k - 1], p[i]) <= 0.0) {
            --k;
        }
        h[k++] = p[i];
    }
    h.resize(k > 1 ? k - 1 : k);
    return h;
}

// The spot at a length along the loop from the front (negative: to the wearer's right), its facing averaged over `width`.
inline Spot along(const Loop& loop, double s, double width = 0.0) {
    const int n = static_cast<int>(loop.spots.size());
    const auto one = [&loop, n](double at) {
        double t = at / loop.length * n;
        t -= std::floor(t / n) * n;
        const int i = static_cast<int>(t) % n;
        const double f = t - std::floor(t);
        const Spot& a = loop.spots[static_cast<size_t>(i)];
        const Spot& b = loop.spots[static_cast<size_t>((i + 1) % n)];
        return Spot{a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f, a.ox + (b.ox - a.ox) * f, a.oy + (b.oy - a.oy) * f};
    };
    Spot out = one(s);
    if (width > 0.0) {
        const Spot a = one(s - width * 0.5);
        const Spot b = one(s + width * 0.5);
        out.ox = b.y - a.y;  // square to the chord under the box
        out.oy = a.x - b.x;
    }
    const double l = std::max(1e-9, std::hypot(out.ox, out.oy));
    out.ox /= l;
    out.oy /= l;
    return out;
}

// The strap round these points (those within halfHeight of its middle), `gap` clear of them, in `n` even steps.
inline Loop fitStrap(const std::vector<P3>& points, double halfHeight, double gap, int n) {
    std::vector<P3> band;
    for (const P3& p : points) {
        if (std::abs(p.z) <= halfHeight) {
            band.push_back(P3{p.x, p.y, 0.0});
        }
    }
    const std::vector<P3> hull = outline(std::move(band));
    Loop loop;
    if (hull.size() < 3 || n < 8) {
        return loop;
    }
    // The hull with rounded corners: every direction's furthest point, moved out by the gap.
    constexpr int kTurns = 360;
    std::vector<P3> round;
    for (int i = 0; i < kTurns; ++i) {
        const double a = 2.0 * 3.14159265358979 * i / kTurns;
        const double c = std::cos(a);
        const double s = std::sin(a);
        const P3* best = &hull[0];
        for (const P3& p : hull) {
            if (p.x * c + p.y * s > best->x * c + best->y * s) {
                best = &p;
            }
        }
        round.push_back(P3{best->x + gap * c, best->y + gap * s, 0.0});
    }
    // From the front's middle (where it crosses straight ahead of the outline's own middle).
    double lo = round[0].y;
    double hi = round[0].y;
    for (const P3& p : round) {
        lo = std::min(lo, p.y);
        hi = std::max(hi, p.y);
    }
    const double mid = 0.5 * (lo + hi);
    size_t first = 0;
    double most = -1e30;
    P3 start = round[0];
    for (size_t i = 0; i < round.size(); ++i) {
        const P3& a = round[i];
        const P3& b = round[(i + 1) % round.size()];
        if (a.y <= mid && b.y > mid) {
            const double f = (mid - a.y) / (b.y - a.y);
            const double x = a.x + (b.x - a.x) * f;
            if (x > most) {
                most = x;
                first = i + 1;
                start = P3{x, mid, 0.0};
            }
        }
    }
    std::vector<P3> path{start};
    for (size_t i = 0; i < round.size(); ++i) {
        path.push_back(round[(first + i) % round.size()]);
    }
    path.push_back(start);
    std::vector<double> far{0.0};
    for (size_t i = 1; i < path.size(); ++i) {
        far.push_back(far.back() + std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y));
    }
    loop.length = far.back();
    if (loop.length <= 1e-9) {
        return loop;
    }
    size_t k = 1;
    for (int i = 0; i < n; ++i) {
        const double want = loop.length * i / n;
        while (k + 1 < far.size() && far[k] < want) {
            ++k;
        }
        const double f = (want - far[k - 1]) / std::max(1e-12, far[k] - far[k - 1]);
        loop.spots.push_back(Spot{path[k - 1].x + (path[k].x - path[k - 1].x) * f, path[k - 1].y + (path[k].y - path[k - 1].y) * f, 1.0, 0.0});
    }
    for (int i = 0; i < n; ++i) {
        const Spot& a = loop.spots[static_cast<size_t>((i + n - 1) % n)];
        const Spot& b = loop.spots[static_cast<size_t>((i + 1) % n)];
        const double l = std::max(1e-12, std::hypot(b.x - a.x, b.y - a.y));
        loop.spots[static_cast<size_t>(i)].ox = (b.y - a.y) / l;
        loop.spots[static_cast<size_t>(i)].oy = (a.x - b.x) / l;
    }
    return loop;
}

// Where a box of this width and height sits on the strap, `s` along it: outside the strap (its half thickness) and clear by
// `gap` of every point behind the box, leaning with the body by at most `lean` (the tangent of the angle).
inline Seat fitBox(const std::vector<P3>& points, const Loop& loop, double s, double width, double height, double gap, double strapHalf, double lean = 0.36) {
    const Spot spot = along(loop, s, width);
    Seat seat;
    // How far the body reaches out at each height behind the box: the furthest in 16 rows.
    constexpr int kRows = 16;
    double reach[kRows];
    double rowZ[kRows];
    std::fill(reach, reach + kRows, -1e30);
    const double half = height * 0.5;
    for (const P3& p : points) {
        const double dx = p.x - spot.x;
        const double dy = p.y - spot.y;
        const double side = -dx * spot.oy + dy * spot.ox;
        if (std::abs(p.z) > half + gap || std::abs(side) > width * 0.5 + gap) {
            continue;
        }
        const int row = std::clamp(static_cast<int>((p.z + half) / height * kRows), 0, kRows - 1);
        const double out = dx * spot.ox + dy * spot.oy;
        if (out > reach[row]) {
            reach[row] = out;
            rowZ[row] = p.z;
        }
    }
    // The strap under it, at the box's middle and at both ends (it curves away there, never towards).
    const double strap = strapHalf;
    double bestLean = 0.0;
    double bestOut = 1e30;
    double leastOff = 1e30;
    // The straight edge that lies closest: of all leans, the one that needs least room at the middle, then the least lean.
    for (int i = -12; i <= 12; ++i) {
        const double t = lean * i / 12.0;
        double need = strap + std::abs(t) * height * 0.28;  // the strap is lower than the box
        for (int r = 0; r < kRows; ++r) {
            if (reach[r] > -1e29) {
                need = std::max(need, reach[r] + gap - t * rowZ[r]);
            }
        }
        const double off = need + 0.02 * std::abs(t) * height;
        if (off < leastOff - 1e-9) {
            leastOff = off;
            bestLean = t;
            bestOut = need;
        }
    }
    const double l = std::sqrt(1.0 + bestLean * bestLean);
    seat.at = P3{spot.x + spot.ox * bestOut, spot.y + spot.oy * bestOut, 0.0};
    seat.up = P3{spot.ox * bestLean / l, spot.oy * bestLean / l, 1.0 / l};
    seat.out = P3{spot.ox / l, spot.oy / l, -bestLean / l};
    seat.left = P3{-spot.oy, spot.ox, 0.0};
    return seat;
}

// The body moves under the belt: it bends, twists and sits, and flesh is pushed out where it folds. The belt follows its bones,
// and then gives way by what is missing, never more than `most`. `points` are a few hundred of the body's as they are now
// (looseSample), in the same space as the seat.
inline double giveBox(const std::vector<P3>& points, const Seat& seat, double width, double height, double depth, double gap, double most) {
    double push = 0.0;
    for (const P3& p : points) {
        const P3 d{p.x - seat.at.x, p.y - seat.at.y, p.z - seat.at.z};
        const double out = d.x * seat.out.x + d.y * seat.out.y + d.z * seat.out.z;
        if (out <= push - gap || out > depth + most) {
            continue;
        }
        const double side = std::abs(d.x * seat.left.x + d.y * seat.left.y + d.z * seat.left.z);
        const double high = std::abs(d.x * seat.up.x + d.y * seat.up.y + d.z * seat.up.z);
        // Full where it lies behind the box, easing to nothing a little past its edges, so that nothing jumps.
        const double ease = std::max(0.0, std::max(side - width * 0.5, high - height * 0.5)) / (4.0 * gap + 1e-9);
        if (ease < 1.0) {
            push = std::max(push, (out + gap) * (1.0 - ease));
        }
    }
    return std::min(push, most);
}

// A thigh that comes up (sitting, a high step) meets a box from below, and no push outward clears it: the whole belt slides up
// by the most any of its boxes needs, as a real one does. `thighs`: the legs' points as they are now.
inline double liftBox(const std::vector<P3>& thighs, const Seat& seat, double width, double height, double depth, double gap, double most) {
    double lift = 0.0;
    for (const P3& p : thighs) {
        const P3 d{p.x - seat.at.x, p.y - seat.at.y, p.z - seat.at.z};
        const double high = d.x * seat.up.x + d.y * seat.up.y + d.z * seat.up.z + height * 0.5;
        const double out = d.x * seat.out.x + d.y * seat.out.y + d.z * seat.out.z;
        const double side = std::abs(d.x * seat.left.x + d.y * seat.left.y + d.z * seat.left.z);
        const double past = std::max(std::max(side - width * 0.5, out - depth), -out);
        const double ease = std::max(0.0, past) / (8.0 * gap + 1e-9);
        if (high > -gap && high < most + gap && ease < 1.0) {
            lift = std::max(lift, (high + gap) * (1.0 - ease));
        }
    }
    return std::min(lift, most);
}

// The same for the strap: how far each spot gives way. `spotOf` names the spot each point lies behind; the give is spread to
// its neighbours so that the strap stays a smooth line.
struct Frame3 {
    P3 at;
    P3 out;
    P3 up;
};
inline void giveStrap(const std::vector<P3>& points, const std::vector<int>& spotOf, const std::vector<Frame3>& spots, double high, double gap, double most,
                      std::vector<double>& give) {
    const int n = static_cast<int>(spots.size());
    std::vector<double> need(spots.size(), 0.0);
    for (size_t i = 0; i < points.size() && i < spotOf.size(); ++i) {
        if (spotOf[i] < 0) {
            continue;
        }
        const size_t k = static_cast<size_t>(spotOf[i]);
        const Frame3& f = spots[k];
        const P3 d{points[i].x - f.at.x, points[i].y - f.at.y, points[i].z - f.at.z};
        if (std::abs(d.x * f.up.x + d.y * f.up.y + d.z * f.up.z) > high * 0.5 + gap) {
            continue;
        }
        need[k] = std::max(need[k], d.x * f.out.x + d.y * f.out.y + d.z * f.out.z + gap);
    }
    give.assign(spots.size(), 0.0);
    constexpr int kReach = 4;
    for (int i = 0; i < n; ++i) {
        for (int j = -kReach; j <= kReach; ++j) {
            const double fall = 1.0 - static_cast<double>(j * j) / ((kReach + 1.0) * (kReach + 1.0));
            give[static_cast<size_t>(i)] = std::max(give[static_cast<size_t>(i)], std::min(most, need[static_cast<size_t>((i + j + n) % n)]) * fall);
        }
    }
}

// Which points to keep for the two above: the outermost one in each cell of a grid round the body (`cell` wide), within
// `halfHeight`. Returns their numbers, in a fixed order.
inline std::vector<int> looseSample(const std::vector<P3>& points, double halfHeight, double cell) {
    const int rows = std::max(1, static_cast<int>(std::ceil(2.0 * halfHeight / cell)));
    double far = 0.0;
    double cx = 0.0;
    double cy = 0.0;
    int in = 0;
    for (const P3& p : points) {
        if (std::abs(p.z) <= halfHeight) {
            cx += p.x;
            cy += p.y;
            ++in;
        }
    }
    if (in == 0) {
        return {};
    }
    cx /= in;
    cy /= in;
    for (const P3& p : points) {
        if (std::abs(p.z) <= halfHeight) {
            far = std::max(far, std::hypot(p.x - cx, p.y - cy));
        }
    }
    const int turns = std::max(8, static_cast<int>(std::ceil(2.0 * 3.14159265358979 * far / cell)));
    std::vector<int> best(static_cast<size_t>(rows) * static_cast<size_t>(turns), -1);
    std::vector<double> reach(best.size(), -1.0);
    for (size_t i = 0; i < points.size(); ++i) {
        const P3& p = points[i];
        if (std::abs(p.z) > halfHeight) {
            continue;
        }
        const int r = std::clamp(static_cast<int>((p.z + halfHeight) / (2.0 * halfHeight) * rows), 0, rows - 1);
        const int t = std::clamp(static_cast<int>((std::atan2(p.y - cy, p.x - cx) / (2.0 * 3.14159265358979) + 0.5) * turns), 0, turns - 1);
        const size_t k = static_cast<size_t>(r) * static_cast<size_t>(turns) + static_cast<size_t>(t);
        const double d = std::hypot(p.x - cx, p.y - cy);
        if (d > reach[k]) {
            reach[k] = d;
            best[k] = static_cast<int>(i);
        }
    }
    std::vector<int> out;
    for (const int i : best) {
        if (i >= 0) {
            out.push_back(i);
        }
    }
    return out;
}

// How far the belt must move up so that nothing of a tail (or of anything else it may not cross) lies in its height, at most
// `most`. Points as above.
inline double liftOver(const std::vector<P3>& tail, double halfHeight, double most) {
    double lift = 0.0;
    for (const P3& p : tail) {
        if (p.z > -halfHeight - most) {
            lift = std::max(lift, p.z + halfHeight);
        }
    }
    return std::min(lift, most);
}

}  // namespace colony::beltfit
