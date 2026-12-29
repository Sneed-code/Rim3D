#include "ColonySim/ParryArm.h"

#include <algorithm>
#include <cmath>

namespace colony {

using arm::add;
using arm::cross;
using arm::dot;
using arm::length;
using arm::mul;
using arm::normal;
using arm::rotate;
using arm::sub;
using arm::V3;

namespace {

constexpr double kParryStep = 1.0 / 30.0;  // a sim step, seconds
constexpr double kParryHold = 0.09;        // both weapons stay on one another so long
constexpr double kParrySnap = 0.085;        // a press at the last moment still takes so long to come up
constexpr double kParryFoeIn = 0.07;       // the attacker's arm gives in the last moments before
constexpr double kParryFoeOut = 0.22;
constexpr double kParryDegrees = 57.29577951308232;

double parryEase(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

double parrySquare(double v) { return v * v; }

// How far `v` is outside lo..hi.
double parryOutside(double v, double lo, double hi) { return v < lo ? lo - v : v > hi ? v - hi : 0.0; }

// The shortest turn of one direction into another.
void parryBetween(const V3& a, const V3& b, const V3& spare, V3& axis, double& degrees) {
    const V3 c = cross(a, b);
    const double s = length(c);
    const double d = dot(a, b);
    axis = s > 1e-6 ? mul(c, 1.0 / s) : spare;
    degrees = std::atan2(s, d) * kParryDegrees;
}

// One turn after another, as one.
void parryCompose(const V3& first, double firstDegrees, const V3& then, double thenDegrees, V3& axis, double& degrees) {
    const double a = 0.5 * firstDegrees / kParryDegrees;
    const double b = 0.5 * thenDegrees / kParryDegrees;
    const V3 p = mul(first, std::sin(a));
    const V3 q = mul(then, std::sin(b));
    double w = std::cos(a) * std::cos(b) - dot(q, p);
    V3 v = add(add(mul(p, std::cos(b)), mul(q, std::cos(a))), cross(q, p));
    if (w < 0.0) {
        w = -w;
        v = mul(v, -1.0);
    }
    const double s = length(v);
    axis = s > 1e-9 ? mul(v, 1.0 / s) : V3{0.0, 0.0, 1.0};
    degrees = 2.0 * std::atan2(s, w) * kParryDegrees;
}

V3 parryMix(const V3& a, const V3& b, double t) { return add(mul(a, 1.0 - t), mul(b, t)); }

}  // namespace

// The way the defender's weapon stands across the blow: tried all round, the cheapest wins. What costs: not crossing it,
// pointing at the attacker or down, a grip the arms can't reach, a wrist bent too far, the weapon in the own body, the hand
// under the blow; and a little for being far from the animation, or from last frame's choice (it doesn't hop about).
ParryArm::Pick ParryArm::choose(const ParryArmIn& in, const V3& touch, const V3& foeWay) const {
    const double reach = in.upper + in.lower;
    const int main = in.right ? 1 : 0;
    const V3 across = in.right ? in.side : mul(in.side, -1.0);
    const arm::Capsule body[2] = {{in.waist, in.chest, 0.26 * reach}, {in.chest, add(in.head, mul(in.up, 0.12 * reach)), 0.19 * reach}};
    const double offAlong = in.twoHands ? dot(sub(in.offGrip, in.grip), in.way) : 0.0;
    const double hand = 0.12 * reach;
    Pick best;
    double least = 1e18;
    constexpr int kRings = 9;
    constexpr int kRound = 24;
    for (int ring = 0; ring < kRings; ++ring) {
        const double rise = (-0.6 + 1.6 * (ring + 0.5) / kRings);  // the tip's height, as a share
        const double flat = std::sqrt(std::max(0.0, 1.0 - rise * rise));
        for (int round = 0; round < kRound; ++round) {
            const double turn = 2.0 * 3.141592653589793 * (round + 0.5 * (ring % 2)) / kRound;
            const V3 way = add(mul(in.up, rise), add(mul(in.forward, flat * std::cos(turn)), mul(in.side, flat * std::sin(turn))));
            for (const double share : {0.3, 0.45, 0.6}) {
                const double along = std::max(share * in.above, std::min(hand + in.foeRadius, in.above));
                const V3 grip = sub(touch, mul(way, along));
                double cost = 3.0 * parrySquare(dot(way, foeWay)) + 1.2 * parrySquare(dot(way, in.forward) - 0.2) +
                              0.35 * (1.0 - rise) + 0.3 * std::fabs(share - 0.4);
                // The arms.
                const V3 arm = sub(grip, in.shoulder[main]);
                cost += 200.0 * parrySquare(parryOutside(length(arm) / reach, 0.42, 0.88));
                cost += 14.0 * parrySquare(std::max(0.0, -dot(arm, across) / reach - 0.45));  // not far across the chest
                cost += 20.0 * parrySquare(std::max(0.0, 0.18 - dot(sub(grip, in.chest), in.forward) / reach));
                if (in.twoHands) {
                    const V3 off = sub(add(grip, mul(way, offAlong)), in.shoulder[1 - main]);
                    cost += 200.0 * parrySquare(parryOutside(length(off) / reach, 0.3, 0.92));
                    cost += 20.0 * parrySquare(std::max(0.0, 0.12 - dot(off, in.forward) / reach));
                }
                const V3 pole = arm::naturalPole(in.shoulder[main], grip, in.up, in.forward, in.side, in.right);
                const arm::ArmSolve solved = arm::solveArm(in.shoulder[main], in.upper, in.lower, grip, pole);
                const double wrist = dot(normal(sub(solved.wrist, solved.elbow)), way);  // a hilt stands up out of a fist
                cost += 5.0 * parrySquare(parryOutside(wrist, -0.35, 0.72));
                // Clear of the own body.
                const V3 from = sub(grip, mul(way, in.below));
                const V3 tip = add(grip, mul(way, in.above));
                for (const arm::Capsule& c : body) {
                    const double sunk = c.radius + in.radius - arm::segmentDistance(from, tip, c.a, c.b);
                    cost += sunk > 0.0 ? 3.0 + 40.0 * sunk / reach : 0.0;
                }
                cost += 0.35 * (1.0 - dot(way, in.way));
                if (picked_) {
                    cost += 6.0 * (1.0 - dot(way, pick_.way)) + 2.0 * std::fabs(along - pick_.along) / reach;
                }
                if (cost < least) {
                    least = cost;
                    best.way = way;
                    best.along = along;
                }
            }
        }
    }
    return best;
}

const ParryArmOut& ParryArm::step(const ParryArmIn& in, double dt, double stepsTo, double stepsSince, double back) {
    const double reach = std::max(1e-6, in.upper + in.lower);
    const bool coming = stepsTo >= 0.0;
    const bool touching = stepsSince >= 0.0 && stepsSince * kParryStep < kParryHold;
    if (!coming && !touching && w_ <= 0.0) {
        reset();
        return out_;
    }
    if (touching && !met_) {
        met_ = true;
        jolt_ = 0.0;
    } else if (!touching && coming && met_) {
        met_ = false;  // the next one already
        jolt_ = 0.0;
    }
    if (met_) {
        jolt_ += dt;
    }
    // Up in time for the meeting, both hold, then back into the animation.
    if (touching) {
        w_ = std::min(1.0, w_ + dt / kParrySnap);
        foeW_ = std::min(1.0, foeW_ + dt / (0.5 * kParrySnap));
    } else if (coming) {
        const double left = std::max(stepsTo * kParryStep, 0.0);
        w_ = std::min(1.0, w_ + std::min((1.0 - w_) * dt / std::max(left, dt), dt / kParrySnap));
        foeW_ = left <= kParryFoeIn ? std::min(1.0, foeW_ + dt / kParryFoeIn) : std::max(0.0, foeW_ - dt / kParryFoeOut);
    } else if (met_ && w_ < 1.0 && jolt_ < kParrySnap + kParryHold) {
        w_ = std::min(1.0, w_ + dt / kParrySnap);
    } else {
        w_ = std::max(0.0, w_ - dt / std::max(kParryStep, back * kParryStep));
        foeW_ = std::max(0.0, foeW_ - dt / kParryFoeOut);
    }
    if (w_ <= 0.0) {
        reset();
        return out_;
    }

    // Where they meet: the near part of the attacker's weapon, brought to where the defender's arms are strong, before its
    // chest or face.
    const V3 foe = sub(in.foeTo, in.foeFrom);
    const double foeLength = length(foe);
    const V3 foeWay = foeLength > 1e-6 ? mul(foe, 1.0 / foeLength) : mul(in.forward, -1.0);
    const V3 strong = add(in.chest, mul(in.forward, 0.62 * reach));
    const double share = foeLength > 1e-6 ? std::clamp(dot(sub(strong, in.foeFrom), foeWay) / foeLength, 0.4, 0.9) : 0.0;
    const V3 there = add(in.foeFrom, mul(foe, share));
    const V3 rel = sub(there, in.chest);
    const double tall = std::max(0.2 * reach, dot(sub(in.head, in.chest), in.up));
    const V3 touch = add(in.chest, add(mul(in.forward, std::clamp(dot(rel, in.forward), 0.52 * reach, 0.8 * reach)),
                                       add(mul(in.side, std::clamp(dot(rel, in.side), (in.right ? -0.3 : -0.42) * reach, (in.right ? 0.42 : 0.3) * reach)),
                                           mul(in.up, std::clamp(dot(rel, in.up), -0.45 * reach, tall + 0.35 * reach)))));

    // The attacker's arm swings about its shoulder so that its weapon goes through that place; it bounces off a little.
    const V3 was = sub(there, in.foeShoulder);
    const V3 will = sub(touch, in.foeShoulder);
    ParryMove foeMove;
    foeMove.from = foeMove.to = in.foeShoulder;
    parryBetween(normal(was), normal(will), in.up, foeMove.axis, foeMove.degrees);
    foeMove.degrees = std::min(foeMove.degrees, 55.0);
    const double foeS = parryEase(foeW_);
    const double jolt = met_ ? std::exp(-jolt_ / 0.05) * std::sin(std::min(jolt_ / 0.05, 3.0)) : 0.0;
    const V3 nowAt = foeMove.at(there);
    const V3 nowWay = foeMove.turn(foeWay);
    ParryMove foeFull = foeMove;
    foeMove.degrees *= foeS;

    // The defender's weapon lies against it on its own side, chosen while it comes; once they have met it stays so.
    V3 out = cross(nowWay, picked_ ? pick_.way : in.way);
    out = length(out) > 0.05 ? normal(out) : mul(in.forward, -1.0);
    if (dot(out, in.forward) > 0.0) {
        out = mul(out, -1.0);
    }
    const V3 lean = add(nowAt, mul(out, in.radius + in.foeRadius));
    if (!met_ || !picked_) {
        const Pick next = choose(in, lean, nowWay);
        if (!picked_) {
            pick_ = next;
        } else {  // (the search is coarse: ease to what it found)
            const double k = std::min(1.0, dt / 0.05);
            pick_.way = normal(parryMix(pick_.way, next.way, k));
            pick_.along += (next.along - pick_.along) * k;
        }
        // The fist turns about the grip to where the wrist bends least.
        const V3 grip = sub(lean, mul(pick_.way, pick_.along));
        const int main = in.right ? 1 : 0;
        const V3 pole = arm::naturalPole(in.shoulder[main], grip, in.up, in.forward, in.side, in.right);
        V3 axis;
        double degrees = 0.0;
        parryBetween(in.way, pick_.way, in.forward, axis, degrees);
        double least = 1e18;
        double roll = 0.0;
        for (int i = -8; i <= 8; ++i) {
            const double r = 15.0 * i;
            const arm::HandFrame h{rotate(rotate(in.fingers, axis, degrees), pick_.way, r), rotate(rotate(in.palm, axis, degrees), pick_.way, r)};
            const arm::SwivelChoice c = arm::chooseSwivel(in.shoulder[main], in.upper, in.lower, grip, pole, h, in.up, in.forward, in.side, in.right);
            const double cost = c.excess + 0.15 * std::fabs(c.swivel) + 0.1 * std::fabs(r) + (picked_ ? 0.4 * std::fabs(r - pick_.roll) : 0.0);
            if (cost < least) {
                least = cost;
                roll = r;
            }
        }
        pick_.roll = picked_ ? pick_.roll + (roll - pick_.roll) * std::min(1.0, dt / 0.05) : roll;
        picked_ = true;
    }
    const double s = parryEase(w_);
    ParryMove move;
    move.from = in.grip;
    V3 axis;
    double degrees = 0.0;
    parryBetween(in.way, pick_.way, in.forward, axis, degrees);
    parryCompose(axis, degrees, pick_.way, pick_.roll, move.axis, move.degrees);
    ParryMove full = move;
    move.degrees *= s;
    // It comes up in a small bow before the body, not through it, and is knocked back a little.
    const V3 aim = add(sub(lean, mul(pick_.way, pick_.along)), mul(in.forward, -0.12 * reach * jolt));
    move.to = add(parryMix(in.grip, aim, s), mul(in.forward, 0.1 * reach * 4.0 * s * (1.0 - s)));
    full.to = aim;
    foeMove.degrees += foeMove.degrees > 0.0 ? 6.0 * jolt * foeS : 0.0;
    foeFull.degrees += foeFull.degrees > 0.0 ? 6.0 * jolt : 0.0;

    const V3 to = sub(touch, in.chest);
    out_.weight = s;
    out_.weapon = move;
    out_.foe = foeMove;
    out_.weaponFull = full;
    out_.foeFull = foeFull;
    out_.foeWeight = foeS;
    out_.touch = lean;
    out_.twist = s * std::clamp(0.45 * std::atan2(dot(to, in.side), dot(to, in.forward)) * kParryDegrees, -18.0, 18.0);
    out_.bow = s * 4.0 - 7.0 * jolt;
    out_.sink = 0.05 * reach * s + 0.04 * reach * jolt;
    return out_;
}

}  // namespace colony
