#include "ColonySim/HandHolds.h"

#include <algorithm>
#include <cmath>

namespace colony::holds {

namespace {

using arm::add;
using arm::cross;
using arm::dot;
using arm::length;
using arm::mul;
using arm::sub;

V3 holdUnit(const V3& v, const V3& otherwise) {
    const double l = length(v);
    return l > 1e-6 ? mul(v, 1.0 / l) : otherwise;
}

V3 holdMix(const V3& a, const V3& b, double t) {
    const V3 m = add(mul(a, 1.0 - t), mul(b, t));
    return holdUnit(m, b);
}

// Of `v`, what lies square to `along`.
V3 holdSquare(const V3& v, const V3& along, const V3& otherwise) {
    const V3 s = sub(v, mul(along, dot(v, along)));
    if (length(s) > 1e-4) {
        return holdUnit(s, otherwise);
    }
    return holdUnit(sub(otherwise, mul(along, dot(otherwise, along))), V3{0.0, 0.0, 1.0});
}

V3 holdFlat(const V3& v, const V3& up, const V3& otherwise) { return holdSquare(v, up, otherwise); }

// A round thing of this radius moved from `at` out of the fingers, which close as far as they were filmed to: to where it lies among them.
V3 holdAmong(const V3& at, const Hand& hand, double radius) {
    const auto on = [](const V3& a, const V3& b) { return add(b, mul(sub(b, a), 0.9)); };  // a finger goes on past its last joint
    const V3 middle3 = add(hand.middle2, sub(hand.index3, hand.index2));
    const V3 ring1 = mul(add(hand.middle1, hand.pinky1), 0.5);
    const V3 ring2 = add(ring1, sub(hand.middle2, hand.middle1));
    const V3 ring3 = add(ring2, sub(hand.index3, hand.index2));
    const V3 bones[][2] = {{hand.wrist, hand.index1}, {hand.wrist, hand.middle1}, {hand.wrist, ring1}, {hand.index1, hand.index2}, {hand.index2, hand.index3}, {hand.index3, on(hand.index2, hand.index3)},
        {hand.middle1, hand.middle2}, {hand.middle2, middle3}, {middle3, on(hand.middle2, middle3)}, {ring1, ring2}, {ring2, ring3}, {ring3, on(ring2, ring3)}};
    const double clear = radius + 0.85 * hand.size;
    V3 p = at;
    for (int turn = 0; turn < 40; ++turn) {
        V3 push{0.0, 0.0, 0.0};
        for (const auto& bone : bones) {
            const V3 along = sub(bone[1], bone[0]);
            const double t = std::clamp(dot(sub(p, bone[0]), along) / std::max(1e-6, dot(along, along)), 0.0, 1.0);
            const V3 off = sub(p, add(bone[0], mul(along, t)));
            const double away = length(off);
            if (away < clear && away > 1e-4) {
                push = add(push, mul(off, 0.35 * (clear - away) / away));
            }
        }
        p = add(p, push);
    }
    return p;
}

}  // namespace

Hold holdFrom(const std::string& name) {
    if (name == "pinch") return Hold::Pinch;
    if (name == "pipe") return Hold::Pipe;
    if (name == "bottle") return Hold::Bottle;
    if (name == "cup") return Hold::Cup;
    if (name == "needle") return Hold::Needle;
    if (name == "straw") return Hold::Straw;
    if (name == "pill") return Hold::Pill;
    if (name == "hose") return Hold::Hose;
    if (name == "upright") return Hold::Upright;
    if (name == "tray") return Hold::Tray;
    if (name == "grip") return Hold::Fist;
    if (name == "hang") return Hold::Hang;
    if (name == "flute") return Hold::Flute;
    if (name == "palm") return Hold::Palm;
    if (name == "staff") return Hold::Staff;
    if (name == "between") return Hold::Between;
    if (name == "sheet") return Hold::Sheet;
    if (name == "head") return Hold::Head;
    if (name == "shoulders") return Hold::Shoulders;
    return Hold::None;
}

Goal goalFrom(const std::string& name) {
    if (name == "nose") return Goal::Nose;
    if (name == "arm") return Goal::Arm;
    return Goal::Lips;
}

V3 Placed::point(const V3& local) const {
    // y = z x x in right-handed axes; in Unreal's left-handed ones the same formula gives its y too, as all the axes are given in them.
    const V3 y = cross(z, x);
    return add(at, add(mul(x, local.x), add(mul(y, local.y), mul(z, local.z))));
}

Placed place(Hold hold, const Hand& hand, const Face& face, double thick, double near) {
    const double w = std::clamp(near, 0.0, 1.0);
    const V3 up = holdUnit(face.up, V3{0.0, 0.0, 1.0});
    const V3 ahead = holdUnit(face.ahead, V3{1.0, 0.0, 0.0});
    const V3 thumbSide = holdUnit(sub(hand.index1, hand.pinky1), up);
    const V3 fingers = holdSquare(sub(hand.middle1, hand.wrist), thumbSide, ahead);
    const V3 palm = mul(holdUnit(cross(fingers, thumbSide), up), hand.right ? 1.0 : -1.0);
    const V3 knuckles = mul(add(hand.index1, hand.pinky1), 0.5);
    // In the closed hand: as far under the knuckles as the thing is thick.
    const V3 fist = add(knuckles, add(mul(palm, 1.2 * hand.size + thick), mul(fingers, 0.5 * hand.size)));
    Placed out;
    switch (hold) {
        case Hold::Pinch: {
            // Between the index and the middle finger, past the middle joints; the lit end out of the back of the hand.
            const V3 a = mul(add(hand.index2, hand.middle2), 0.5);
            out.at = add(a, mul(holdUnit(sub(add(hand.index2, hand.middle2), add(hand.index1, hand.middle1)), fingers), 0.8 * hand.size));
            const V3 rest = holdUnit(add(mul(palm, -1.0), add(mul(thumbSide, 0.35), mul(up, 0.25))), ahead);
            out.x = holdMix(rest, holdUnit(add(ahead, mul(up, -0.18)), ahead), w);
            out.z = holdSquare(up, out.x, thumbSide);
            break;
        }
        case Hold::Pipe: {
            // The bowl among the fingers, always upright; the stem back toward the face. Its middle is 1.8 cm before the model's origin.
            const V3 bowl = holdAmong(add(knuckles, add(mul(palm, 0.9 * hand.size + thick), mul(fingers, 1.5 * hand.size))), hand, thick);
            const V3 away = holdFlat(sub(bowl, face.goal), up, ahead);
            out.x = holdFlat(holdMix(away, holdFlat(ahead, up, away), w), up, away);
            out.z = up;
            out.at = sub(bowl, mul(out.x, 1.8));
            break;
        }
        case Hold::Bottle: {
            // Its neck out of the fist at the thumb, no flatter than it may be without spilling; at the lips its bottom goes up.
            out.at = fist;
            const V3 rest = holdUnit(add(mul(holdUnit(add(thumbSide, mul(fingers, 0.27)), up), dot(thumbSide, up) > -0.2 ? 0.6 : 0.15), up), up);
            out.x = holdMix(rest, holdUnit(add(mul(ahead, -1.0), mul(up, -0.30)), up), w);
            out.z = holdSquare(fingers, out.x, ahead);
            break;
        }
        case Hold::Cup: {
            // Level, until it is tipped at the lips. Its z toward the face, where it is drunk from.
            out.at = fist;
            const V3 back = mul(holdFlat(w > 0.0 ? ahead : sub(fist, face.goal), up, ahead), -1.0);
            const double tip = 0.75 * w * w * w;
            out.x = holdUnit(add(mul(up, std::cos(tip)), mul(back, std::sin(tip))), up);
            out.z = holdSquare(back, out.x, back);
            break;
        }
        case Hold::Needle: {
            // It points on from the fingers, as a pen does, and its back end lies clear under the palm.
            out.at = add(mul(add(hand.index2, hand.middle2), 0.5), mul(palm, 2.2 * hand.size + thick));
            const V3 away = holdMix(mul(fingers, -1.0), holdMix(holdUnit(sub(out.at, face.goal), thumbSide), ahead, 0.15), w);
            out.x = holdUnit(add(away, mul(palm, 0.35)), away);
            out.z = holdSquare(palm, out.x, up);  // its two finger rests across the hand, not through it
            break;
        }
        case Hold::Straw: {
            out.at = mul(add(hand.index3, hand.thumb3), 0.5);
            const V3 rest = holdUnit(add(fingers, mul(up, 0.3)), up);
            out.x = holdMix(rest, holdUnit(add(up, mul(ahead, -0.45)), up), w);
            out.z = holdSquare(ahead, out.x, fingers);
            break;
        }
        case Hold::Hose: {
            // As a pipe's stem, but the hose hangs on below.
            out.at = fist;
            out.x = holdMix(holdUnit(add(thumbSide, mul(up, 0.4)), up), holdUnit(add(mul(ahead, -1.0), mul(up, 0.45)), up), w);
            out.z = holdSquare(ahead, out.x, fingers);
            break;
        }
        case Hold::Upright: {
            // Out of the top of the fist: a lighter, straight up where it burns.
            out.at = fist;
            out.x = holdMix(holdUnit(add(thumbSide, mul(up, 0.3)), up), up, 0.75 * w);
            out.z = holdSquare(palm, out.x, ahead);
            break;
        }
        case Hold::Tray: {
            // Level, by its edge, reaching on from the fingers: here `thick` is how far its middle is from that edge.
            out.x = holdFlat(add(fingers, mul(ahead, 0.3)), up, ahead);
            out.z = up;
            out.at = add(mul(add(hand.index3, hand.thumb3), 0.5), mul(out.x, thick));
            break;
        }
        case Hold::Fist:
        case Hold::Hang:
        case Hold::Palm:
        case Hold::Staff:
        case Hold::Between:
        case Hold::Sheet:
        case Hold::Head:
        case Hold::Shoulders:
        case Hold::Flute: {
            Bearer one;
            (hand.right ? one.right : one.left) = hand;
            one.ahead = ahead;
            one.up = up;
            one.size = hand.size;
            return bear(hold, one, hand.right, thick);
        }
        case Hold::Pill:
        case Hold::None: {
            // On the open palm; tossed in, it runs out along the fingers.
            const V3 pads = add(mul(add(hand.index2, hand.middle2), 0.5), mul(palm, 0.9 * hand.size + thick));
            out.at = add(mul(fist, 1.0 - w), mul(pads, w));
            out.x = thumbSide;
            out.z = holdSquare(fingers, out.x, up);
            break;
        }
    }
    return out;
}

Placed bear(Hold hold, const Bearer& body, bool right, double thick) {
    const Hand& hand = right ? body.right : body.left;
    const V3 up = holdUnit(body.up, V3{0.0, 0.0, 1.0});
    const V3 ahead = holdFlat(body.ahead, up, V3{1.0, 0.0, 0.0});
    const V3 thumbSide = holdUnit(sub(hand.index1, hand.pinky1), up);
    const V3 fingers = holdSquare(sub(hand.middle1, hand.wrist), thumbSide, ahead);
    const V3 palm = mul(holdUnit(cross(fingers, thumbSide), up), hand.right ? 1.0 : -1.0);
    const V3 knuckles = mul(add(hand.index1, hand.pinky1), 0.5);
    const V3 fist = add(knuckles, add(mul(palm, 1.2 * hand.size + thick), mul(fingers, 0.5 * hand.size)));
    const auto middleOf = [](const Hand& h) { return mul(add(h.wrist, mul(add(h.index1, h.pinky1), 0.5)), 0.5); };
    const V3 mid = mul(add(middleOf(body.right), middleOf(body.left)), 0.5);
    const V3 apart = sub(middleOf(body.right), middleOf(body.left));
    Placed out;
    switch (hold) {
        case Hold::Hang:
            // A bail or a ring: it hangs straight down whatever the hand does.
            out.at = fist;
            out.z = up;
            out.x = holdFlat(thumbSide, up, ahead);
            break;
        case Hold::Palm:
            // Level on the open hand.
            out.at = add(mul(add(middleOf(hand), knuckles), 0.5), mul(up, 1.5 * hand.size + thick));
            out.z = up;
            out.x = ahead;
            break;
        case Hold::Staff: {
            // A spear or a pole: as the fist has it, but nearer upright than a hand on film keeps it.
            const V3 along = dot(thumbSide, up) < -0.1 ? mul(thumbSide, -1.0) : thumbSide;
            out.at = fist;
            out.x = holdMix(along, up, 0.7);
            out.z = holdSquare(ahead, out.x, fingers);
            break;
        }
        case Hold::Between:
            // A box or a basket: its middle between the two hands, level.
            out.at = mid;
            out.x = holdFlat(apart, up, cross(up, ahead));
            out.z = up;
            break;
        case Hold::Sheet: {
            // A paper or a cloth by its two sides, leaned away from the one who looks at it.
            out.at = mid;
            out.x = holdFlat(apart, up, cross(up, ahead));
            out.z = holdSquare(holdUnit(add(up, mul(ahead, 0.35)), up), out.x, up);
            break;
        }
        case Hold::Flute: {
            // Its mouth hole under the lips, the rest level out to the right side; the fingers come to it (Carried.h Gripper).
            if (body.mouth) {
                const V3 face = holdFlat(body.face, up, ahead);
                const V3 right2 = holdSquare(sub(body.shoulderR, body.shoulderL), face, cross(up, face));
                out.at = add(body.lips, add(mul(body.face, 0.6 * body.size + thick), mul(up, -0.9 * body.size)));
                out.x = holdUnit(add(holdFlat(right2, up, right2), mul(up, -0.07)), right2);
                out.z = holdSquare(up, out.x, up);
                break;
            }
            // (No face to be seen: from the one hand to the other, the left one nearer the mouth.)
            const V3 tips = mul(add(body.left.index2, body.left.middle2), 0.5);
            const V3 far = mul(add(body.right.index2, body.right.middle2), 0.5);
            out.at = tips;
            out.x = holdUnit(sub(far, tips), ahead);
            out.z = holdSquare(up, out.x, up);
            break;
        }
        case Hold::Head:
            out.at = add(body.head, mul(up, thick));
            out.x = ahead;
            out.z = up;
            break;
        case Hold::Shoulders:
            out.at = add(mul(add(body.shoulderR, body.shoulderL), 0.5), mul(up, thick));
            out.x = holdUnit(add(holdFlat(sub(body.shoulderR, body.shoulderL), up, cross(up, ahead)), mul(holdUnit(sub(body.shoulderR, body.shoulderL), up), 0.5)), ahead);
            out.z = holdSquare(up, out.x, up);
            break;
        default:
            out.at = fist;
            out.x = thumbSide;
            out.z = holdSquare(palm, out.x, fingers);
            break;
    }
    return out;
}

Face under(const Face& lips, double size) {
    // The nostrils are 2 cm over the gap between the lips, a little to the one side and ahead.
    Face out = lips;
    const V3 up = holdSquare(lips.up, lips.ahead, lips.up);
    out.goal = add(lips.goal, add(mul(up, 2.1 * size), mul(lips.ahead, 0.7 * size)));
    return out;
}

Face crook(const V3& elbow, const V3& wrist, const V3& from, double girth, double size) {
    Face out;
    const V3 along = holdUnit(sub(wrist, elbow), V3{1.0, 0.0, 0.0});
    const V3 middle = add(elbow, mul(along, 4.0 * size));
    out.ahead = holdSquare(sub(from, middle), along, V3{0.0, 0.0, 1.0});
    out.goal = add(middle, mul(out.ahead, (3.9 + 0.8 * std::clamp(girth, -1.0, 3.0)) * size));
    return out;
}

std::vector<V3> hose(const V3& from, const V3& out, const V3& to, const V3& in, double length, double floor, int links) {
    links = std::max(2, links);
    const int fine = links * 4;
    std::vector<V3> curve(static_cast<size_t>(fine));
    const V3 leaves = holdUnit(out, V3{1.0, 0.0, 0.0});
    const V3 comes = holdUnit(in, V3{1.0, 0.0, 0.0});
    // Four points of a curve; the two inner ones go further out, and down, until it is as long as the hose.
    const auto bend = [&](double slack) {
        const V3 a = add(add(from, mul(leaves, slack)), V3{0.0, 0.0, -0.55 * slack});
        const V3 b = add(sub(to, mul(comes, slack)), V3{0.0, 0.0, -0.55 * slack});
        double total = 0.0;
        for (int i = 0; i < fine; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(fine - 1);
            const double s = 1.0 - t;
            V3 p = add(add(mul(from, s * s * s), mul(a, 3.0 * s * s * t)), add(mul(b, 3.0 * s * t * t), mul(to, t * t * t)));
            p.z = std::max(p.z, std::min(floor, std::min(from.z, to.z)));
            total += i > 0 ? arm::length(sub(p, curve[static_cast<size_t>(i - 1)])) : 0.0;
            curve[static_cast<size_t>(i)] = p;
        }
        return total;
    };
    double low = 0.0;
    double high = std::max(1.0, length);
    for (int i = 0; i < 18; ++i) {
        const double mid = 0.5 * (low + high);
        (bend(mid) < length ? low : high) = mid;
    }
    // Cut into pieces of one length.
    const double piece = bend(low) / static_cast<double>(links - 1);
    std::vector<V3> line{curve.front()};
    double gone = 0.0;
    for (size_t i = 1; i < curve.size(); ++i) {
        const double step = arm::length(sub(curve[i], curve[i - 1]));
        while (static_cast<int>(line.size()) < links - 1 && piece * static_cast<double>(line.size()) <= gone + step) {
            line.push_back(add(curve[i - 1], mul(sub(curve[i], curve[i - 1]), (piece * static_cast<double>(line.size()) - gone) / std::max(1e-9, step))));
        }
        gone += step;
    }
    line.resize(static_cast<size_t>(links), curve.back());
    return line;
}

}  // namespace colony::holds
