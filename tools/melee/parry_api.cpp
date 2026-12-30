// The drawn parry (ColonySim/ParryArm.h) and the arms' own rule (ArmPose.h) for parry.py: plain numbers in and out.
#include <algorithm>
#include <cmath>
#include "ColonySim/ParryArm.h"

using namespace colony;
using arm::V3;

namespace {
V3 at(const double* p, int i) { return {p[3 * i], p[3 * i + 1], p[3 * i + 2]}; }
void put(double* p, int i, const V3& v) {
    p[3 * i] = v.x;
    p[3 * i + 1] = v.y;
    p[3 * i + 2] = v.z;
}
}  // namespace

extern "C" {
void* parry_new() { return new ParryArm(); }

// v: grip way wrist fingers palm offWrist offFingers offPalm shoulderL shoulderR waist chest head up forward side foeFrom foeTo foeShoulder, then the
// attacker's wrist fingers palm offWrist offFingers offPalm shoulderL shoulderR waist chest head.
// n: above below radius right two upper lower foeRadius foeRight foeTwo foeUpper foeLower. out: weapon from to axis, foe from to axis, touch (7 vectors), then
// weight weaponDegrees foeDegrees twist bow sink, then the free hand: guards degrees from to axis.
void parry_step(void* self, const double* v, const double* n, double dt, double to, double since, double back, double* out) {
    ParryArmIn in;
    V3* vs[] = {&in.grip, &in.way, &in.wrist, &in.fingers, &in.palm, &in.offWrist, &in.offFingers, &in.offPalm, &in.shoulder[0], &in.shoulder[1], &in.waist, &in.chest, &in.head,
                &in.up, &in.forward, &in.side, &in.foeFrom, &in.foeTo, &in.foeShoulder, &in.foeHands.wrist, &in.foeHands.fingers, &in.foeHands.palm, &in.foeHands.offWrist, &in.foeHands.offFingers,
                &in.foeHands.offPalm, &in.foeHands.shoulder[0], &in.foeHands.shoulder[1], &in.foeWaist, &in.foeChest, &in.foeHead};
    for (int i = 0; i < 30; ++i) {
        *vs[i] = at(v, i);
    }
    in.above = n[0];
    in.below = n[1];
    in.radius = n[2];
    in.right = n[3] > 0.0;
    in.twoHands = n[4] > 0.0;
    in.upper = n[5];
    in.lower = n[6];
    in.foeRadius = n[7];
    in.foeHands.right = n[8] > 0.0;
    in.foeHands.twoHands = n[9] > 0.0;
    in.offFree = !in.twoHands;
    in.foeHands.upper = n[10];
    in.foeHands.lower = n[11];
    const ParryArmOut& o = static_cast<ParryArm*>(self)->step(in, dt, to, since, back);
    put(out, 0, o.weapon.from);
    put(out, 1, o.weapon.to);
    put(out, 2, o.weapon.axis);
    put(out, 3, o.foe.from);
    put(out, 4, o.foe.to);
    put(out, 5, o.foe.axis);
    put(out, 6, o.touch);
    const double rest[] = {o.weight, o.weapon.degrees, o.foe.degrees, o.twist, o.bow, o.sink};
    for (int i = 0; i < 6; ++i) {
        out[21 + i] = rest[i];
    }
    out[27] = o.guards ? 1.0 : 0.0;
    out[28] = o.guard.degrees;
    put(out + 29, 0, o.guard.from);
    put(out + 29, 1, o.guard.to);
    put(out + 29, 2, o.guard.axis);
}

// v: shoulder, wrist wanted, fingers, palm, up, forward, side, the clip's elbow. out: elbow wrist fingers palm, then flex,
// short, excess. `mix`: how much of the chosen elbow against the clip's. `last`: the elbow's way last frame (0: none), which
// swings on by `most` degrees at the most, as the game's arm solver lets it.
void arm_step(const double* v, double upper, double lower, int right, double mix, double* out, double* last, double most) {
    const V3 s = at(v, 0), t = at(v, 1), up = at(v, 4), f = at(v, 5), side = at(v, 6), was = at(v, 7);
    const arm::HandFrame h{at(v, 2), at(v, 3)};
    const arm::SwivelChoice c = arm::chooseSwivel(s, upper, lower, t, arm::naturalPole(s, t, up, f, side, right != 0), h, up, f, side, right != 0);
    const V3 line = arm::normal(arm::sub(t, s));
    const auto off = [&](const V3& p) { return arm::normal(arm::sub(p, arm::mul(line, arm::dot(p, line)))); };
    V3 pole = arm::normal(arm::add(arm::mul(off(arm::sub(was, s)), 1.0 - mix), arm::mul(off(c.pole), mix)));
    if (last != nullptr && arm::length(at(last, 0)) > 0.5) {
        const V3 from = off(at(last, 0));
        const double by = std::atan2(arm::dot(arm::cross(from, pole), line), arm::dot(from, pole)) * 57.29577951308232;
        pole = arm::rotate(from, line, std::clamp(by, -most, most));
    }
    if (last != nullptr) {
        put(last, 0, pole);
    }
    const arm::ArmSolve r = arm::solveArm(s, upper, lower, t, pole);
    const V3 fore = arm::normal(arm::sub(r.wrist, r.elbow));
    const V3 hinge = arm::medialHinge(arm::normal(arm::sub(r.elbow, s)), fore, up, f, side, right != 0);
    const arm::HandFrame k = arm::clampHand(fore, hinge, h);
    put(out, 0, r.elbow);
    put(out, 1, r.wrist);
    put(out, 2, k.fingers);
    put(out, 3, k.palm);
    out[12] = r.elbowFlex;
    out[13] = r.shortBy;
    out[14] = c.excess;
}
}
