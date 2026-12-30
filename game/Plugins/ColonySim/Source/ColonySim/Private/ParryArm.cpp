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
constexpr double kParrySnap = 0.09;        // a press at the last moment still takes so long to come up
constexpr double kParryFoeIn = 0.07;       // the attacker's arm gives in the last moments before
constexpr double kParryFoeOut = 0.22;
constexpr double kParrySlip = 40.0;
constexpr double kParryCross = 0.3;        // how far (of its arm) the main hand may go to the other side of its shoulder
constexpr double kParryHalf = 0.55;
constexpr double kParryAhead = 0.5;        // and how far before it, it is at least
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

// The part of `v` square to the unit `way`, as a direction.
V3 parrySquareTo(const V3& v, const V3& way) { return normal(sub(v, mul(way, dot(v, way)))); }

V3 parryMix(const V3& a, const V3& b, double t) { return add(mul(a, 1.0 - t), mul(b, t)); }

// A body as round-ended tubes: the belly, the chest, neck and head, the shoulders.
struct ParryBody {
    arm::Capsule part[4];
    // How deep a weapon goes in, of all of them (0: clear), and a step for each it touches.
    double cost(const V3& from, const V3& to, double radius, double reach) const {
        double sum = 0.0;
        for (const arm::Capsule& c : part) {
            const double sunk = c.radius + radius - arm::segmentDistance(from, to, c.a, c.b);
            sum += sunk > 0.0 ? 3.0 + 40.0 * sunk / reach : 0.0;
        }
        return sum;
    }
};

ParryBody parryBody(const V3& waist, const V3& chest, const V3& head, const V3& left, const V3& right, double reach) {
    const V3 middle = mul(add(left, right), 0.5);
    const V3 crown = add(head, mul(normal(sub(head, middle)), 0.2 * reach));
    return {{{waist, chest, 0.26 * reach}, {chest, middle, 0.26 * reach}, {middle, crown, 0.2 * reach}, {left, right, 0.17 * reach}}};
}

// The turn that brings a weapon running `way`, held with the knuckles `fingers`, to another way and knuckles.
void parryTurn(const V3& way, const V3& fingers, const V3& to, const V3& knuckles, const V3& spare, ParryMove& move) {
    V3 axis;
    double degrees = 0.0;
    parryBetween(way, to, spare, axis, degrees);
    const V3 fist = parrySquareTo(rotate(fingers, axis, degrees), to);
    const double roll = std::atan2(dot(cross(fist, knuckles), to), dot(fist, knuckles)) * kParryDegrees;
    parryCompose(axis, degrees, to, roll, move.axis, move.degrees);
}

void parryEaseTo(V3& way, V3& knuckles, const V3& to, const V3& toKnuckles, double k) {
    way = normal(parryMix(way, to, k));
    knuckles = parrySquareTo(parryMix(knuckles, toKnuckles, k), way);
}

// How bent a joint looks at so many degrees: nothing while it is easy, then more and more, and far worse past what it can do.
double parryBent(double degrees, double easy, double most) {
    const double a = std::fabs(degrees);
    return 0.02 * parrySquare(std::max(0.0, a - easy)) + 6.0 * std::max(0.0, a - most);
}

