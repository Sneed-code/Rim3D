// The pair rules (ColonySim/PairFit.h) for the Python tools here: plain arrays in and out. Built by setup.sh.
#include "ColonySim/PairFit.h"

#include <algorithm>

using namespace colony;
using namespace colony::pairfit;
using arm::V3;

namespace {

constexpr int kBody = 53;  // 16 joints, size, girth, front
const V3 kUp{0.0, 0.0, 1.0};

V3 get(const double* p) { return {p[0], p[1], p[2]}; }
void put(const V3& a, double* p) {
    p[0] = a.x;
    p[1] = a.y;
    p[2] = a.z;
}

Body body(const double* p) {
    Body b;
    V3* const joints[] = {&b.pelvis, &b.chest, &b.neck, &b.head, &b.shoulder[0], &b.shoulder[1], &b.elbow[0], &b.elbow[1],
                          &b.wrist[0], &b.wrist[1], &b.knuckle[0], &b.knuckle[1], &b.hip[0], &b.hip[1], &b.knee[0], &b.knee[1]};
    for (int i = 0; i < 16; ++i) {
        *joints[i] = get(p + 3 * i);
    }
    b.size = p[48];
    b.girth = p[49];
    b.front = get(p + 50);
    return b;
}

}  // namespace

extern "C" {

void* pf_new() { return new Follow(); }

// touches: n rows of by, hand, on, side, from, to, slides. out: twice weight, wrist, fingers, palm, pole; then lean, nod, aside.
void pf_step(void* follow, const double* mine, const double* other, int me, const double* touches, int n, double time, double seconds, int loop,
             double share, double delta, double* out) {
    std::vector<Touch> list;
    for (int i = 0; i < n; ++i) {
        const double* q = touches + 7 * i;
        list.push_back({static_cast<int>(q[0]), static_cast<int>(q[1]), static_cast<Spot>(static_cast<int>(q[2])), static_cast<int>(q[3]),
                        static_cast<float>(q[4]), static_cast<float>(q[5]), q[6] > 0.5});
    }
    Follow& f = *static_cast<Follow*>(follow);
    const Fit& fit =
        f.step(body(mine), body(other), me, list, static_cast<float>(time), static_cast<float>(seconds), loop != 0, kUp, share, delta);
    for (int h = 0; h < 2; ++h) {
        double* q = out + 13 * h;
        q[0] = fit.hand[h].weight;
        put(fit.hand[h].wrist, q + 1);
        put(fit.hand[h].frame.fingers, q + 4);
        put(fit.hand[h].frame.palm, q + 7);
        put(f.pole(h), q + 10);
    }
    out[26] = fit.lean;
    out[27] = fit.nod;
    out[28] = fit.aside;
}

// in: shoulder, elbow, wrist, target, fingers, palm, forward, right. out: elbow, wrist, fingers, palm, short by.
void pf_arm2(const double* in, int right, const double* pole, double* out) {
    const V3 shoulder = get(in);
    const V3 elbow = get(in + 3);
    const V3 wrist = get(in + 6);
    const arm::ArmSolve s = arm::solveArm(shoulder, length(sub(elbow, shoulder)), length(sub(wrist, elbow)), get(in + 9), get(pole));
    const V3 fore = normal(sub(s.wrist, s.elbow));
    const V3 hinge = arm::medialHinge(normal(sub(s.elbow, shoulder)), fore, kUp, get(in + 18), get(in + 21), right != 0);
    const arm::HandFrame hand = arm::clampHand(fore, hinge, arm::HandFrame{get(in + 12), get(in + 15)});
    put(s.elbow, out);
    put(s.wrist, out + 3);
    put(hand.fingers, out + 6);
    put(hand.palm, out + 9);
    out[12] = s.shortBy;
}

// out: up to 25 touches as above; [179] how much closer they should stand. Returns how many touches.
int pf_find(const double* lead, const double* partner, int frames, double fps, int loop, double* out) {
    std::vector<Body> a;
    std::vector<Body> b;
    for (int i = 0; i < frames; ++i) {
        a.push_back(body(lead + kBody * i));
        b.push_back(body(partner + kBody * i));
    }
    const std::vector<Touch> found = findTouches(a, b, static_cast<float>(fps), loop != 0, kUp);
    out[179] = closerBy(a, b, found, static_cast<float>(fps), kUp);
    const int n = std::min(static_cast<int>(found.size()), 25);
    for (int i = 0; i < n; ++i) {
        const Touch& t = found[static_cast<size_t>(i)];
        const double row[] = {static_cast<double>(t.by), static_cast<double>(t.hand), static_cast<double>(t.on), static_cast<double>(t.side),
                              static_cast<double>(t.from), static_cast<double>(t.to), t.slides ? 1.0 : 0.0};
        std::copy(row, row + 7, out + 7 * i);
    }
    return n;
}
}
