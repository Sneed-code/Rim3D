#include "ColonySim/Unclip.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace colony::unclip {

using arm::add;
using arm::cross;
using arm::dot;
using arm::length;
using arm::mul;
using arm::normal;
using arm::sub;

namespace {

constexpr double kNever = 1.0e9;

double unclipClamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
V3 unclipMix(const V3& a, const V3& b, double t) { return add(a, mul(sub(b, a), t)); }

// The least turn that takes unit a to unit b, applied to v.
struct Turn {
    V3 axis;
    double c = 1.0;
    V3 of(const V3& v) const {  // Rodrigues with an unscaled axis (|axis| = sine)
        const V3 w = cross(axis, v);
        return add(add(mul(v, c), w), mul(axis, dot(axis, v) / (1.0 + c)));
    }
};
Turn unclipTurn(const V3& a, const V3& b) {
    Turn t;
    t.c = unclipClamp(dot(a, b), -0.9999, 1.0);
    t.axis = cross(a, b);
    return t;
}

double unclipShare(std::vector<double>& v, double share) {
    if (v.empty()) {
        return 0.0;
    }
    const size_t k = std::min(v.size() - 1, static_cast<size_t>(share * static_cast<double>(v.size())));
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k), v.end());
    return v[k];
}

// The three ways through a cloud of points, longest first (Jacobi on the covariance).
void unclipAxes(const std::vector<V3>& p, const V3& mid, V3 (&axis)[3]) {
    double m[3][3] = {};
    for (const V3& q : p) {
        const V3 d = sub(q, mid);
        const double e[3] = {d.x, d.y, d.z};
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                m[i][j] += e[i] * e[j];
            }
        }
    }
    double v[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int sweep = 0; sweep < 24; ++sweep) {
        for (int i = 0; i < 2; ++i) {
            for (int j = i + 1; j < 3; ++j) {
                if (std::abs(m[i][j]) < 1e-14) {
                    continue;
                }
                const double th = 0.5 * std::atan2(2.0 * m[i][j], m[j][j] - m[i][i]);
                const double c = std::cos(th);
                const double s = std::sin(th);
                for (int k = 0; k < 3; ++k) {
                    const double a = m[i][k];
                    const double b = m[j][k];
                    m[i][k] = c * a - s * b;
                    m[j][k] = s * a + c * b;
                }
                for (int k = 0; k < 3; ++k) {
                    const double a = m[k][i];
                    const double b = m[k][j];
                    m[k][i] = c * a - s * b;
                    m[k][j] = s * a + c * b;
                    const double e = v[k][i];
                    const double f = v[k][j];
                    v[k][i] = c * e - s * f;
                    v[k][j] = s * e + c * f;
                }
            }
        }
    }
    int order[3] = {0, 1, 2};
    std::sort(order, order + 3, [&m](int a, int b) { return m[a][a] > m[b][b]; });
    for (int i = 0; i < 3; ++i) {
        axis[i] = V3{v[0][order[i]], v[1][order[i]], v[2][order[i]]};
    }
}

Tube unclipPlace(const Tube& t, const Frame& f) { return Tube{toWorld(f, t.a), toWorld(f, t.b), t.ra, t.rb}; }

}  // namespace

V3 toWorld(const Frame& f, const V3& v) { return add(f.at, add(mul(f.x, v.x), add(mul(f.y, v.y), mul(f.z, v.z)))); }
V3 toLocal(const Frame& f, const V3& world) {
    const V3 d = sub(world, f.at);
    return V3{dot(d, f.x), dot(d, f.y), dot(d, f.z)};
}

Contact contact(const Tube& p, const Tube& q) {
    const V3 u = sub(p.b, p.a);
    const V3 v = sub(q.b, q.a);
    const V3 w = sub(p.a, q.a);
    const double a = dot(u, u);
    const double b = dot(u, v);
    const double c = dot(v, v);
    const double d = dot(u, w);
    const double e = dot(v, w);
    const double den = a * c - b * b;
    double s = den > 1e-9 * a * c + 1e-18 ? unclipClamp((b * e - c * d) / den, 0.0, 1.0) : 0.5;
    double t = c > 1e-12 ? unclipClamp((b * s + e) / c, 0.0, 1.0) : 0.0;
    s = a > 1e-12 ? unclipClamp((b * t - d) / a, 0.0, 1.0) : 0.0;
    t = c > 1e-12 ? unclipClamp((b * s + e) / c, 0.0, 1.0) : 0.0;
    Contact best;
    best.depth = -kNever;
    // The nearest points of the two lines, and the thick ends: a tapered tube may be deepest at an end instead.
    const auto tryAt = [&](double sp, double tq) {
        const V3 gap = sub(unclipMix(p.a, p.b, sp), unclipMix(q.a, q.b, tq));
        const double dist = length(gap);
        const double depth = p.ra + (p.rb - p.ra) * sp + q.ra + (q.rb - q.ra) * tq - dist;
        if (depth > best.depth) {
            best.depth = depth;
            best.apart = dist;
            best.onP = sp;
            best.onQ = tq;
            best.out = dist > 1e-9 ? mul(gap, 1.0 / dist) : V3{};
        }
    };
    tryAt(s, t);
    if (best.depth > -0.5 * (std::abs(p.ra - p.rb) + std::abs(q.ra - q.rb)) && (p.ra != p.rb || q.ra != q.rb)) {
        for (const double sp : {0.0, 1.0}) {
            const V3 at = sp == 0.0 ? p.a : p.b;
            tryAt(sp, c > 1e-12 ? unclipClamp(dot(sub(at, q.a), v) / c, 0.0, 1.0) : 0.0);
        }
        for (const double tq : {0.0, 1.0}) {
            const V3 at = tq == 0.0 ? q.a : q.b;
            tryAt(a > 1e-12 ? unclipClamp(dot(sub(at, p.a), u) / a, 0.0, 1.0) : 0.0, tq);
        }
    }
    if (dot(best.out, best.out) < 0.5) {  // one line runs through the other: any way across both
        best.out = normal(cross(u, v));
        if (dot(best.out, best.out) < 0.5) {
            best.out = V3{0.0, 0.0, 1.0};
        }
    }
    return best;
}