// An arm from `shoulder` with its hand at `wrist`, turned as `hand`: what the best place of its elbow still looks like.
// (The same choice as arm::chooseSwivel, in few tries: this is asked for hundreds of ways to hold a weapon in one frame.)
double parryArmLooks(const ParryHands& in, const V3& shoulder, const V3& wrist, const arm::HandFrame& hand, const V3& up, const V3& forward, const V3& side, bool right) {
    const double reach = in.upper + in.lower;
    const V3 way = sub(wrist, shoulder);
    const V3 line = normal(way);
    const double span = std::clamp(length(way), std::fabs(in.upper - in.lower) + 1e-3 * reach, 0.995 * reach);
    const double along = (in.upper * in.upper + span * span - in.lower * in.lower) / (2.0 * span);
    const double off = std::sqrt(std::max(0.0, in.upper * in.upper - along * along));
    const V3 at = mul(line, along);
    const V3 end = mul(line, span);
    const V3 pole = parrySquareTo(arm::naturalPole(shoulder, wrist, up, forward, side, right), line);
    const V3 across = cross(line, pole);
    const V3 out = right ? side : mul(side, -1.0);
    static const arm::Limits limits;
    double least = 1e18;
    for (int k = -4; k <= 4; ++k) {
        static const double kCos[5] = {1.0, 0.9205, 0.6947, 0.3584, -0.0349};  // of 0, 23, 46, 69 and 92 degrees
        static const double kSin[5] = {0.0, 0.3907, 0.7193, 0.9336, 0.9994};
        const int n = k < 0 ? -k : k;
        const V3 elbow = add(at, mul(add(mul(pole, kCos[n]), mul(across, k < 0 ? -kSin[n] : kSin[n])), off));
        // An elbow up beside the own face, or in across the chest, looks broken however well the wrist is off.
        double cost = 10.0 * n + 260.0 * std::max(0.0, dot(elbow, up) / reach + 0.12) + 200.0 * std::max(0.0, -dot(elbow, out) / reach - 0.06);
        if (cost >= least) {
            continue;
        }
        const V3 hinge = arm::medialHinge(normal(elbow), normal(sub(end, elbow)), up, forward, side, right);
        const arm::ArmAngles a = arm::measureArm(V3{}, elbow, end, hand.fingers, hand.palm, hinge);
        cost += parryBent(a.wristFlex, 30.0, limits.wristFlex) + parryBent(a.wristDeviation, 15.0, limits.wristDeviation) +
                (a.hingeKnown ? parryBent(a.forearmTwist, 55.0, limits.forearmTwist) : 0.0);
        least = std::min(least, cost);
    }
    return least;
}

// What the arms and wrists make of it, and how far a hand falls short. `held`: a weapon held at `grip` running `way`; it goes
// to `to`, running `next`, turned about it by `roll`. Past `enough` it is not worth knowing by how much.
double parryStrain(const ParryHands& in, const V3& grip, const V3& way, const V3& to, const V3& next, double roll, const V3& up, const V3& forward, const V3& side, double enough) {
    const double reach = in.upper + in.lower;
    V3 axis;
    double degrees = 0.0;
    parryBetween(way, next, forward, axis, degrees);
    const auto turned = [&](const V3& v) { return rotate(rotate(v, axis, degrees), next, roll); };
    double cost = 0.0;
    for (int hand = 0; hand < (in.twoHands ? 2 : 1) && cost < enough; ++hand) {
        const bool right = (hand == 0) == in.right;
        const V3 shoulder = in.shoulder[right ? 1 : 0];
        const V3 wrist = add(to, turned(sub(hand == 0 ? in.wrist : in.offWrist, grip)));
        const arm::HandFrame frame{turned(hand == 0 ? in.fingers : in.offFingers), turned(hand == 0 ? in.palm : in.offPalm)};
        double bent = 1e18;
        for (int slip = hand == 0 ? 0 : -1; slip <= (hand == 0 ? 0 : 1); ++slip) {  // the other hand may turn about the shaft it holds
            const double by = kParrySlip * slip;
            const arm::HandFrame held = slip == 0 ? frame : arm::HandFrame{rotate(frame.fingers, next, by), rotate(frame.palm, next, by)};
            bent = std::min(bent, parryArmLooks(in, shoulder, wrist, held, up, forward, side, right) + 0.1 * std::fabs(by));
        }
        const double far = length(sub(wrist, shoulder)) / reach;
        cost += (hand == 0 ? 1.0 : 0.8) * bent + 4000.0 * parrySquare(parryOutside(far, 0.35, 0.96));
    }
    return cost;
}

// The way the defender's weapon stands across the blow: tried all round, the cheapest wins. What costs: not crossing it,
// pointing at the attacker or down, a grip the arms can't reach, the weapon in the own body, the hand under the blow; for the
// best few of those also what the wrists would have to do; and a little for being far from last frame's choice.
// From one place to another by way of an arc about `shoulder`: a hand that went straight from before the body to behind it would
// go through its own shoulder, the arm crumpled up.
V3 parrySwing(const V3& shoulder, const V3& from, const V3& to, double t, const V3& spare) {
    const V3 a = sub(from, shoulder);
    const V3 b = sub(to, shoulder);
    V3 axis;
    double degrees = 0.0;
    parryBetween(normal(a), normal(b), spare, axis, degrees);
    return add(shoulder, mul(rotate(normal(a), axis, degrees * t), length(a) + (length(b) - length(a)) * t));
}

