#include "ColonySim/Bound.h"

#include <algorithm>
#include <cmath>

namespace colony::bound {

namespace {

using arm::add;
using arm::cross;
using arm::dot;
using arm::length;
using arm::mul;
using arm::normal;
using arm::sub;

constexpr double kBoundClear = 0.045;     // metres between the skin and the middle of a wrist before or behind it
constexpr double kBoundLow = 0.02;        // wrists behind the back: this far under the hip joints at the lowest, and so far up the spine at most
constexpr double kBoundHigh = 0.30;       // share of the spine
constexpr double kBoundStepsASecond = 1.5;  // short quick steps, as people take in leg irons
constexpr double kBoundCuffUp = 0.55;     // of its own width: how far up the limb from the joint a cuff sits

V3 boundMix(const V3& a, const V3& b, double t) { return add(mul(a, 1.0 - t), mul(b, t)); }
V3 boundFlat(const V3& a, const V3& n) { return sub(a, mul(n, dot(a, n))); }

// Brings two ends no further apart than `most`, each giving way by its share.
void boundLeash(V3& a, V3& b, double most, double shareA) {
    const V3 way = sub(b, a);
    const double far = length(way);
    if (far <= most || far < 1.0e-9) {
        return;
    }
    const V3 pull = mul(way, (far - most) / far);
    a = add(a, mul(pull, shareA));
    b = sub(b, mul(pull, 1.0 - shareA));
}

}  // namespace

const char* wristsName(Wrists wrists) {
    switch (wrists) {
        case Wrists::Free: return "Free";
        case Wrists::Front: return "Front";
        case Wrists::Behind: return "Behind";
        case Wrists::Spread: return "Spread";
    }
    return "Free";
}

double chainStride(double size, const Lengths& lengths) { return lengths.ankles * std::clamp(size, 0.3, 2.0); }

double chainWalkSpeed(double size, const Lengths& lengths) {
    // Each step brings the back foot as far before the front one as it was behind it.
    return chainStride(size, lengths) * 0.92 * kBoundStepsASecond / std::sqrt(std::clamp(size, 0.3, 2.0));
}

Pose solve(const pairfit::Body& body, const Feet& feet, const Holds& holds, const Rings* rings, const V3& up, double weight, const Lengths& lengths) {
    Pose out;
    weight = std::clamp(weight, 0.0, 1.0);
    const double m = body.size;
    if (weight <= 0.0 || m <= 0.0 || !holds.any()) {
        return out;
    }
    const V3 spine = normal(sub(body.neck, body.pelvis));
    const V3 right = normal(boundFlat(sub(body.shoulder[1], body.shoulder[0]), spine));
    V3 front = normal(boundFlat(boundFlat(body.front, spine), right));
    if (length(front) < 0.5) {
        front = body.front;
    }
    const Wrists held = holds.hogtied ? Wrists::Behind : holds.wrists;

    if (held == Wrists::Front || held == Wrists::Behind) {
        const double way = held == Wrists::Front ? 1.0 : -1.0;
        V3 a = body.wrist[0];
        V3 b = body.wrist[1];
        V3 middle = boundMix(a, b, 0.5);
        // The skin there, for this build.
        V3 skinAt[2];
        V3 skinOut;
        for (int s = 0; s < 2; ++s) {
            pairfit::spotOn(body, held == Wrists::Front ? pairfit::Spot::Belly : pairfit::Spot::LowerBack, s, skinAt[s], skinOut);
        }
        const double depth = dot(sub(boundMix(skinAt[0], skinAt[1], 0.5), body.pelvis), mul(front, way)) + kBoundClear * m;
        V3 from = sub(middle, body.pelvis);
        double tall = dot(from, spine);
        double side = dot(from, right);
        double ahead = dot(from, mul(front, way));
        const double back = length(sub(body.neck, body.pelvis));
        if (held == Wrists::Behind) {
            tall = std::clamp(tall, -kBoundLow * m, kBoundHigh * back);
            side = std::clamp(side, -0.05 * m, 0.05 * m);
            // The rump stands out less than a thick back does.
            ahead = std::clamp(ahead, depth, depth + 0.10 * m);
        } else if (tall < back) {
            ahead = std::max(ahead, depth);  // over the lap or hanging: never in the belly
        }
        middle = add(body.pelvis, add(add(mul(spine, tall), mul(right, side)), mul(front, way * ahead)));
        // Side by side, or as the clip crosses them, but within the chain.
        const double gap = (holds.rope || holds.hogtied ? lengths.wristsTied : lengths.wrists) * m;
        V3 apart = mul(sub(b, a), 0.5);
        const double wide = length(apart);
        const V3 level = mul(right, gap * 0.5);
        if (held == Wrists::Behind || wide < 1.0e-6) {
            apart = level;
        } else {
            apart = boundMix(mul(apart, std::min(1.0, gap * 0.5 / wide)), level, std::clamp(-dot(apart, right) / wide + 0.3, 0.0, 1.0));
            if (length(apart) < 0.06 * m * 0.5) {
                apart = mul(right, 0.03 * m);
            }
        }
        for (int s = 0; s < 2; ++s) {
            const double sign = s == 1 ? 1.0 : -1.0;
            out.wrist[s].weight = weight;
            out.wrist[s].at = add(middle, mul(apart, sign));
            // Elbows out and a little to the other side of the trunk; palms look at each other, fingers go on along the forearm.
            out.elbow[s] = normal(add(add(mul(right, sign * (held == Wrists::Front ? 0.8 : 1.0)), mul(front, held == Wrists::Front ? -0.5 : -0.75)), mul(spine, -0.35)));
            const arm::ArmSolve arm = arm::solveArm(body.shoulder[s], length(sub(body.elbow[s], body.shoulder[s])), length(sub(body.wrist[s], body.elbow[s])),
                                                    out.wrist[s].at, out.elbow[s]);
            out.wrist[s].at = arm.wrist;
            const V3 fore = normal(sub(arm.wrist, arm.elbow));
            out.hand[s].fingers = normal(add(fore, mul(spine, held == Wrists::Front ? 0.0 : -0.35)));
            const V3 palm = held == Wrists::Front ? add(mul(right, -sign), mul(front, -0.35)) : add(mul(front, -0.55), mul(right, -sign * 0.8));
            out.hand[s].palm = normal(boundFlat(palm, out.hand[s].fingers));
        }
    } else if (held == Wrists::Spread && rings != nullptr) {
        for (int s = 0; s < 2; ++s) {
            V3 ring = rings->wrist[s];
            V3 wrist = body.wrist[s];
            boundLeash(ring, wrist, lengths.ring * m, 0.0);
            const double sign = s == 1 ? 1.0 : -1.0;
            out.wrist[s].weight = weight;
            out.wrist[s].at = wrist;
            out.elbow[s] = normal(sub(body.elbow[s], boundMix(body.shoulder[s], body.wrist[s], 0.5)));
            if (length(out.elbow[s]) < 0.5) {
                out.elbow[s] = normal(add(mul(right, sign), mul(up, -1.0)));
            }
            const arm::ArmSolve arm = arm::solveArm(body.shoulder[s], length(sub(body.elbow[s], body.shoulder[s])), length(sub(body.wrist[s], body.elbow[s])),
                                                    wrist, out.elbow[s]);
            out.wrist[s].at = arm.wrist;
            // A hand in a cuff hangs: the fingers fall over its edge, the palm looks ahead.
            out.hand[s].fingers = normal(add(normal(sub(arm.wrist, arm.elbow)), add(mul(front, 0.5), mul(up, -0.15))));
            out.hand[s].palm = normal(boundFlat(add(mul(up, -1.0), mul(front, 0.4)), out.hand[s].fingers));
        }
    }

    V3 ankle[2] = {feet.ankle[0], feet.ankle[1]};
    bool feetHeld = false;
    if (held == Wrists::Spread && rings != nullptr && holds.ankles) {
        for (int s = 0; s < 2; ++s) {
            V3 ring = rings->ankle[s];
            boundLeash(ring, ankle[s], lengths.ringLow * m, 0.0);
        }
        feetHeld = true;
    } else if (holds.hogtied) {
        boundLeash(ankle[0], ankle[1], lengths.anklesTied * m, 0.5);
        V3 hands = boundMix(out.wrist[0].at, out.wrist[1].at, 0.5);
        V3 both = boundMix(ankle[0], ankle[1], 0.5);
        const V3 before = both;
        boundLeash(hands, both, lengths.hogtie * m, 0.0);
        for (V3& one : ankle) {
            one = add(one, sub(both, before));
        }
        feetHeld = true;
    } else if (holds.ankles) {
        // The foot in the air gives way, the one that stands stays where it is.
        const double lift = dot(sub(ankle[0], ankle[1]), up) / m;
        const double left = std::clamp(0.5 + lift / 0.06, 0.0, 1.0);
        feetHeld = length(sub(ankle[0], ankle[1])) > lengths.ankles * m;
        boundLeash(ankle[0], ankle[1], lengths.ankles * m, left);
    }
    for (int s = 0; s < 2 && feetHeld; ++s) {
        out.ankle[s].weight = weight;
        out.ankle[s].at = ankle[s];
        const V3 line = normal(sub(feet.ankle[s], body.hip[s]));
        V3 bend = boundFlat(sub(body.knee[s], body.hip[s]), line);
        out.knee[s] = length(bend) > 0.02 * m ? normal(bend) : front;
    }
    return out;
}

Cuff cuffOn(const V3& joint, const V3& upLimb, const V3& towards, double radius, double thick, double modelRadius) {
    Cuff cuff;
    cuff.along = normal(upLimb);
    cuff.scale = modelRadius > 0.0 ? radius / modelRadius : 1.0;
    cuff.at = add(joint, mul(cuff.along, thick * cuff.scale * kBoundCuffUp));
    cuff.out = normal(boundFlat(sub(towards, cuff.at), cuff.along));
    if (length(cuff.out) < 0.5) {
        const V3 any = std::fabs(cuff.along.z) < 0.9 ? V3{0.0, 0.0, 1.0} : V3{1.0, 0.0, 0.0};
        cuff.out = normal(boundFlat(any, cuff.along));
    }
    return cuff;
}

void linksAlong(const std::vector<V3>& line, double pitch, bool turned, std::vector<Link>& out) {
    out.clear();
    double whole = 0.0;
    for (size_t i = 1; i < line.size(); ++i) {
        whole += length(sub(line[i], line[i - 1]));
    }
    if (line.size() < 2 || pitch <= 0.0 || whole < 1.0e-9) {
        return;
    }
    const int count = std::clamp(static_cast<int>(std::lround(whole / pitch)), 1, 400);
    const double step = whole / count;
    const auto pointAt = [&](double along) {
        size_t i = 1;
        double left = along;
        while (i + 1 < line.size() && left > length(sub(line[i], line[i - 1]))) {
            left -= length(sub(line[i], line[i - 1]));
            ++i;
        }
        const double piece = length(sub(line[i], line[i - 1]));
        return piece > 1.0e-9 ? boundMix(line[i - 1], line[i], std::clamp(left / piece, 0.0, 1.0)) : line[i];
    };
    const V3 first = normal(sub(line[1], line[0]));
    V3 flat = normal(boundFlat(std::fabs(first.z) < 0.9 ? V3{0.0, 0.0, 1.0} : V3{1.0, 0.0, 0.0}, first));
    for (int i = 0; i < count; ++i) {
        const V3 a = pointAt(step * i);
        const V3 b = pointAt(step * (i + 1));
        Link link;
        link.at = boundMix(a, b, 0.5);
        link.along = normal(sub(b, a));
        if (length(link.along) < 0.5) {
            link.along = first;
        }
        const V3 on = normal(boundFlat(flat, link.along));
        flat = length(on) > 0.5 ? on : flat;
        link.flat = turned && i % 2 == 1 ? normal(cross(link.along, flat)) : flat;
        out.push_back(link);
    }
}

WireRopeRules chainRope() {
    WireRopeRules rules;
    rules.radiusM = 0.011f;
    rules.kgPerM = 0.9f;
    rules.airDamp = 0.6f;
    rules.bendDamp = 0.0f;
    rules.gripGround = 0.35f;
    return rules;
}

void sagLine(const V3& a, const V3& b, double length_, const V3& up, int pieces, std::vector<V3>& out) {
    out.clear();
    const double far = length(sub(b, a));
    pieces = std::max(1, pieces);
    // A shallow arc this much longer than its chord hangs by sqrt(3/8 chord x more); a slack one by half of what is left over.
    const double more = std::max(0.0, length_ - far);
    const double sag = std::min(std::sqrt(0.375 * far * more), 0.5 * length_) + (far < 0.5 * length_ ? 0.25 * (length_ - 2.0 * far) : 0.0);
    for (int i = 0; i <= pieces; ++i) {
        const double t = static_cast<double>(i) / pieces;
        out.push_back(sub(boundMix(a, b, t), mul(up, 4.0 * t * (1.0 - t) * sag)));
    }
}

}  // namespace colony::bound
