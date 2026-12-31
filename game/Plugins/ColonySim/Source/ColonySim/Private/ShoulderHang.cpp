#include "ColonySim/ShoulderHang.h"

#include <algorithm>
#include <cmath>

namespace colony::arm {

namespace {

constexpr double kHangDegrees = 57.29577951308232;
constexpr double kHangBent = 0.3;   // the elbow off the shoulder-hand line, as a share of the upper arm, from where its side is its own
constexpr double kHangReach = 0.998;  // the farthest the hand may be from the lowered shoulder, as a share of the arm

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
    const double over = std::clamp((out.raised - out.allowed) / rules.soft, -30.0, 30.0);
    double down = rules.soft * std::log1p(std::exp(over)) * (1.0 - rules.kept) * std::clamp(in.weight, 0.0, 1.0);
    // Far below the limit nothing at all: the rounding's tail fades out instead of ending in a step.
    down *= std::clamp((out.raised - out.allowed) / (3.0 * rules.soft) + 1.5, 0.0, 1.0);
    // A collarbone that points (nearly) straight up or down has no side to be let down to.
    if (down < 1.0e-3 || std::abs(dot(normal(bone), in.up)) > 0.995) {
        return out;
    }
    // Only as far as the hand can still be reached: a hand on a grip stays on it.
    const double most = std::max((upper + lower) * kHangReach, length(sub(in.hand, in.shoulder)));
    if (length(sub(in.hand, hangLowered(in, down))) > most) {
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
    const V3 reach = sub(in.hand, out.shoulder);
    const double span = length(reach);
    const V3 along = normal(reach);
    const V3 was = normal(sub(in.hand, in.shoulder));
    const V3 off = sub(in.elbow, in.shoulder);
    V3 side = sub(off, mul(was, dot(off, was)));
    const V3 axis = cross(was, along);
    if (length(axis) > 1.0e-9) {
        side = rotate(side, normal(axis), std::atan2(length(axis), dot(was, along)) * kHangDegrees);
    }
    // A straight arm bends to no side, and one that swings through straight would flip its elbow: down and outward then.
    const V3 outward = normal(sub(bone, mul(in.up, dot(bone, in.up))));
    const double bent = std::clamp(length(side) / (kHangBent * upper), 0.0, 1.0);
    side = add(side, mul(sub(mul(outward, 0.5), in.up), kHangBent * upper * (1.0 - bent) * (1.0 - bent)));
    V3 bend = normal(sub(side, mul(along, dot(side, along))));
    if (length(bend) < 0.5) {
        bend = normal(cross(along, in.up));
    }
    const double cosine = span > 1.0e-6 ? std::clamp((upper * upper + span * span - lower * lower) / (2.0 * upper * span), -1.0, 1.0) : 0.0;
    out.elbow = add(out.shoulder, add(mul(along, upper * cosine), mul(bend, upper * std::sqrt(1.0 - cosine * cosine))));
    return out;
}

}  // namespace colony::arm