// Where a hand with nothing in it goes: up before its own shoulder, clear of the hand with the weapon, elbow down, the fist as the forearm brings it.
ParryMove parryGuard(const ParryHands& in, const V3& up, const V3& forward, const V3& side) {
    const double reach = in.upper + in.lower;
    const bool right = !in.right;
    const V3 shoulder = in.shoulder[right ? 1 : 0];
    const V3 inward = right ? mul(side, -1.0) : side;
    const V3 to = add(shoulder, mul(add(add(mul(forward, 0.44), mul(inward, -0.16)), mul(up, -0.1)), reach));
    const arm::ArmSolve bent = arm::solveArm(shoulder, in.upper, in.lower, to, arm::naturalPole(shoulder, to, up, forward, side, right));
    const V3 fore = normal(sub(bent.wrist, bent.elbow));
    const V3 palm = arm::medialHinge(normal(sub(bent.elbow, shoulder)), fore, up, forward, side, right);
    ParryMove move;
    move.from = in.offWrist;
    move.to = bent.wrist;
    parryTurn(in.offFingers, in.offPalm, fore, parrySquareTo(palm, fore), up, move);
    return move;
}
}  // namespace

// The attacker's weapon stands across `wanted` at `touch`; its wrists may want it a little otherwise.
ParryArm::Pick ParryArm::giveWay(const ParryArmIn& in, const V3& touch, double along, const V3& wanted) const {
    const V3 ahead = mul(in.forward, -1.0);
    const V3 side = mul(in.side, -1.0);
    V3 one = cross(wanted, in.up);
    one = length(one) > 0.05 ? normal(one) : in.side;
    const V3 two = cross(wanted, one);
    const V3 way = normal(sub(in.foeTo, in.foeFrom));
    const double reach = in.foeHands.upper + in.foeHands.lower;
    const double whole = length(sub(in.foeTo, in.foeFrom));
    const ParryBody own = parryBody(in.foeWaist, in.foeChest, in.foeHead, in.foeHands.shoulder[0], in.foeHands.shoulder[1], reach);
    const ParryBody other = parryBody(in.waist, in.chest, in.head, in.shoulder[0], in.shoulder[1], in.upper + in.lower);
    Pick best;
    best.way = wanted;
    best.along = along;
    double least = 1e18;
    const auto tried = [&](const V3& next, double roll, double off) {
        const V3 grip = sub(touch, mul(next, along));
        const V3 tip = add(grip, mul(next, whole));
        double cost = 12.0 * (own.cost(grip, tip, in.foeRadius, reach) + other.cost(grip, tip, in.foeRadius, reach)) + 0.35 * off + 0.1 * std::fabs(roll) +
                      (gave_ ? 0.3 * std::acos(std::clamp(dot(next, give_.way), -1.0, 1.0)) * kParryDegrees : 0.0);
        if (cost >= least) {
            return;
        }
        cost += parryStrain(in.foeHands, in.foeFrom, way, grip, next, roll, in.up, ahead, side, least - cost);
        if (cost < least) {
            least = cost;
            best.way = next;
            best.roll = roll;
        }
    };
    for (int a = -2; a <= 2; ++a) {
        for (int b = -2; b <= 2; ++b) {
            const V3 next = normal(rotate(rotate(wanted, one, 25.0 * a), two, 25.0 * b));
            for (int roll = -2; roll <= 2; ++roll) {
                tried(next, 25.0 * roll, 25.0 * std::hypot(a, b));
            }
        }
    }
    V3 axis;
    double degrees = 0.0;
    parryBetween(way, best.way, in.forward, axis, degrees);
    best.knuckles = parrySquareTo(rotate(rotate(in.foeHands.fingers, axis, degrees), best.way, best.roll), best.way);
    return best;
}