namespace {

// Tubes for one lot of skin that hangs on a bone running `ahead` (zero: it ends there), and how far off them the skin is.
struct Fit {
    std::vector<Tube> tubes;
    double off = 0.0;  // nine tenths of the skin is nearer than this
    V3 mid;
    V3 split;  // its longest way
};
Fit unclipFit(const std::vector<V3>& pts, const V3& ahead) {
    Fit fit;
    V3 mid;
    for (const V3& p : pts) {
        mid = add(mid, mul(p, 1.0 / static_cast<double>(pts.size())));
    }
    V3 axis[3];
    unclipAxes(pts, mid, axis);
    double lo[3];
    double hi[3];
    for (int i = 0; i < 3; ++i) {
        std::vector<double> along;
        along.reserve(pts.size());
        for (const V3& p : pts) {
            along.push_back(dot(sub(p, mid), axis[i]));
        }
        lo[i] = unclipShare(along, 0.02);
        hi[i] = unclipShare(along, 0.98);
    }
    V3 centre = mid;
    double half[3];
    for (int i = 0; i < 3; ++i) {
        centre = add(centre, mul(axis[i], 0.5 * (lo[i] + hi[i])));
        half[i] = 0.5 * (hi[i] - lo[i]);
    }
    int run = 0;
    if (dot(ahead, ahead) > 1e-12) {
        for (int i = 1; i < 3; ++i) {
            run = std::abs(dot(ahead, axis[i])) > std::abs(dot(ahead, axis[run])) ? i : run;
        }
    } else {
        run = half[1] > half[0] ? (half[2] > half[1] ? 2 : 1) : (half[2] > half[0] ? 2 : 0);
    }
    int deep = (run + 1) % 3;
    int broad = (run + 2) % 3;
    if (half[deep] > half[broad]) {
        std::swap(deep, broad);
    }
    const double thin = std::max(half[deep], 1e-6);
    const bool across = half[broad] > half[run];
    const V3 along = axis[across ? broad : run];
    const V3 wide = axis[across ? run : broad];
    const double longHalf = half[across ? broad : run];
    const double wideHalf = half[across ? run : broad];
    const int count = static_cast<int>(unclipClamp(std::floor(wideHalf / thin + 0.5), 1.0, 4.0));
    std::vector<Tube> tubes;
    for (int i = 0; i < count; ++i) {
        const double side = count == 1 ? 0.0 : std::max(0.0, wideHalf - thin) * (2.0 * i / (count - 1) - 1.0);
        const V3 c = add(centre, mul(wide, side));
        const double reach = std::max(0.0, longHalf - thin);
        tubes.push_back(Tube{sub(c, mul(along, reach)), add(c, mul(along, reach)), thin, thin});
    }
    // Each end as thick as the skin nearest to it leaves room for.
    std::vector<std::array<std::vector<double>, 2>> room(tubes.size());
    for (const V3& p : pts) {
        size_t nearest = 0;
        double best = kNever;
        double where = 0.0;
        for (size_t i = 0; i < tubes.size(); ++i) {
            const V3 line = sub(tubes[i].b, tubes[i].a);
            const double sq = dot(line, line);
            const double t = sq > 1e-12 ? unclipClamp(dot(sub(p, tubes[i].a), line) / sq, 0.0, 1.0) : 0.5;
            const double d = length(sub(p, unclipMix(tubes[i].a, tubes[i].b, t)));
            if (d < best) {
                best = d;
                nearest = i;
                where = t;
            }
        }
        if (where <= 0.6) {
            room[nearest][0].push_back(best);
        }
        if (where >= 0.4) {
            room[nearest][1].push_back(best);
        }
    }
    for (size_t i = 0; i < tubes.size(); ++i) {
        Tube t = tubes[i];
        if (room[i][0].size() + room[i][1].size() < 6) {
            continue;  // no skin of its own there
        }
        const double a = room[i][0].size() >= 3 ? unclipShare(room[i][0], 0.25) : thin;
        const double b = room[i][1].size() >= 3 ? unclipShare(room[i][1], 0.25) : thin;
        t.ra = std::min(a, 1.25 * thin);
        t.rb = std::min(b, 1.25 * thin);
        fit.tubes.push_back(t);
    }
    std::vector<double> off;
    off.reserve(pts.size());
    for (const V3& p : pts) {
        double nearest = kNever;
        for (const Tube& t : fit.tubes) {
            const V3 line = sub(t.b, t.a);
            const double sq = dot(line, line);
            const double u = sq > 1e-12 ? unclipClamp(dot(sub(p, t.a), line) / sq, 0.0, 1.0) : 0.5;
            nearest = std::min(nearest, length(sub(p, unclipMix(t.a, t.b, u))) - (t.ra + (t.rb - t.ra) * u));
        }
        off.push_back(nearest);
    }
    fit.off = unclipShare(off, 0.9);
    fit.mid = centre;
    fit.split = axis[0];
    return fit;
}

// Skin its tubes leave far out (the barrel of a big beast, a skull with its snout) is halved along its longest way and
// each half measured for itself.
void unclipSplit(const std::vector<V3>& pts, const V3& ahead, size_t least, int halvings, double far, std::vector<Tube>& out) {
    const Fit fit = unclipFit(pts, ahead);
    if (halvings > 0 && fit.off > far) {
        std::vector<V3> half[2];
        for (const V3& p : pts) {
            half[dot(sub(p, fit.mid), fit.split) > 0.0 ? 1 : 0].push_back(p);
        }
        if (half[0].size() >= least && half[1].size() >= least) {
            unclipSplit(half[0], ahead, least, halvings - 1, far, out);
            unclipSplit(half[1], ahead, least, halvings - 1, far, out);
            return;
        }
    }
    out.insert(out.end(), fit.tubes.begin(), fit.tubes.end());
}

}  // namespace

std::vector<BoneTube> measure(const std::vector<int>& parent, const std::vector<Frame>& rest, const std::vector<Skin>& skin, int least, double far) {
    std::vector<std::vector<V3>> of(rest.size());
    for (const Skin& s : skin) {
        if (s.bone >= 0 && static_cast<size_t>(s.bone) < rest.size()) {
            of[static_cast<size_t>(s.bone)].push_back(s.at);
        }
    }
    std::vector<BoneTube> out;
    for (size_t bone = 0; bone < rest.size(); ++bone) {
        const std::vector<V3>& pts = of[bone];
        if (pts.size() < static_cast<size_t>(std::max(4, least))) {
            continue;
        }
        // The way the bone itself runs: towards its children that carry skin. Its thickness is measured across that way, so a
        // slice of a back is as thick as the back is deep, however short the slice.
        V3 ahead;
        for (size_t k = 0; k < rest.size(); ++k) {
            if (parent[k] == static_cast<int>(bone) && !of[k].empty()) {
                ahead = add(ahead, sub(rest[k].at, rest[bone].at));
            }
        }
        std::vector<Tube> tubes;
        unclipSplit(pts, ahead, static_cast<size_t>(std::max(4, least)), 4, far, tubes);
        for (const Tube& t : tubes) {
            out.push_back(BoneTube{static_cast<int>(bone), Tube{toLocal(rest[bone], t.a), toLocal(rest[bone], t.b), t.ra, t.rb}});
        }
    }
    return out;
}

void Rig::build(const std::vector<int>& parent, const std::vector<Frame>& rest, const std::vector<BoneTube>& tubes, const std::vector<Limb>& limbs) {
    tubes_ = tubes;
    limbs_ = limbs;
    const size_t n = tubes_.size();
    limb_.assign(n, -1);
    link_.assign(n, 0);
    for (size_t i = 0; i < n; ++i) {
        // The nearest bone up the tree that a limb names (a finger's is the hand, a twist bone's the forearm).
        for (int b = tubes_[i].bone; b >= 0 && limb_[i] < 0; b = parent[static_cast<size_t>(b)]) {
            for (size_t l = 0; l < limbs_.size() && limb_[i] < 0; ++l) {
                for (size_t k = 0; k < limbs_[l].bones.size(); ++k) {
                    if (limbs_[l].bones[k] == b) {
                        limb_[i] = static_cast<int>(l);
                        link_[i] = static_cast<int>(k);
                        break;
                    }
                }
            }
        }
    }
    from_.assign(n, 1.0);
    to_.assign(n, 1.0);
    for (size_t i = 0; i < n; ++i) {
        const std::vector<int>* bones = limb_[i] >= 0 ? &limbs_[static_cast<size_t>(limb_[i])].bones : nullptr;
        if (bones && static_cast<size_t>(link_[i]) + 1 < bones->size()) {
            const V3 start = rest[static_cast<size_t>((*bones)[static_cast<size_t>(link_[i])])].at;
            const V3 line = sub(rest[static_cast<size_t>((*bones)[static_cast<size_t>(link_[i]) + 1])].at, start);
            const double sq = std::max(dot(line, line), 1e-12);
            const Tube t = unclipPlace(tubes_[i].tube, rest[static_cast<size_t>(tubes_[i].bone)]);
            from_[i] = unclipClamp(dot(sub(t.a, start), line) / sq, 0.0, 1.0);
            to_[i] = unclipClamp(dot(sub(t.b, start), line) / sq, 0.0, 1.0);
        }
    }
    allow_.assign(n * n, 0.0);
    const std::vector<Tube> at = place(tubes_, rest);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j) {
            const bool same = limb_[i] == limb_[j] && (limb_[i] < 0 || std::abs(link_[i] - link_[j]) <= 1);
            const auto fold = [this](size_t a, size_t b) { return limb_[a] >= 0 && limb_[b] < 0 && link_[a] == 0 && limbs_[static_cast<size_t>(limb_[a])].folds; };
            // A neck stands between two shoulders that grow from the same bone: on a giant their muscle rises to the jaw when
            // the arms go up. That is flesh on flesh as well, and a head that gives way to it is thrown about.
            const auto shrug = [&](size_t a, size_t b) {
                if (limb_[a] < 0 || limb_[b] >= 0) {
                    return false;
                }
                const Limb& l = limbs_[static_cast<size_t>(limb_[a])];
                const int from = parent[static_cast<size_t>(l.bones[0])];
                return l.folds && l.bones.size() == 2 && from >= 0 && parent[static_cast<size_t>(tubes_[b].bone)] == from;
            };
            allow_[i * n + j] = same || fold(i, j) || fold(j, i) || shrug(i, j) || shrug(j, i) ? kNever : std::max(0.0, contact(at[i], at[j]).depth);
        }
    }
}

