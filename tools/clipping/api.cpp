// The game's own no-clipping rule (Unclip.cpp) for check.py: bodies in, poses in, poses out.
#include <cstdlib>
#include <cmath>
#include <vector>

#include "ColonySim/Unclip.h"

using namespace colony::unclip;
namespace {
struct Body {
    std::vector<int> parent;
    std::vector<Frame> rest;
    Rig rig;
    Solver solver;
    unsigned fixed = 0;
    double speed = 0.0;
};
Frame frameOf(const double* m) {  // 12 numbers: at, x, y, z
    return Frame{{m[0], m[1], m[2]}, {m[3], m[4], m[5]}, {m[6], m[7], m[8]}, {m[9], m[10], m[11]}};
}
std::vector<Tube> tubesOf(const double* t, int n) {
    std::vector<Tube> out;
    for (int i = 0; i < n; ++i, t += 8) {
        out.push_back(Tube{{t[0], t[1], t[2]}, {t[3], t[4], t[5]}, t[6], t[7]});
    }
    return out;
}
}  // namespace
extern "C" {
// limbs: rows of bone indices, -1 ends a limb, -2 ends all; loose per limb, below 0 for one that folds.
Body* uc_body(int bones, const int* parent, const double* rest, int points, const double* skin, const int* bone, const int* limbs, const double* loose) {
    Body* b = new Body;
    b->parent.assign(parent, parent + bones);
    for (int i = 0; i < bones; ++i) {
        b->rest.push_back(frameOf(rest + 12 * i));
    }
    std::vector<Skin> s;
    for (int i = 0; i < points; ++i) {
        s.push_back(Skin{{skin[3 * i], skin[3 * i + 1], skin[3 * i + 2]}, bone[i]});
    }
    std::vector<Limb> l(1);
    for (; *limbs != -2; ++limbs) {
        if (*limbs == -1) {
            l.emplace_back();
        } else {
            l.back().bones.push_back(*limbs);
        }
    }
    l.pop_back();
    for (size_t i = 0; i < l.size(); ++i) {
        l[i].loose = std::abs(loose[i]);
        l[i].folds = loose[i] < 0.0;
        l[i].turns = loose[i] > 0.0;
    }
    b->rig.build(b->parent, b->rest, measure(b->parent, b->rest, s), l);
    return b;
}
int uc_tubes(const Body* b, int* bone, int* limb, double* tubes) {
    int n = 0;
    for (const BoneTube& t : b->rig.tubes()) {
        bone[n] = t.bone;
        limb[n] = b->rig.limbOf(n);
        const double v[8] = {t.tube.a.x, t.tube.a.y, t.tube.a.z, t.tube.b.x, t.tube.b.y, t.tube.b.z, t.tube.ra, t.tube.rb};
        for (int i = 0; i < 8; ++i) {
            tubes[8 * n + i] = v[i];
        }
        ++n;
    }
    return n;
}
void uc_reset(Body* b) { b->solver.reset(); }
// limbs: one bit a limb, its end stays where it is. speed: the fastest a joint is moved (m/s), 0 for the usual.
void uc_fixed(Body* b, unsigned limbs, double speed) {
    b->fixed = limbs;
    b->speed = speed;
}
// jaws: 1 when held by some; lane: their way across, the gap, the way they open (3 each), the lips' distance.
// pose: bones x 12, changed in place. others: n x 8. floor: 1 for the ground at z 0. out: before, after, moved, tests.
void uc_step(Body* b, double* pose, const double* others, const unsigned char* trunk, int n, double share, int floor, double seconds, double* out, int jaws, const double* lane) {
    Tuning tuning;
    tuning.fixed = b->fixed;
    if (b->speed > 0.0) {
        struggle(tuning);
        if (const char* m = std::getenv("MARGIN")) {
            tuning.margin = std::atof(m);
        }
    }
    tuning.gripped = jaws ? (lane[9] > 0.0 ? 0.985 : 0.96) : 0.0;
    tuning.lane = {lane[0], lane[1], lane[2]};
    tuning.gap = {lane[3], lane[4], lane[5]};
    tuning.open = {lane[6], lane[7], lane[8]};
    tuning.lips = lane[9];
    std::vector<Frame> p;
    for (size_t i = 0; i < b->parent.size(); ++i) {
        p.push_back(frameOf(pose + 12 * i));
    }
    const std::vector<Tube> t = tubesOf(others, n);
    const std::vector<Other> o{Other{t.data(), n, share, trunk}};
    const Report r = b->solver.step(b->rig, b->parent, p, o, floor ? Floor{{}, {0, 0, 1}} : Floor{}, seconds, tuning);
    for (size_t i = 0; i < p.size(); ++i) {
        const Frame& f = p[i];
        const double v[12] = {f.at.x, f.at.y, f.at.z, f.x.x, f.x.y, f.x.z, f.y.x, f.y.y, f.y.z, f.z.x, f.z.y, f.z.z};
        for (int k = 0; k < 12; ++k) {
            pose[12 * i + static_cast<size_t>(k)] = v[k];
        }
    }
    out[0] = r.before;
    out[1] = r.after;
    out[2] = r.moved;
    out[3] = r.tests;
}
void uc_place(const Body* b, const double* pose, double* tubes) {
    std::vector<Frame> p;
    for (size_t i = 0; i < b->parent.size(); ++i) {
        p.push_back(frameOf(pose + 12 * i));
    }
    for (const Tube& t : place(b->rig.tubes(), p)) {
        const double v[8] = {t.a.x, t.a.y, t.a.z, t.b.x, t.b.y, t.b.z, t.ra, t.rb};
        for (const double x : v) {
            *tubes++ = x;
        }
    }
}
double uc_rise(const Body* b, const double* own, const double* others, int n, const double* up) {
    const std::vector<Tube> t = tubesOf(others, n);
    return seatRise(b->rig, tubesOf(own, static_cast<int>(b->rig.tubes().size())), Other{t.data(), n, 1.0, nullptr}, {up[0], up[1], up[2]}, 0.015, 0.15);
}
double uc_clip(const Body* b, const double* own, const double* others, int n, int floor, int* worst, int limbs) {
    std::vector<Tube> mine = tubesOf(own, static_cast<int>(b->rig.tubes().size()));
    for (size_t i = 0; i < mine.size() && limbs; ++i) {  // the limbs alone: the trunk out of the way
        if (b->rig.limbOf(static_cast<int>(i)) < 0) {
            mine[i] = Tube{{1e6, 0, 0}, {1e6, 0, 0}, 0, 0};
        }
    }
    const std::vector<Tube> t = tubesOf(others, n);
    return clipping(b->rig, mine, {Other{t.data(), n, 1.0, nullptr}}, floor ? Floor{{}, {0, 0, 1}} : Floor{}, Tuning{}, worst,
                    worst + 1);
}
}
