#include "ColonySim/ShoulderHang.h"

#include <algorithm>
#include <cmath>

namespace colony::arm {

namespace {

constexpr double kHangDegrees = 57.29577951308232;
constexpr double kHangBent = 0.3;   // the elbow off the shoulder-hand line, as a share of the upper arm, from where its side is its own
constexpr double kHangReach = 0.998;  // the farthest the hand may be from the lowered shoulder, as a share of the arm
constexpr double kHangFree = 0.80;  // an arm this straight (shoulder to hand, as a share of its length) begins to count as just hanging
constexpr double kHangLoose = 0.93;  // and this straight does
constexpr double kHangSide = 0.75;  // as does one whose hand is this straight below the shoulder (cosine), from
constexpr double kHangDown = 0.92;  // to here

// How much of what is past a limit is taken away, `past` in degrees: rounded, so that nothing stops dead at it, and far
// before the limit nothing at all: the rounding's tail fades out instead of ending in a step.
double hangTaken(double past, const HangRules& rules) {
    const double rounded = rules.soft * std::log1p(std::exp(std::clamp(past / rules.soft, -30.0, 30.0)));
    return rounded * (1.0 - rules.kept) * std::clamp(past / (3.0 * rules.soft) + 1.5, 0.0, 1.0);
}

// The shoulder with its collarbone let down by so many degrees, straight down along the chest.
V3 hangLowered(const HangInput& in, double degrees) {
    const V3 bone = sub(in.shoulder, in.clavicle);
    const V3 flat = normal(sub(bone, mul(in.up, dot(bone, in.up))));
    const double to = (hangRise(bone, in.up) - degrees) / kHangDegrees;
    const double size = length(bone);
    return add(in.clavicle, add(mul(flat, size * std::cos(to)), mul(in.up, size * std::sin(to))));
}

}  // namespace

double hangRise(const V3& way, const V3& up) { return std::asin(std::clamp(dot(normal(way), up), -1.0, 1.0)) * kHangDegrees; }

HangResult letShoulderHang(const HangInput& in, const HangRules& rules) {
    HangResult out;
    out.shoulder = in.shoulder;
    out.elbow = in.elbow;
    out.hand = in.hand;
    const V3 bone = sub(in.shoulder, in.clavicle);
    const double upper = length(sub(in.elbow, in.shoulder));
    const double lower = length(sub(in.hand, in.elbow));
    if (length(bone) < 1.0e-6 || upper < 1.0e-6 || lower < 1.0e-6) {
        return out;
    }
    const double arm = hangRise(sub(in.elbow, in.shoulder), in.up) + 90.0;
    const double share = std::clamp((arm - rules.low) / (rules.high - rules.low), 0.0, 1.0);
    out.raised = hangRise(bone, in.up) - in.rest;
    out.allowed = rules.free + (rules.full - rules.free) * share;
    double down = (hangTaken(out.raised - out.allowed, rules) - hangTaken(rules.sunk - out.raised, rules)) * std::clamp(in.weight, 0.0, 1.0);
    // A collarbone that points (nearly) straight up or down has no side to be let down to.
    if (std::abs(down) < 1.0e-3 || std::abs(dot(normal(bone), in.up)) > 0.995) {
        return out;
    }
    // Only as far as the hand can still be reached: a hand on a grip stays on it.
    const double most = std::max((upper + lower) * kHangReach, length(sub(in.hand, in.shoulder)));
    if (down > 0.0 && length(sub(in.hand, hangLowered(in, down))) > most) {
        double good = 0.0;
        double bad = down;
        for (int i = 0; i < 24; ++i) {
            const double mid = 0.5 * (good + bad);
            (length(sub(in.hand, hangLowered(in, mid))) > most ? bad : good) = mid;
        }
        down = good;
    }
    out.lowered = down;
    out.shoulder = hangLowered(in, down);
    // The elbow bends to the side it bent to: its way off the old line from shoulder to hand, carried over to the new one.
    // A lifted shoulder takes an arm along that just hangs at the side (a few cm): its hand held back, the elbow would stick
    // out. A bent arm's hand is at something and stays.
    if (down < 0.0) {
        const V3 hangs = sub(in.hand, in.shoulder);
        const double straight = std::clamp((length(hangs) / (upper + lower) - kHangFree) / (kHangLoose - kHangFree), 0.0, 1.0);
        const double below = std::clamp((-dot(normal(hangs), in.up) - kHangSide) / (kHangDown - kHangSide), 0.0, 1.0);
        const double along = straight * straight * (3.0 - 2.0 * straight) * below * below * (3.0 - 2.0 * below);
        out.hand = add(in.hand, mul(sub(out.shoulder, in.shoulder), along));
    }
    const V3 to = sub(out.hand, out.shoulder);
    if (length(to) > most) {
        out.hand = add(out.shoulder, mul(normal(to), most));
    }
    const V3 reach = sub(out.hand, out.shoulder);
    const double span = length(reach);
    const V3 line = normal(reach);
    const V3 was = normal(sub(in.hand, in.shoulder));
    const V3 off = sub(in.elbow, in.shoulder);
    V3 side = sub(off, mul(was, dot(off, was)));
    const V3 axis = cross(was, line);
    if (length(axis) > 1.0e-9) {
        side = rotate(side, normal(axis), std::atan2(length(axis), dot(was, line)) * kHangDegrees);
    }
    // A straight arm bends to no side, and one that swings through straight would flip its elbow: down and outward then.
    const V3 outward = normal(sub(bone, mul(in.up, dot(bone, in.up))));
    const double bent = std::clamp(length(side) / (kHangBent * upper), 0.0, 1.0);
    side = add(side, mul(sub(mul(outward, 0.5), in.up), kHangBent * upper * (1.0 - bent) * (1.0 - bent)));
    V3 bend = normal(sub(side, mul(line, dot(side, line))));
    if (length(bend) < 0.5) {
        bend = normal(cross(line, in.up));
    }
    const double cosine = span > 1.0e-6 ? std::clamp((upper * upper + span * span - lower * lower) / (2.0 * upper * span), -1.0, 1.0) : 0.0;
    out.elbow = add(out.shoulder, add(mul(line, upper * cosine), mul(bend, upper * std::sqrt(1.0 - cosine * cosine))));
    return out;
}

}  // namespace colony::arm