std::vector<Tube> place(const std::vector<BoneTube>& tubes, const std::vector<Frame>& pose) {
    std::vector<Tube> out;
    out.reserve(tubes.size());
    for (const BoneTube& t : tubes) {
        out.push_back(unclipPlace(t.tube, pose[static_cast<size_t>(t.bone)]));
    }
    return out;
}

namespace {

// How much deeper a touch on a limb may be near where the limb grows out of the body: any depth in the socket, none further
// out. An allowance rather than a weight, so that a hand sliding along a thigh comes out of it little by little.
double unclipSocket(int link, double along, const Tuning& t) {
    return link > 0 ? 0.0 : 0.25 * t.unit * (1.0 - unclipClamp((along - t.socket) / 0.3, 0.0, 1.0));
}

// A limb whose very root is inside something (a hip between a beast's teeth) can't leave it there: as deep as the root is,
// fading out along the first bone.
double unclipRooted(const V3& root, double r, const Tube& in, double along) {
    const double depth = along < 1.0 ? contact(Tube{root, root, r, r}, in).depth : 0.0;
    return std::max(0.0, depth) * (1.0 - unclipClamp(along, 0.0, 1.0));
}

double unclipFloorDepth(const Tube& t, const Floor& f, double& along) {
    const double a = t.ra - dot(sub(t.a, f.at), f.n);
    const double b = t.rb - dot(sub(t.b, f.at), f.n);
    along = a > b ? 0.0 : 1.0;
    return std::max(a, b);
}

// The line a trunk is strung along: a person's from hips to neck, a horse's from rump to shoulder.
struct Column {
    V3 mid;
    V3 way;
    bool on = false;
};
Column unclipColumn(const std::vector<V3>& mids) {
    Column c;
    if (mids.size() < 3) {
        return c;
    }
    for (const V3& m : mids) {
        c.mid = add(c.mid, mul(m, 1.0 / static_cast<double>(mids.size())));
    }
    V3 axis[3];
    unclipAxes(mids, c.mid, axis);
    double spread[2] = {0.0, 0.0};
    for (const V3& m : mids) {
        for (int i = 0; i < 2; ++i) {
            const double d = dot(sub(m, c.mid), axis[i]);
            spread[i] += d * d;
        }
    }
    c.way = axis[0];
    c.on = spread[0] > 2.0 * spread[1];
    return c;
}

}  // namespace

double seatRise(const Rig& rig, const std::vector<Tube>& own, const Other& seat, const V3& up, double give, double most) {
    double rise = 0.0;
    for (int round = 0; round < 8; ++round) {
        double more = 0.0;
        for (size_t i = 0; i < own.size() && i < rig.tubes().size(); ++i) {
            if (rig.limbOf(static_cast<int>(i)) >= 0) {
                continue;
            }
            const V3 by = mul(up, rise);
            const Tube t{add(own[i].a, by), add(own[i].b, by), own[i].ra, own[i].rb};
            for (int j = 0; j < seat.count; ++j) {
                const Contact c = contact(t, seat.tubes[j]);
                // A belly against a neck in front of it hardly gets out upwards: such a one counts for less.
                const double upward = dot(c.out, up);
                if (c.depth > give && upward > 0.2) {
                    more = std::max(more, (c.depth - give) / std::max(upward, 0.5));
                }
            }
        }
        if (more < 1e-3 * most) {
            break;
        }
        rise = std::min(most, rise + more);
    }
    return rise;
}

double clipping(const Rig& rig, const std::vector<Tube>& own, const std::vector<Other>& others, const Floor& floor, const Tuning& tuning, int* worstA,
                int* worstB) {
    double worst = 0.0;
    const double skin = tuning.skin * tuning.unit;
    const auto note = [&](double depth, int a, int b) {
        if (depth > worst) {
            worst = depth;
            if (worstA) {
                *worstA = a;
            }
            if (worstB) {
                *worstB = b;
            }
        }
    };
    const int n = static_cast<int>(own.size());
    for (int i = 0; i < n; ++i) {
        const int limb = rig.limbOf(i);
        for (int j = 0; j < n; ++j) {
            if (limb < 0 || rig.limbOf(j) == limb || (rig.limbOf(j) >= 0 && j < i)) {
                continue;
            }
            const double allow = rig.allowed(i, j) + skin;
            if (allow >= kNever) {
                continue;
            }
            const Contact c = contact(own[static_cast<size_t>(i)], own[static_cast<size_t>(j)]);
            const double other = rig.limbOf(j) >= 0 ? unclipSocket(rig.linkOf(j), rig.along(j, c.onQ), tuning) : 0.0;
            note(c.depth - allow - unclipSocket(rig.linkOf(i), rig.along(i, c.onP), tuning) - other, i, j);
        }
        int at = n;
        for (const Other& o : others) {
            for (int j = 0; j < o.count; ++j, ++at) {
                const Tube& t = own[static_cast<size_t>(i)];
                const Contact c = contact(t, o.tubes[j]);
                if (c.depth - skin > worst) {
                    const bool b = rig.along(i, 1.0) < rig.along(i, 0.0);
                    const double socket = limb >= 0 && rig.linkOf(i) == 0 ? unclipRooted(b ? t.b : t.a, b ? t.rb : t.ra, o.tubes[j], rig.along(i, c.onP)) : 0.0;
                    note(c.depth - skin - socket, i, at);
                }
            }
        }
        if (dot(floor.n, floor.n) > 0.5) {
            double along = 0.0;
            note(unclipFloorDepth(own[static_cast<size_t>(i)], floor, along) - skin, i, -1);
        }
    }
    return worst;
}

bool Solver::idle() const {
    const auto still = [](const V3& o) { return dot(o, o) < 1e-12; };
    return lift_ < 1e-6 && still(shift_) && std::all_of(lay_.begin(), lay_.end(), still) && std::all_of(offset_.begin(), offset_.end(), still);
}