ParryArm::Pick ParryArm::choose(const ParryArmIn& in, const V3& touch, const V3& foeWay) const {
    const double reach = in.upper + in.lower;
    const int main = in.right ? 1 : 0;
    const V3 across = in.right ? in.side : mul(in.side, -1.0);
    const ParryBody body = parryBody(in.waist, in.chest, in.head, in.shoulder[0], in.shoulder[1], reach);
    const bool knows = in.foeHands.upper > 0.0;
    const ParryBody theirs = knows ? parryBody(in.foeWaist, in.foeChest, in.foeHead, in.foeHands.shoulder[0], in.foeHands.shoulder[1], in.foeHands.upper + in.foeHands.lower) : ParryBody{};
    const double offAlong = in.twoHands ? dot(sub(in.offWrist, in.grip), in.way) : 0.0;
    const double hand = 0.12 * reach;
    constexpr int kKept = 72;
    Pick kept[kKept];
    double costs[kKept];
    int count = 0;
    constexpr int kRings = 9;
    constexpr int kRound = 24;
    for (int ring = 0; ring < kRings; ++ring) {
        const double rise = (-0.6 + 1.6 * (ring + 0.5) / kRings);  // the tip's height, as a share
        const double flat = std::sqrt(std::max(0.0, 1.0 - rise * rise));
        for (int round = 0; round < kRound; ++round) {
            const double turn = 2.0 * 3.141592653589793 * (round + 0.5 * (ring % 2)) / kRound;
            Pick one;
            one.way = add(mul(in.up, rise), add(mul(in.forward, flat * std::cos(turn)), mul(in.side, flat * std::sin(turn))));
            double least = 1e18;
            for (const double share : {0.15, 0.3, 0.45, 0.6}) {
                const double along = std::max(share * in.above, std::min(hand + in.foeRadius, in.above));
                const V3 grip = sub(touch, mul(one.way, along));
                double cost = 3.0 * parrySquare(dot(one.way, foeWay)) + 200.0 * parrySquare(std::max(0.0, std::fabs(dot(one.way, foeWay)) - 0.5)) + 1.2 * parrySquare(dot(one.way, in.forward) - 0.2) + 12.0 * parrySquare(std::max(0.0, -0.05 - dot(one.way, in.forward))) +
                              0.7 * (1.0 - rise) + 14.0 * parrySquare(std::max(0.0, 0.4 - rise)) + 0.3 * std::fabs(share - 0.4);
                // The arms.
                const V3 arm = sub(grip, in.shoulder[main]);
                cost += 1200.0 * parrySquare(std::max(0.0, length(arm) / reach - 0.88)) + 400.0 * parrySquare(std::max(0.0, 0.6 - length(arm) / reach));
                // Out before the chest and on its own side: an arm folded in tight or wrapped round the chest looks broken.
                cost += 150.0 * parrySquare(std::max(0.0, -dot(arm, across) / reach - kParryCross));
                cost += 150.0 * parrySquare(std::max(0.0, kParryAhead - dot(arm, in.forward) / reach));
                if (offAlong > 0.5 * reach) {
                    cost += 4.0 * std::fabs(along - 0.5 * offAlong) / reach;  // a staff held wide takes it between the hands, not on one
                }
                if (in.twoHands) {
                    const V3 off = sub(add(grip, mul(one.way, offAlong)), in.shoulder[1 - main]);
                    cost += 200.0 * parrySquare(parryOutside(length(off) / reach, 0.5, 0.92));
                    cost += 80.0 * parrySquare(std::max(0.0, 0.3 - dot(off, in.forward) / reach));
                }
                // Clear of the own body.
                const V3 from = sub(grip, mul(one.way, in.below));
                const V3 tip = add(grip, mul(one.way, in.above));
                cost += body.cost(from, tip, in.radius, reach) + (knows ? theirs.cost(from, tip, in.radius, reach) : 0.0);
                if (picked_) {
                    cost += 1.5 * (1.0 - dot(one.way, pick_.way)) + 1.0 * std::fabs(along - pick_.along) / reach;
                }
                if (cost < least) {
                    least = cost;
                    one.along = along;
                }
            }
            // The best few, in order.
            if (count == kKept && least >= costs[kKept - 1]) {
                continue;
            }
            int at = count < kKept ? count++ : kKept - 1;
            for (; at > 0 && costs[at - 1] > least; --at) {
                kept[at] = kept[at - 1];
                costs[at] = costs[at - 1];
            }
            kept[at] = one;
            costs[at] = least;
        }
    }
    // The fist turns about the grip to where the wrists bend least.
    Pick best = kept[0];
    double least = 1e18;
    constexpr double kLooks = 0.1;
    for (int i = 0; i < count && costs[i] < least; ++i) {
        for (const int turn : {0, -1, 1, -2, 2, -3, 3, -4, 4}) {
            Pick one = kept[i];
            one.roll = 22.5 * turn;
            double cost = costs[i] + 0.002 * std::fabs(one.roll) + (picked_ ? 0.01 * std::fabs(one.roll - pick_.roll) : 0.0);
            cost += kLooks * parryStrain(in, in.grip, in.way, sub(touch, mul(one.way, one.along)), one.way, one.roll, in.up, in.forward, in.side, (least - cost) / kLooks);
            if (cost < least) {
                least = cost;
                best = one;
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
    const V3 middle = mul(add(in.shoulder[0], in.shoulder[1]), 0.5);
    const double front = std::max(0.0, dot(sub(in.head, middle), in.forward));  // a fighter leans: ahead of its face
    const double tall = std::max(0.2 * reach, dot(sub(in.head, middle), in.up));
    const double low = std::min(-0.6 * reach, 0.6 * dot(sub(in.waist, middle), in.up));
    const double near = in.twoHands ? 0.4 : 0.3;  // across the own chest
    // Half way to the attacker if that is further: two people close together both need room for their arms.
    const V3 theirMiddle = in.foeHands.upper > 0.0 ? mul(add(in.foeHands.shoulder[0], in.foeHands.shoulder[1]), 0.5) : in.foeShoulder;
    const double nearest = std::max(front + 0.5 * reach, std::min(kParryHalf * dot(sub(theirMiddle, middle), in.forward), 0.85 * reach));
    const auto before = [&](const V3& p) {
        const V3 rel = sub(p, middle);
        return V3{std::clamp(dot(rel, in.forward), nearest, std::max(nearest, front + 0.8 * reach)),
                  std::clamp(dot(rel, in.side), (in.right ? -near : -0.5) * reach, (in.right ? 0.5 : near) * reach),
                  std::clamp(dot(rel, in.up), low, tall + 0.3 * reach)};
    };
    const auto placed = [&](const V3& at) { return add(middle, add(mul(in.forward, at.x), add(mul(in.side, at.y), mul(in.up, at.z)))); };
    double share = heldShare_;
    V3 at = heldAt_;  // they stay where they met, whatever the attacker's clip does then
    if (!met_ || !held_) {
        // The part of it that is nearest, and that its arm can swing there without growing or shrinking.
        double least = 1e18;
        const double first = foeLength > 1e-6 ? std::min(0.6, 0.22 * reach / foeLength) : 0.0;  // past its guard and its hands
        for (int i = 0; i <= 14; ++i) {
            const double part = first + (0.92 - first) * i / 14.0;
            const V3 p = add(in.foeFrom, mul(foe, part));
            const V3 to = before(p);
            const V3 q = placed(to);
            const double cost = length(sub(q, p)) + 1.0 * std::fabs(length(sub(p, in.foeShoulder)) - length(sub(q, in.foeShoulder)));
            if (cost < least) {
                least = cost;
                share = part;
                at = to;
            }
        }
    }
    held_ = met_;
    heldAt_ = at;
    heldShare_ = share;
    const V3 there = add(in.foeFrom, mul(foe, share));
    const V3 touch = placed(at);

    // The attacker's arm swings about its shoulder, and folds or stretches, so that its weapon goes through that place; it
    // bounces off a little.
    const V3 was = sub(there, in.foeShoulder);
    const V3 will = sub(touch, in.foeShoulder);
    ParryMove foeMove;
    foeMove.from = foeMove.to = in.foeShoulder;
    parryBetween(normal(was), normal(will), in.up, foeMove.axis, foeMove.degrees);
    foeMove.degrees = std::min(foeMove.degrees, 75.0);
    const V3 swung = foeMove.turn(foeWay);
    foeMove.from = there;
    foeMove.to = touch;
    const bool holds = in.foeHands.upper > 0.0 && foeLength > 1e-6;
    if (holds) {
        if (!met_ || !gave_) {
            const Pick next = giveWay(in, touch, share * foeLength, swung);
            parryEaseTo(give_.way, give_.knuckles, next.way, next.knuckles, gave_ ? std::min(1.0, dt / 0.03) : 1.0);
            gave_ = true;
        }
        parryTurn(foeWay, in.foeHands.fingers, give_.way, give_.knuckles, in.forward, foeMove);
    }
    const V3 theirFist = sub(foeMove.at(in.foeFrom), in.foeShoulder);
    const double theirs = std::max(0.95 * (holds ? in.foeHands.upper + in.foeHands.lower : reach), length(sub(in.foeFrom, in.foeShoulder)));
    if (length(theirFist) > theirs && length(sub(in.foeFrom, in.foeShoulder)) > 1e-6) {  // no further than its arm is long
        foeMove.to = sub(foeMove.to, mul(theirFist, 1.0 - theirs / length(theirFist)));
    }
    const double foeS = parryEase(foeW_);
    const double jolt = met_ ? std::exp(-jolt_ / 0.05) * std::sin(std::min(jolt_ / 0.05, 3.0)) : 0.0;
    // (Never further off than a hand's width: the defender doesn't chase a weapon its attacker takes away.)
    const V3 miss = sub(foeMove.at(there), touch);
    const V3 nowAt = add(touch, mul(miss, std::min(1.0, 0.15 * reach / std::max(1e-9, length(miss)))));
    const V3 nowWay = foeMove.turn(foeWay);
    foeMove.degrees *= foeS;
    foeMove.to = parryMix(foeMove.from, foeMove.to, foeS);

    // The defender's weapon lies against it on its own side, chosen while it comes; once they have met it stays so.
    V3 out = cross(nowWay, picked_ ? pick_.way : in.way);
    out = length(out) > 0.05 ? normal(out) : mul(in.forward, -1.0);
    if (dot(out, in.forward) > 0.0) {
        out = mul(out, -1.0);
    }
    const V3 lean = add(nowAt, mul(out, in.radius + in.foeRadius));
    // The chest turns to it: the arms are chosen from where that leaves the shoulders.
    const V3 to = sub(touch, middle);
    const double twist = std::clamp(0.45 * std::atan2(dot(to, in.side), dot(to, in.forward)) * kParryDegrees, -18.0, 18.0);
    constexpr double kBow = 4.0;
    const double sink = 0.05 * reach;
    ParryArmIn leant = in;
    const V3 spine = parryMix(in.waist, in.chest, 0.5);
    for (V3* p : {&leant.shoulder[0], &leant.shoulder[1], &leant.head, &leant.chest, &leant.waist}) {
        const double part = p == &leant.waist ? 0.0 : p == &leant.chest ? 0.7 : 1.0;
        *p = sub(add(spine, rotate(rotate(sub(*p, spine), cross(in.up, in.forward), part * kBow), cross(in.forward, in.side), part * twist)), mul(in.up, sink));
    }
    if (!met_ || !picked_) {
        Pick next = choose(leant, lean, nowWay);
        V3 axis;
        double degrees = 0.0;
        parryBetween(in.way, next.way, in.forward, axis, degrees);
        next.knuckles = parrySquareTo(rotate(rotate(in.fingers, axis, degrees), next.way, next.roll), next.way);
        if (!picked_) {
            pick_ = next;
        } else {  // (the search is coarse: ease to what it found)
            const double k = std::min(1.0, dt / 0.03);
            parryEaseTo(pick_.way, pick_.knuckles, next.way, next.knuckles, k);
            pick_.along += (next.along - pick_.along) * k;
            pick_.roll = next.roll;
        }
        picked_ = true;
    }
    const double s = parryEase(w_);
    ParryMove move;
    move.from = in.grip;
    parryTurn(in.way, in.fingers, pick_.way, pick_.knuckles, in.forward, move);
    move.degrees *= s;
    // It comes up in a small bow before the body, not through it, and is knocked back a little.
    const V3 aim = add(sub(lean, mul(pick_.way, pick_.along)), mul(in.forward, -0.12 * reach * jolt));
    const V3 own = leant.shoulder[in.right ? 1 : 0];
    move.to = add(parrySwing(own, in.grip, aim, s, in.up), mul(in.forward, 0.08 * reach * 4.0 * s * (1.0 - s)));
    foeMove.to = add(foeMove.to, mul(in.forward, 0.1 * reach * jolt * foeS));

    out_.guards = in.offFree && !in.twoHands;
    if (out_.guards) {
        ParryHands turned = in;
        turned.shoulder[0] = leant.shoulder[0];
        turned.shoulder[1] = leant.shoulder[1];
        out_.guard = parryGuard(turned, in.up, in.forward, in.side);
        out_.guard.degrees *= s;
        out_.guard.to = parrySwing(turned.shoulder[in.right ? 0 : 1], in.offWrist, out_.guard.to, s, in.up);
    }
    out_.weight = s;
    out_.weapon = move;
    out_.foe = foeMove;
    out_.foeWeight = foeS;
    out_.touch = lean;
    out_.twist = s * twist;
    out_.bow = s * kBow - 7.0 * jolt;
    out_.sink = sink * s + 0.04 * reach * jolt;
    return out_;
}

}  // namespace colony