Report Solver::step(const Rig& rig, const std::vector<int>& parent, std::vector<Frame>& pose, const std::vector<Other>& others, const Floor& floor,
                    double seconds, const Tuning& tuning, const std::vector<Held>& held) {
    Report report;
    const std::vector<Limb>& limbs = rig.limbs();
    const double skin = tuning.skin * tuning.unit;
    const double keep = std::exp(-std::max(0.0, seconds) / tuning.back);
    const bool known = !offset_.empty();
    const double step = seconds > 0.0 && known ? tuning.speed * tuning.unit * seconds : kNever;
    const double margin = tuning.margin * tuning.unit;
    // A thick body lies and kneels higher than the slim one whose motion it plays: up by what it is
    // in the ground. (Feet and hands find the floor by themselves.)
    if (tuning.lift > 0.0 && dot(floor.n, floor.n) > 0.5) {
        double want = 0.0;
        for (size_t i = 0; i < rig.tubes().size(); ++i) {
            const int limb = rig.limbOf(static_cast<int>(i));
            const Limb* l = limb >= 0 ? &limbs[static_cast<size_t>(limb)] : nullptr;
            // Its own trunk, its legs without the feet, and the shoulders (someone rolled over goes over one): what grows out of
            // the body and can't leave the ground without it.
            const bool leg = l && l->folds && l->bones.size() > 2 && rig.linkOf(static_cast<int>(i)) + 1 < static_cast<int>(l->bones.size());
            const bool shoulder = l && !l->folds && l->turns && rig.linkOf(static_cast<int>(i)) == 0;
            if (l && !leg && !shoulder) {
                continue;
            }
            double along = 0.0;
            want = std::max(want, unclipFloorDepth(unclipPlace(rig.tubes()[i].tube, pose[static_cast<size_t>(rig.tubes()[i].bone)]), floor, along) - tuning.squash * tuning.unit);
        }
        want = std::min(want, tuning.lift * tuning.unit);
        lift_ += unclipClamp(want - lift_, -0.25 * step, 0.25 * step);
        for (Frame& f : pose) {
            f.at = add(f.at, mul(floor.n, lift_));
        }
        report.shift = mul(floor.n, lift_);
    }
    // The whole body first: two chests in one place part, level, the feet with them.
    if (tuning.shift > 0.0 && (!others.empty() || dot(shift_, shift_) > 0.0)) {
        // (One who gives no way any more, the dead, stays where it was pushed to.)
        const bool limp = !others.empty() && std::all_of(others.begin(), others.end(), [](const Other& o) { return o.share <= 0.0; });
        V3 by = mul(shift_, wedged_ || limp ? 1.0 : keep);
        const auto trunkOut = [&] {
            V3 best;
            double most = 0.0;
            for (size_t i = 0; i < rig.tubes().size(); ++i) {
                // (In a struggle a leg that stands in the other one steps back with the whole body as well.)
                const int limb = rig.limbOf(static_cast<int>(i));
                if (limb >= 0 && (tuning.margin <= 0.0 || limbs[static_cast<size_t>(limb)].bones.size() < 3 || limbs[static_cast<size_t>(limb)].turns ||
                                  rig.linkOf(static_cast<int>(i)) == 0)) {
                    continue;
                }
                Tube t = unclipPlace(rig.tubes()[i].tube, pose[static_cast<size_t>(rig.tubes()[i].bone)]);
                t.a = add(t.a, by);
                t.b = add(t.b, by);
                for (const Other& o : others) {
                    for (int j = 0; j < o.count; ++j) {
                        if (o.trunk && !o.trunk[j]) {
                            continue;  // an arm goes round a chest; it doesn't push it away
                        }
                        const Contact c = contact(t, o.tubes[j]);
                        ++report.tests;
                        const V3 level = sub(c.out, mul(tuning.up, dot(c.out, tuning.up)));
                        const double way = length(level);
                        if (c.depth - skin + margin > most && way > (limb >= 0 ? 0.93 : 0.5)) {
                            most = c.depth - skin + margin;
                            best = mul(level, most * o.share / (way * way));
                        }
                    }
                }
            }
            return best;
        };
        for (int r = 0; r < 4; ++r) {
            const V3 out = trunkOut();
            if (dot(out, out) < 1e-6 * tuning.unit * tuning.unit) {
                break;
            }
            by = add(by, out);
        }
        const V3 change = sub(by, shift_);
        const double fast = length(change);
        by = fast > 0.25 * step ? add(shift_, mul(change, 0.25 * step / fast)) : by;
        const double far = length(by);
        shift_ = far > tuning.shift * tuning.unit ? mul(by, tuning.shift * tuning.unit / far) : (far < 1e-5 * tuning.unit ? V3{} : by);
        report.shift = add(report.shift, shift_);
        for (Frame& f : pose) {
            f.at = add(f.at, shift_);
        }
    }
    // What hangs together: tubes by limb and link, the held things among them.
    struct Piece {
        Tube at;     // as animated
        Tube now;    // as moved so far
        int limb = -1;
        int link = 0;
        int own = -1;  // index into the rig's tubes; -1 for a held thing
        double alongA = 0.0;  // where its ends lie along the bone's line, joint to joint
        double alongB = 0.0;
    };
    std::vector<Piece> pieces;
    pieces.reserve(rig.tubes().size() + held.size());
    for (size_t i = 0; i < rig.tubes().size(); ++i) {
        const BoneTube& t = rig.tubes()[i];
        Piece p;
        p.at = p.now = unclipPlace(t.tube, pose[static_cast<size_t>(t.bone)]);
        p.limb = rig.limbOf(static_cast<int>(i));
        p.link = rig.linkOf(static_cast<int>(i));
        p.own = static_cast<int>(i);
        pieces.push_back(p);
    }
    for (const Held& h : held) {
        Piece p;
        p.at = p.now = unclipPlace(h.tube.tube, pose[static_cast<size_t>(h.tube.bone)]);
        for (size_t l = 0; l < limbs.size(); ++l) {
            for (size_t k = 0; k < limbs[l].bones.size(); ++k) {
                if (limbs[l].bones[k] == h.tube.bone) {
                    p.limb = static_cast<int>(l);
                    p.link = static_cast<int>(k);
                }
            }
        }
        pieces.push_back(p);
    }
    // Every limb's joints in one row. A hand on a grip stays there, whatever its elbow does.
    const auto isFixed = [&tuning](size_t l) { return l < 32 && ((tuning.fixed >> l) & 1u) != 0; };
    const auto turnsEnd = [&](size_t l) { return limbs[l].turns && !isFixed(l); };
    std::vector<int> first(limbs.size() + 1, 0);
    for (size_t l = 0; l < limbs.size(); ++l) {
        first[l + 1] = first[l] + static_cast<int>(limbs[l].bones.size());
    }
    const size_t joints = static_cast<size_t>(first.back());
    std::vector<V3> at(joints);
    std::vector<V3> now(joints);
    std::vector<double> give(joints, 1.0);
    std::vector<double> reach(limbs.size(), 0.0);
    if (offset_.size() != joints) {
        offset_.assign(joints, V3{});
    }
    lay_.resize(limbs.size());
    for (size_t l = 0; l < limbs.size(); ++l) {
        const std::vector<int>& b = limbs[l].bones;
        const int up = parent[static_cast<size_t>(b[0])];
        const Frame root = up >= 0 ? pose[static_cast<size_t>(up)] : Frame{};
        for (size_t k = 0; k < b.size(); ++k) {
            const size_t j = static_cast<size_t>(first[l]) + k;
            at[j] = pose[static_cast<size_t>(b[k])].at;
            reach[l] += k ? length(sub(at[j], at[j - 1])) : 0.0;
            const V3& o = offset_[j];
            now[j] = k ? add(at[j], mul(add(mul(root.x, o.x), add(mul(root.y, o.y), mul(root.z, o.z))), keep)) : at[j];
        }
        if (isFixed(l) && b.size() > 1) {  // the body may have stepped back or been raised: what it holds has not
            now[static_cast<size_t>(first[l + 1]) - 1] = sub(at[static_cast<size_t>(first[l + 1]) - 1], report.shift);
        }
        give[static_cast<size_t>(first[l])] = 0.0;
        give[static_cast<size_t>(first[l + 1]) - 1] = isFixed(l) ? 0.0 : limbs[l].loose;
    }
    for (Piece& p : pieces) {
        if (p.limb >= 0 && p.link + 1 < static_cast<int>(limbs[static_cast<size_t>(p.limb)].bones.size())) {
            const size_t j = static_cast<size_t>(first[static_cast<size_t>(p.limb)] + p.link);
            const V3 line = sub(at[j + 1], at[j]);
            const double sq = std::max(dot(line, line), 1e-12);
            p.alongA = unclipClamp(dot(sub(p.at.a, at[j]), line) / sq, 0.0, 1.0);
            p.alongB = unclipClamp(dot(sub(p.at.b, at[j]), line) / sq, 0.0, 1.0);
        }
    }
    std::vector<double> bone(joints, 0.0);
    for (size_t l = 0; l < limbs.size(); ++l) {
        for (int j = first[l] + 1; j < first[l + 1]; ++j) {
            bone[static_cast<size_t>(j)] = length(sub(at[static_cast<size_t>(j)], at[static_cast<size_t>(j) - 1]));
        }
    }
    // Bones keep their lengths: from the end back to the body and out again, so that a hand stays where it is while the
    // elbow finds its place, as far as the arm reaches.
    const auto lengths = [&] {
        for (size_t l = 0; l < limbs.size(); ++l) {
            const size_t from = static_cast<size_t>(first[l]);
            const size_t end = static_cast<size_t>(first[l + 1]) - 1;
            const V3 root = at[from];
            const auto fit = [&](size_t fixed, size_t free, double want) {
                const V3 d = sub(now[free], now[fixed]);
                const double have = length(d);
                if (have > 1e-9) {
                    now[free] = add(now[fixed], mul(d, want / have));
                }
            };
            for (int again = 0; again < 4 && end > from + 1; ++again) {
                double off = 0.0;
                for (size_t j = from + 1; j <= end; ++j) {
                    off = std::max(off, std::abs(length(sub(now[j], now[j - 1])) - bone[j]));
                }
                if (off < 1e-4 * tuning.unit) {
                    break;
                }
                for (size_t j = end; j > from; --j) {
                    fit(j, j - 1, bone[j]);
                }
                now[from] = root;
                for (size_t j = from + 1; j <= end; ++j) {
                    fit(j - 1, j, bone[j]);
                }
            }
            for (size_t j = from + 1; j <= end; ++j) {
                fit(j - 1, j, bone[j]);
            }
        }
    };
    const auto carry = [&](Piece& p) {
        if (p.limb < 0) {
            return;
        }
        const size_t l = static_cast<size_t>(p.limb);
        const size_t j = static_cast<size_t>(first[l] + p.link);
        if (p.link + 1 == static_cast<int>(limbs[l].bones.size())) {
            const Turn turn = turnsEnd(l) ? unclipTurn(normal(sub(at[j], at[j - 1])), normal(sub(now[j], now[j - 1]))) : Turn{};
            p.now.a = add(now[j], turn.of(sub(p.at.a, at[j])));
            p.now.b = add(now[j], turn.of(sub(p.at.b, at[j])));
            return;
        }
        const Turn turn = unclipTurn(normal(sub(at[j + 1], at[j])), normal(sub(now[j + 1], now[j])));
        p.now.a = add(now[j], turn.of(sub(p.at.a, at[j])));
        p.now.b = add(now[j], turn.of(sub(p.at.b, at[j])));
    };
    const auto carryAll = [&] {
        for (Piece& p : pieces) {
            carry(p);
        }
    };
    // Moves the joints either side of a touch on piece p by `by`, the freer one more.
    const auto push = [&](const Piece& p, double on, const V3& by) {
        const size_t l = static_cast<size_t>(p.limb);
        const size_t j = static_cast<size_t>(first[l] + p.link);
        if (p.link + 1 == static_cast<int>(limbs[l].bones.size())) {
            now[j] = add(now[j], mul(by, limbs[l].loose > 0.0 && !isFixed(l) ? 1.0 : 0.0));
            return;
        }
        const double t = p.alongA + (p.alongB - p.alongA) * on;
        const double a = give[j] * (1.0 - t);
        const double b = give[j + 1] * t;
        const double sum = a * (1.0 - t) + b * t;
        if (sum < 1e-6) {
            return;
        }
        const double most = std::min(1.0 / sum, 3.0);
        now[j] = add(now[j], mul(by, a * most));
        now[j + 1] = add(now[j + 1], mul(by, b * most));
    };
    // Each trunk's own line, its own first and then the others'.
    std::vector<Column> columns(others.size() + 1);
    std::vector<V3> mids;
    for (const Piece& p : pieces) {
        if (p.limb < 0 && p.own >= 0) {
            mids.push_back(unclipMix(p.at.a, p.at.b, 0.5));
        }
    }
    columns[0] = unclipColumn(mids);
    for (size_t o = 0; o < others.size(); ++o) {
        mids.clear();
        for (int j = 0; j < others[o].count; ++j) {
            if (others[o].trunk && others[o].trunk[j]) {
                mids.push_back(unclipMix(others[o].tubes[j].a, others[o].tubes[j].b, 0.5));
            }
        }
        columns[o + 1] = unclipColumn(mids);
    }
    // The pairs worth looking at: those whose reach meets.
    struct Pair {
        int p = 0;
        int q = -1;           // a piece, or
        const Tube* fixed = nullptr;
        double allow = 0.0;
        double share = 1.0;
        double give = 1.0;  // the whole body's share of the way, when the limb can't get out
        const Column* round = nullptr;  // the way round, for a trunk
        const Column* other = nullptr;  // the one it belongs to, if not to this body
    };
    std::vector<Pair> pairs;
    const auto near = [&](const Tube& a, const Tube& b, double extra) {
        const double ha = 0.5 * length(sub(a.b, a.a)) + std::max(a.ra, a.rb);
        const double hb = 0.5 * length(sub(b.b, b.a)) + std::max(b.ra, b.rb);
        const V3 d = sub(unclipMix(a.a, a.b, 0.5), unclipMix(b.a, b.b, 0.5));
        const double r = ha + hb + extra;
        return dot(d, d) < r * r;
    };
    double farthest = 0.0;  // how far things may have been moved: a wider net
    for (size_t j = 0; j < joints; ++j) {
        farthest = std::max(farthest, length(sub(now[j], at[j])));
    }
    const double net = farthest + 0.08 * tuning.unit;
    const int n = static_cast<int>(pieces.size());
    for (int i = 0; i < n; ++i) {
        const Piece& p = pieces[static_cast<size_t>(i)];
        for (int j = i + 1; j < n; ++j) {
            const Piece& q = pieces[static_cast<size_t>(j)];
            if (p.limb == q.limb && (p.limb < 0 || std::abs(p.link - q.link) <= 1)) {
                continue;
            }
            const double allow = (p.own >= 0 && q.own >= 0 ? rig.allowed(p.own, q.own) : 0.0) + skin;
            if (allow < kNever && near(p.at, q.at, net)) {
                const Column* round = p.limb < 0 || q.limb < 0 ? &columns[0] : nullptr;
                pairs.push_back(p.limb >= 0 ? Pair{i, j, nullptr, allow, 1.0, 0.0, round, nullptr} : Pair{j, i, nullptr, allow, 1.0, 0.0, round, nullptr});
            }
        }
        if (p.limb < 0 || (tuning.gripped > 0.0 && p.link == 0 && limbs[static_cast<size_t>(p.limb)].folds && !limbs[static_cast<size_t>(p.limb)].turns)) {
            continue;  // (a thigh between jaws is led out by its cone below: a lip above it would push it up through the snout)
        }
        for (size_t k = 0; k < others.size(); ++k) {
            const Other& o = others[k];
            for (int j = 0; j < o.count; ++j) {
                if (near(p.at, o.tubes[j], net)) {
                    // A limb goes all the way round a trunk; two limbs meet half way.
                    const bool body = o.trunk && o.trunk[j];
                    pairs.push_back(Pair{i, -1, &o.tubes[j], skin - margin, body ? 1.0 : o.share, o.share, body ? &columns[k + 1] : nullptr, columns[k + 1].on ? &columns[k + 1] : nullptr});
                }
            }
        }
    }
    const bool ground = dot(floor.n, floor.n) > 0.5;
    if (pairs.empty() && !ground && farthest < 1e-9) {
        return report;
    }
    // One look at everything. With `move`, each limb is then pushed out of what it is deepest in, and only that: its other
    // touches are looked at again next round, from where it is by then (a hand of five tubes would be pushed five times over).
    struct Touch {
        double depth = 0.0;
        double full = 0.0;  // how far apart the two lines must be
        const Pair* pair = nullptr;
        double onP = 0.0;
        double onQ = 0.0;
        V3 out;
    };
    std::vector<Touch> worstOf(limbs.size());
    std::vector<V3> start = now;
    const auto was = [&](const Piece& p, double on) {
        const size_t j = static_cast<size_t>(first[static_cast<size_t>(p.limb)] + p.link);
        const V3 a = sub(start[j], at[j]);
        return p.link + 1 == static_cast<int>(limbs[static_cast<size_t>(p.limb)].bones.size())
                   ? a
                   : unclipMix(a, sub(start[j + 1], at[j + 1]), p.alongA + (p.alongB - p.alongA) * on);
    };
    bool around = true;
    const auto look = [&](bool move) {
        double worst = 0.0;
        std::fill(worstOf.begin(), worstOf.end(), Touch{});
        for (const Pair& c : pairs) {
            const Piece& p = pieces[static_cast<size_t>(c.p)];
            const Piece* q = c.q >= 0 ? &pieces[static_cast<size_t>(c.q)] : nullptr;
            const Contact hit = contact(p.now, q ? q->now : *c.fixed);
            ++report.tests;
            if (hit.depth <= c.allow) {
                continue;
            }
            const double along = p.alongA + (p.alongB - p.alongA) * hit.onP;
            const double socket = q                ? unclipSocket(p.link, along, tuning)
                                  : p.link == 0 ? unclipRooted(at[static_cast<size_t>(first[static_cast<size_t>(p.limb)])], p.at.ra, *c.fixed, along)
                                                : 0.0;
            const double depth = hit.depth - c.allow - socket -
                                 (q && q->limb >= 0 ? unclipSocket(q->link, q->alongA + (q->alongB - q->alongA) * hit.onQ, tuning) : 0.0);
            Touch& t = worstOf[static_cast<size_t>(p.limb)];
            if (depth > t.depth) {
                t = Touch{depth, hit.apart + depth, &c, hit.onP, hit.onQ, hit.out};
            }
            worst = std::max(worst, depth);
        }
        if (move && worst > 0.0) {
            for (const Touch& t : worstOf) {
                if (!t.pair) {
                    continue;
                }
                const Piece& p = pieces[static_cast<size_t>(t.pair->p)];
                // The way out it already took, where the two are nearly in one line: an arm that went round a chest stays on
                // that side of it instead of changing its mind from frame to frame.
                V3 way = t.out;
                double far = t.depth;
                const V3 gap = mul(t.out, t.full - t.depth);
                const auto farOut = [&] {
                    const double on = dot(gap, way);
                    return std::min(2.0 * t.depth, std::sqrt(std::max(0.0, on * on - dot(gap, gap) + t.full * t.full)) - on);
                };
                if (around && t.pair->round && t.pair->round->on) {
                    // Out of a trunk is out from its line, never along it: a rib pushing up and a waist pushing down would
                    // hold an arm between them for good.
                    const Column& c = *t.pair->round;
                    const auto level = [&c](const V3& v) { return sub(v, mul(c.way, dot(v, c.way))); };
                    const V3 from = level(sub(unclipMix(p.now.a, p.now.b, t.onP), c.mid));
                    const double off = length(from);
                    const V3 round = add(level(t.out), mul(from, 0.6 / std::max(off, 0.03 * tuning.unit)));
                    if (dot(round, round) > 0.01) {
                        way = normal(round);
                        far = farOut();
                    }
                }
                const V3 before = was(p, t.onP);
                const double went = length(before);
                if (went > 0.005 * tuning.unit) {
                    way = normal(add(mul(way, t.full - t.depth), mul(before, 0.5 * t.full * std::min(1.0, went / (0.08 * tuning.unit)) / went)));
                    far = farOut();
                }
                // Off someone on the ground is up: a foot or a knee set on a back stands higher on a thick one, it doesn't slide off.
                if (tuning.margin > 0.0 && t.pair->q < 0 && dot(t.out, tuning.up) > 0.3) {
                    way = tuning.up;
                    far = farOut();
                }
                // Two limbs share the way by their thickness: a hand gives way to a head, not the head to the hand.
                double mine = t.pair->share;
                if (t.pair->q >= 0 && pieces[static_cast<size_t>(t.pair->q)].limb >= 0) {
                    const Piece& q = pieces[static_cast<size_t>(t.pair->q)];
                    const double u = p.at.ra + p.at.rb;
                    const double v = q.at.ra + q.at.rb;
                    mine = v * v * v / (u * u * u + v * v * v);
                    push(q, t.onQ, mul(way, -(1.0 - mine) * far));
                }
                push(p, t.onP, mul(way, mine * far));
            }
        }
        if (ground) {
            for (const Piece& p : pieces) {
                double along = 0.0;
                const double depth = p.limb >= 0 ? unclipFloorDepth(p.now, floor, along) - skin : 0.0;
                if (depth > 0.0) {
                    worst = std::max(worst, depth);
                    if (move) {
                        push(p, along, mul(floor.n, depth));
                    }
                }
            }
        }
        return worst;
    };
    // Held round the middle by jaws, a leg leaves them along the gap between them and is free beyond them: its first bone keeps
    // within a cone about that way, and the rest hangs from there as it did.
    const auto thick = [&](size_t l) {
        double r = 0.0;
        for (const Piece& p : pieces) {
            r = p.limb == static_cast<int>(l) && p.link == 0 ? std::max(r, p.at.rb) : r;
        }
        return r;
    };
    const auto leadOut = [&] {
        for (size_t l = 0; tuning.gripped > 0.0 && columns[0].on && l < limbs.size(); ++l) {
            const size_t from = static_cast<size_t>(first[l]);
            const size_t end = static_cast<size_t>(first[l + 1]) - 1;
            if (!limbs[l].folds || limbs[l].turns || end < from + 2 || bone[from + 1] < 0.2 * tuning.unit) {
                continue;
            }
            const V3 lane = dot(tuning.lane, tuning.lane) > 0.5 ? tuning.lane : columns[0].way;
            V3 out = mul(lane, dot(sub(at[from], columns[0].mid), lane) >= 0.0 ? 1.0 : -1.0);
            if (tuning.lips > 0.0) {
                const V3 to = sub(tuning.gap, now[from]);
                const double wide = std::max(dot(to, out) + tuning.lips, 0.3 * tuning.lips);
                V3 aim = add(mul(out, wide), mul(tuning.open, dot(to, tuning.open)));
                // Two legs out of the same side lie next to each other in the gap, never one on top of the other.
                const V3 fore = cross(lane, tuning.open);
                for (size_t m = 0; m < limbs.size(); ++m) {
                    const size_t root = static_cast<size_t>(first[m]);
                    if (m == l || !limbs[m].folds || limbs[m].turns || dot(sub(at[root], columns[0].mid), lane) * dot(sub(at[from], columns[0].mid), lane) < 0.0) {
                        continue;
                    }
                    const double apart = dot(sub(now[from], now[root]), fore);
                    const double knees = dot(sub(at[from + 1], at[root + 1]), fore) + apart;
                    const double half = std::max(0.5 * (thick(l) + thick(m)), 0.5 * std::abs(apart));
                    aim = add(aim, mul(fore, (knees > 0.0 || (knees == 0.0 && l < m) ? half : -half) - 0.5 * apart));
                }
                out = normal(aim);
            }
            const V3 has = normal(sub(now[from + 1], now[from]));
            const double c = dot(has, out);
            if (c >= tuning.gripped) {
                continue;
            }
            V3 aside = sub(has, mul(out, c));
            aside = dot(aside, aside) > 1e-8 ? normal(aside) : normal(cross(out, V3{0.3, 0.5, 0.8}));
            const V3 knee = add(now[from], mul(add(mul(out, tuning.gripped), mul(aside, std::sqrt(1.0 - tuning.gripped * tuning.gripped))), bone[from + 1]));
            const V3 by = sub(knee, now[from + 1]);
            for (size_t j = from + 1; j <= end; ++j) {
                now[j] = add(now[j], by);
            }
        }
    };
    const auto settle = [&] {
        lengths();
        carryAll();
        for (int r = 0; r < tuning.rounds; ++r) {
            // A hand is held where it is at first and let go little by little: one that rests on a back stays there if the
            // elbow alone can clear the arm, and slides round to where the arm does fit if not.
            const double loosen = std::max(0.0, 2.0 * r / tuning.rounds - 0.5);
            for (size_t l = 0; l < limbs.size(); ++l) {
                give[static_cast<size_t>(first[l + 1]) - 1] = std::min(1.0, isFixed(l) ? 0.0 : limbs[l].loose + (limbs[l].turns ? loosen : 0.0));
            }
            if (look(true) < 1e-3 * tuning.unit) {
                break;
            }
            leadOut();
            lengths();
            carryAll();
        }
        return look(false);
    };
    report.before = look(false);
    // An arm reaching for the far side of someone goes round them: the elbow out to the side it is nearest, the hand where it
    // was. Left to itself it would come out the way it went in and the hug end as two hands on a chest.
    const auto roundTrunk = [&] {
        for (size_t l = 0; l < limbs.size(); ++l) {
            const size_t from = static_cast<size_t>(first[l]);
            const size_t end = static_cast<size_t>(first[l + 1]) - 1;
            for (size_t o = 1; o < columns.size() && turnsEnd(l) && end == from + 2; ++o) {
                const Column& c = columns[o];
                const V3 a = sub(at[from], c.mid);
                const V3 b = sub(at[end], c.mid);
                const V3 near0 = sub(a, mul(c.way, dot(a, c.way)));
                const V3 far0 = sub(b, mul(c.way, dot(b, c.way)));
                const V3 side = normal(cross(sub(far0, near0), c.way));
                if (!c.on || dot(near0, far0) >= 0.0 || std::abs(dot(near0, side)) > 0.25 * tuning.unit) {
                    continue;
                }
                const double lean = dot(sub(now[from + 1], c.mid), side);
                const double out = 0.8 * bone[from + 1] - std::abs(lean);
                if (out > 0.0) {
                    now[from + 1] = add(now[from + 1], mul(side, lean >= 0.0 ? out : -out));
                }
                break;
            }
        }
    };
    roundTrunk();
    leadOut();
    double left = settle();
    if (left > 0.02 * tuning.unit) {
        // The way it went leads nowhere (an arm run right through a chest, elbow before it and hand behind): from the
        // animation afresh, and then round the trunk by its nearer and its further side.
        std::vector<V3> best = now;
        const std::vector<Touch> stuck = worstOf;
        std::vector<double> depth(limbs.size());
        for (size_t l = 0; l < limbs.size(); ++l) {
            depth[l] = stuck[l].depth;
        }
        for (int way = farthest > 0.0 ? 0 : 1; way < 4 && left > 0.02 * tuning.unit; ++way) {
            now = at;
            for (size_t l = 0; way > 0 && l < limbs.size(); ++l) {
                const Column* c = stuck[l].pair ? stuck[l].pair->round : nullptr;
                const size_t from = static_cast<size_t>(first[l]);
                const size_t end = static_cast<size_t>(first[l + 1]) - 1;
                if (way == 3 && !isFixed(l) && depth[l] > 0.02 * tuning.unit && columns[0].on) {
                    // Straight out the way the body itself lies: the legs of someone held in jaws, out past the teeth.
                    const V3 out = mul(columns[0].way, dot(sub(at[from], columns[0].mid), columns[0].way) >= 0.0 ? 1.0 : -1.0);
                    for (size_t j = from + 1; j <= end; ++j) {
                        now[j] = add(now[j - 1], mul(out, bone[j]));
                    }
                }
                if (way == 3 || !c || !c->on || !turnsEnd(l)) {
                    continue;
                }
                const V3 side = normal(cross(sub(at[end], at[from]), c->way));
                const double on = dot(sub(at[from + 1], c->mid), side) >= 0.0 ? 1.0 : -1.0;
                for (size_t j = from + 1; j <= end; ++j) {
                    now[j] = add(at[j], mul(side, (way == 1 ? on : -on) * 0.7 * reach[l]));
                }
            }
            leadOut();
            start = now;
            settle();
            left = 0.0;
            for (size_t l = 0; l < limbs.size(); ++l) {
                if (worstOf[l].depth < depth[l] - 0.015 * tuning.unit) {
                    depth[l] = worstOf[l].depth;
                    std::copy(now.begin() + first[l], now.begin() + first[l + 1], best.begin() + first[l]);
                }
                left = std::max(left, depth[l]);
            }
        }
        now = best;
    }
    // An arm that was led round somebody closes on them again: turned at the elbow towards where the hand was, until it
    // touches, so that a hug ends with the hand on a back and not in the air beyond it.
    const bool company = std::any_of(others.begin(), others.end(), [](const Other& o) { return o.count > 0; });
    for (size_t l = 0; l < limbs.size() && company && !(tuning.gripped > 0.0); ++l) {
        const size_t end = static_cast<size_t>(first[l + 1]) - 1;
        if (!turnsEnd(l) || end < static_cast<size_t>(first[l]) + 2 || length(sub(now[end], at[end])) < 0.04 * tuning.unit) {
            continue;
        }
        carryAll();
        const double least = look(false) + 1e-3 * tuning.unit;  // (of every limb: the other arm may be the one in its way)
        const V3 hung = now[end];
        const V3 from = normal(sub(hung, now[end - 1]));
        const V3 to = normal(sub(at[end], now[end - 1]));
        const auto turned = [&](double part) {
            const V3 mid = add(mul(from, 1.0 - part), mul(to, part));
            return dot(mid, mid) > 0.01 ? add(now[end - 1], mul(normal(mid), bone[end])) : hung;
        };
        double part = 0.0;
        for (double by = 0.5; by > 0.05; by *= 0.5) {
            now[end] = turned(part + by);
            carryAll();
            part += look(false) <= least ? by : 0.0;
        }
        now[end] = part > 0.0 ? turned(part) : hung;
    }
    // Kept from jumping: no joint moves off its animation faster than `speed`, nor further than its limb allows.
    for (size_t l = 0; l < limbs.size(); ++l) {
        const std::vector<int>& b = limbs[l].bones;
        const int up = parent[static_cast<size_t>(b[0])];
        const Frame root = up >= 0 ? pose[static_cast<size_t>(up)] : Frame{};
        // (A leg in jaws may move faster: it hangs from a cone that goes smoothly with the head, and the flung body does not.)
        const double quick = tuning.gripped > 0.0 && limbs[l].folds && !limbs[l].turns ? 5.0 * step : step;
        for (size_t k = 1; k < b.size(); ++k) {
            const size_t j = static_cast<size_t>(first[l]) + k;
            V3 want = sub(now[j], at[j]);
            const V3& o = offset_[j];
            const V3 last = add(mul(root.x, o.x), add(mul(root.y, o.y), mul(root.z, o.z)));
            const V3 change = sub(want, last);
            const double by = length(change);
            if (by > quick) {
                want = add(last, mul(change, quick / by));
            }
            const double far = length(want);
            const double most = tuning.farthest * reach[l];
            now[j] = add(at[j], far > most ? mul(want, most / far) : want);
        }
    }
    lengths();
    carryAll();
    report.after = look(false);
    // An arm held fast between two chests pushes them apart until there is room for it, and they stay so while it is there.
    wedged_ = false;
    if (tuning.shift > 0.0) {
        V3 apart;
        double most = 0.0;
        for (const Touch& t : worstOf) {
            if (t.pair && t.pair->other && t.depth > 0.003 * tuning.unit) {
                wedged_ = true;
                if (t.depth > most) {
                    // Straight away from the other's body: where the arm itself would go may be past it.
                    const V3 away = sub(columns[0].mid, t.pair->other->mid);
                    most = t.depth;
                    apart = mul(normal(sub(away, mul(tuning.up, dot(away, tuning.up)))), std::min(t.depth, 0.06 * tuning.unit));
                }
            }
        }
        shift_ = add(shift_, mul(apart, unclipClamp(seconds / 0.06, 0.0, 1.0)));
    }
    // Back into the pose: each bone of a limb turned by the least that points it at its next joint, all below it carried.
    std::vector<int> moved;
    const std::vector<Frame> old = pose;
    for (size_t l = 0; l < limbs.size(); ++l) {
        const std::vector<int>& b = limbs[l].bones;
        const int up = parent[static_cast<size_t>(b[0])];
        const Frame root = up >= 0 ? pose[static_cast<size_t>(up)] : Frame{};
        for (size_t k = 0; k < b.size(); ++k) {
            const size_t j = static_cast<size_t>(first[l]) + k;
            const V3 by = sub(now[j], at[j]);
            const double far = length(by);
            report.moved = std::max(report.moved, far);
            offset_[j] = far > 1e-5 * tuning.unit ? V3{dot(by, root.x), dot(by, root.y), dot(by, root.z)} : V3{};
            Frame& f = pose[static_cast<size_t>(b[k])];
            f.at = now[j];
            if (k + 1 < b.size() || turnsEnd(l)) {
                const size_t i = k + 1 < b.size() ? j : j - 1;
                const Turn turn = unclipTurn(normal(sub(at[i + 1], at[i])), normal(sub(now[i + 1], now[i])));
                f.x = turn.of(f.x);
                f.y = turn.of(f.y);
                f.z = turn.of(f.z);
            }
        }
    }
    // A free hand that lies on somebody lies flat: turned at the wrist until its fingers run along what they touch, instead
    // of standing out from a back or digging into it.
    bool laid = false;
    for (size_t l = 0; l < limbs.size() && company && !(tuning.gripped > 0.0); ++l) {
        if (!turnsEnd(l)) {
            continue;
        }
        const std::vector<int>& b = limbs[l].bones;
        const V3 wrist = now[static_cast<size_t>(first[l + 1]) - 1];
        V3 tip = wrist;
        for (const Piece& p : pieces) {
            for (const V3& e : {p.now.a, p.now.b}) {
                tip = p.limb == static_cast<int>(l) && p.own >= 0 && p.link + 1 == static_cast<int>(b.size()) && length(sub(e, wrist)) > length(sub(tip, wrist)) ? e : tip;
            }
        }
        const V3 way = sub(tip, wrist);
        const V3 middle = add(wrist, mul(way, 0.5));
        const double lies = 0.06 * tuning.unit;
        double nearest = lies;
        V3 off;
        for (const Other& o : others) {
            for (int i = 0; i < o.count; ++i) {
                const Tube& t = o.tubes[i];
                const V3 line = sub(t.b, t.a);
                const double u = unclipClamp(dot(sub(middle, t.a), line) / std::max(dot(line, line), 1e-12), 0.0, 1.0);
                const V3 from = sub(middle, add(t.a, mul(line, u)));
                const double gap = length(from) - (t.ra + (t.rb - t.ra) * u) - 0.02 * tuning.unit;
                if (gap < nearest && dot(from, from) > 1e-12) {
                    nearest = gap;
                    off = normal(from);
                }
            }
        }
        V3 want;
        if (nearest < lies && dot(way, way) > 1e-4 * tuning.unit * tuning.unit) {
            const V3 straight = normal(way);
            const V3 flat = sub(straight, mul(off, dot(straight, off)));
            if (dot(flat, flat) > 0.01) {
                const V3 axis = cross(straight, normal(flat));
                const double sine = length(axis);
                const double angle = std::min(std::asin(std::min(sine, 1.0)), 1.0) * std::min(1.0, 2.0 * (1.0 - std::max(nearest, 0.0) / lies));
                want = sine > 1e-6 ? mul(axis, angle / sine) : V3{};
                // Only as far as the fingers, curled as they are, stay out of everything.
                const auto deep = [&](double part) {
                    const double turned = length(want) * part;
                    const V3 round = turned > 1e-9 ? normal(want) : V3{0.0, 0.0, 1.0};
                    const auto about = [&](const V3& e) {
                        const V3 r = sub(e, wrist);
                        return add(wrist, add(mul(r, std::cos(turned)), add(mul(cross(round, r), std::sin(turned)), mul(round, dot(round, r) * (1.0 - std::cos(turned))))));
                    };
                    double worst = 0.5 * skin;
                    for (const Piece& p : pieces) {
                        if (p.limb != static_cast<int>(l) || p.link + 1 != static_cast<int>(b.size())) {
                            continue;
                        }
                        const Tube t{about(p.now.a), about(p.now.b), p.now.ra, p.now.rb};
                        for (const Other& o : others) {
                            for (int i = 0; i < o.count; ++i) {
                                worst = std::max(worst, contact(t, o.tubes[i]).depth);
                            }
                        }
                        for (const Piece& q : pieces) {
                            worst = q.limb != static_cast<int>(l) ? std::max(worst, contact(t, q.now).depth) : worst;
                        }
                    }
                    return worst;
                };
                const double least = deep(0.0);
                double part = 1.0;
                while (part > 0.0 && deep(part) > least + 1e-9) {
                    part -= 0.25;
                }
                want = mul(want, std::max(part, 0.0));
            }
        }
        const int up = parent[static_cast<size_t>(b[0])];
        const Frame root = up >= 0 ? pose[static_cast<size_t>(up)] : Frame{};
        V3& lay = lay_[l];
        lay = add(lay, mul(sub(V3{dot(want, root.x), dot(want, root.y), dot(want, root.z)}, lay), known ? unclipClamp(seconds / 0.12, 0.0, 1.0) : 1.0));
        const double by = length(lay);
        if (by < 1e-4) {
            lay = V3{};
            continue;
        }
        const V3 k = mul(add(mul(root.x, lay.x), add(mul(root.y, lay.y), mul(root.z, lay.z))), 1.0 / by);
        Frame& f = pose[static_cast<size_t>(b.back())];
        for (V3* v : {&f.x, &f.y, &f.z}) {
            *v = add(mul(*v, std::cos(by)), add(mul(cross(k, *v), std::sin(by)), mul(k, dot(k, *v) * (1.0 - std::cos(by)))));
        }
        laid = true;
    }
    if (report.moved > 0.0 || laid) {
        std::vector<char> named(pose.size(), 0);
        for (const Limb& limb : limbs) {
            for (const int b : limb.bones) {
                named[static_cast<size_t>(b)] = 1;
            }
        }
        std::vector<char> carried = named;
        for (size_t i = 0; i < pose.size(); ++i) {  // parents come before children
            const int up = parent[i];
            if (named[i] || up < 0 || !carried[static_cast<size_t>(up)]) {
                continue;
            }
            const Frame& from = old[static_cast<size_t>(up)];
            const Frame& to = pose[static_cast<size_t>(up)];
            const auto turned = [&](const V3& v) { return add(mul(to.x, dot(v, from.x)), add(mul(to.y, dot(v, from.y)), mul(to.z, dot(v, from.z)))); };
            pose[i].at = add(to.at, turned(sub(old[i].at, from.at)));
            pose[i].x = turned(old[i].x);
            pose[i].y = turned(old[i].y);
            pose[i].z = turned(old[i].z);
            carried[i] = 1;
        }
    }
    return report;
}

}  // namespace colony::unclip
