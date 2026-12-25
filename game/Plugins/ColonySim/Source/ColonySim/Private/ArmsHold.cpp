// Carrying somebody in both arms (docs/design/flight.md "In its arms").
#include "ColonySim/ArmsHold.h"

#include "PoseMath.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace colony {

namespace {

// Half how thick the rig's body is, metres: through the chest from front to back, across the ribs with the arms folded on the
// belly, the thighs and the forearms.
constexpr float kHoldDeep = 0.115f;
constexpr float kHoldWide = 0.185f;
// Where a palm meets it: the back's skin behind the spine's joint, the back of a thigh behind its bone, half how wide the back is,
// and from the wrist's joint to the skin of the palm that lies flat on somebody's clothes.
constexpr float kHoldBack = 0.062f;
constexpr float kHoldRibs = 0.105f;
constexpr float kHoldBroad = 0.175f;
constexpr float kHoldHam = 0.056f;
constexpr float kHoldPalm = 0.019f;
constexpr float kHoldHand = 0.075f;    // from the wrist to the middle of the hand, which is what touches
constexpr float kHoldTips = 0.163f;    // and to the fingertips
constexpr float kHoldReach = 0.425f;   // how far a wrist comes from its shoulder
constexpr float kHoldWrist = 1.15f;    // radians a wrist bends at most

constexpr float kHoldHangs = 0.112f;   // metres from the shoulders down to the back that lies on the hands
constexpr float kHoldHeadBack = 0.38f; // radians the neck and again the head hang back, out cold
constexpr float kHoldHeadUp = 0.36f;   // radians the head's end is higher than the hips
constexpr float kHoldTurned = 0.30f;   // and the front turned in, towards whoever carries
constexpr float kHoldLegsOut = 0.26f;  // the thighs go straight across, not on towards whoever carries
constexpr float kHoldRoom = 0.32f;     // metres before its feet a kneeling carrier needs free, and how far it steps back for it
constexpr float kHoldBacks = 0.46f;
constexpr float kHoldBeside = 0.62f;   // metres ahead of the feet they lie before they are taken up

size_t holdAt(PoseBone bone) { return static_cast<size_t>(bone); }

// The turn that brings a body's own axes (x its left, y behind it, z up) onto these; `up` and `front` need not be square.
PoseTurn holdBasis(const PoseVec& up, const PoseVec& front) {
    const PoseVec z = poseUnit(up);
    const PoseTurn first = poseSwing(PoseVec{0.0f, 0.0f, 1.0f}, z);
    const PoseVec faces = first.turn(PoseVec{0.0f, -1.0f, 0.0f});
    const PoseVec wants = poseUnit(front - z * poseDot(front, z));
    const float angle = std::atan2(poseDot(poseCross(faces, wants), z), poseDot(faces, wants));
    return poseAbout(z, angle) * first;
}

// The turn that brings one way and the side square to it onto another pair.
PoseTurn holdOnto(const PoseVec& way, const PoseVec& side, const PoseVec& toWay, const PoseVec& toSide) {
    return holdBasis(toWay, toSide) * holdBasis(way, side).back();
}

constexpr PoseVec kHoldUp{0.0f, 0.0f, 1.0f};

PoseVec holdSquare(const PoseVec& v, const PoseVec& axis) { return v - axis * poseDot(v, axis); }

PoseVec holdMirror(const PoseVec& v) { return PoseVec{-v.x, v.y, v.z}; }
PoseTurn holdMirror(const PoseTurn& q) { return PoseTurn{q.x, -q.y, -q.z, q.w}; }

int holdOther(int bone) { return bone < 6 ? bone : bone < 14 ? bone + 8 : bone - 8; }

void holdMirrorBones(const std::array<PoseTurn, kPoseBones>& in, std::array<PoseTurn, kPoseBones>& out) {
    for (int i = 0; i < kPoseBones; ++i) {
        out[static_cast<size_t>(holdOther(i))] = holdMirror(in[static_cast<size_t>(i)]);
    }
}

// Which way a bone of the rig points at rest.
PoseVec holdLinkRest(int bone) {
    switch (bone) {
        case 5: return PoseVec{0.0f, 0.0f, 1.0f};
        case 9: return PoseVec{0.437f, -0.725f, -0.532f};
        case 17: return PoseVec{-0.437f, -0.725f, -0.532f};
        default: return poseUnit(FlightPoser::jointAtRest(bone + 1) - FlightPoser::jointAtRest(bone));
    }
}

// A slice through whom is held where a hand goes: its middle, its own ways to the left and to the back, and half its width and depth.
struct HoldSlice {
    PoseVec middle;
    PoseVec axis;
    PoseVec side;
    PoseVec back;
    float wide = 0.1f;
    float deep = 0.1f;

    PoseVec skin(const PoseVec& outward) const {
        const float a = wide * poseDot(outward, side);
        const float b = deep * poseDot(outward, back);
        return middle + (side * (a * wide) + back * (b * deep)) * (1.0f / std::max(1.0e-4f, std::sqrt(a * a + b * b)));
    }
};

// One hand flat on it (sneed 2026-12-25: palms up, flush with the back, one rule for all sizes). The palm lies square on the skin,
// the fingers along it and away from the carrier. It comes in at the near side and slides under as far as there is room over the
// ground and the arm reaches, but never past the middle, so that no finger comes out at the far side.
void holdPalm(const HoldSlice& slice, const PoseVec& away, const PoseVec& shoulder, float ground, PoseVec& wrist, PoseVec& palm, PoseVec& fingers) {
    const PoseVec near = poseUnit(holdSquare(away * -1.0f, slice.axis));
    PoseVec down = poseCross(slice.axis, near);
    down = down.z > 0.0f ? down * -1.0f : down;
    const float most = poseClamp(std::atan2(poseDot(slice.back, down), poseDot(slice.back, near)), 1.2f, 1.9f);
    const auto lay = [&](float angle) {
        const PoseVec outward = near * std::cos(angle) + down * std::sin(angle);
        const PoseVec touches = slice.skin(outward) + outward * (kHoldPalm + 0.022f * (1.0f - angle / most));
        palm = outward * -1.0f;
        fingers = down * std::cos(angle) - near * std::sin(angle);
        wrist = touches - fingers * kHoldHand;
        const float low = std::min(wrist.z, touches.z + fingers.z * (kHoldTips - kHoldHand));
        return low > ground + 0.03f && poseLen(wrist - shoulder) < kHoldReach;
    };
    if (lay(most)) {
        return;
    }
    float from = 0.0f;
    float to = most;
    for (int i = 0; i < 12; ++i) {
        const float middle = 0.5f * (from + to);
        (lay(middle) ? from : to) = middle;
    }
    lay(from);
    wrist.z = std::max(wrist.z, ground + 0.03f);
}

// How somebody lies, taken apart: which way the head is from the hips over the ground, how steep that is, and how far they are
// rolled off their back about their own length.
struct HoldLying {
    float heading = 0.0f;
    float steep = 0.0f;
    float rolled = 0.0f;
};

HoldLying holdLying(const PoseTurn& hips) {
    HoldLying out;
    const PoseVec length = hips.turn(kHoldUp);
    const PoseVec front = hips.turn(PoseVec{0.0f, -1.0f, 0.0f});
    // Sitting or standing, they go over backwards: the head comes to lie where the back is turned.
    const PoseVec over = poseUnit(length + front * (-0.35f * std::max(0.0f, length.z)));
    out.heading = std::atan2(over.y, over.x);
    out.steep = std::asin(poseClamp(length.z, -1.0f, 1.0f));
    const PoseVec along = poseUnit(PoseVec{std::cos(out.heading) * std::cos(out.steep), std::sin(out.heading) * std::cos(out.steep), std::sin(out.steep)});
    const PoseVec up = poseUnit(holdSquare(kHoldUp, along));
    const PoseVec faces = holdSquare(front, along);
    out.rolled = std::atan2(poseDot(poseCross(up, faces), along), poseDot(up, faces));
    return out;
}

PoseTurn holdLies(const HoldLying& lies) {
    const PoseVec along{std::cos(lies.heading) * std::cos(lies.steep), std::sin(lies.heading) * std::cos(lies.steep), std::sin(lies.steep)};
    const PoseVec up = poseUnit(holdSquare(kHoldUp, along));
    return holdBasis(along, up * std::cos(lies.rolled) + poseCross(along, up) * std::sin(lies.rolled));
}

float holdWrap(float angle) { return angle - 2.0f * kPosePi * std::floor((angle + kPosePi) / (2.0f * kPosePi)); }

// How far under its hips' joint a body of this turn reaches, on the ground: its hips and its chest as flat ovals.
float holdSinks(const ArmsHold& hold, float wide, float deep) {
    float low = 0.0f;
    for (const int bone : {0, 3}) {
        const PoseTurn& turn = hold.bone[static_cast<size_t>(bone)];
        const float a = 0.88f * wide * turn.turn(PoseVec{1.0f, 0.0f, 0.0f}).z;
        const float b = deep * turn.turn(PoseVec{0.0f, 1.0f, 0.0f}).z;
        const PoseVec at = bone == 0 ? PoseVec{} : hold.joint(3) - hold.hips + turn.turn(PoseVec{0.0f, 0.0f, 0.12f}) * hold.size;
        low = std::max(low, std::sqrt(a * a + b * b) - at.z);
    }
    return low;
}

// No arm or leg goes through a wall, given by a place on it and the way it looks: whatever would is laid along it, from the body
// outward. The ground is one, the chest that bends over them another.
void holdKeepsOff(ArmsHold& hold, const PoseVec& wall, const PoseVec& looks) {
    for (const int first : {7, 8, 9, 10, 11, 12, 15, 16, 17, 18, 19, 20}) {
        const bool tip = first == 9 || first == 17;
        const PoseVec at = hold.joint(first);
        const PoseVec rest = tip ? holdLinkRest(first) * (kHoldHand * 1.4f) : FlightPoser::jointAtRest(first + 1) - FlightPoser::jointAtRest(first);
        const PoseVec goes = hold.bone[static_cast<size_t>(first)].turn(rest) * hold.size;
        const float off = (first == 10 || first == 18 ? 0.055f : 0.035f) * hold.size;
        const float least = std::min(0.0f, off - poseDot(at - wall, looks));
        const float now = poseDot(goes, looks);
        if (now >= least) {
            continue;
        }
        const float whole = poseLen(goes);
        const PoseVec along = holdSquare(goes, looks);
        const float into = std::max(least, -whole);
        const float across = std::sqrt(std::max(0.0f, whole * whole - into * into)) / std::max(1.0e-4f, poseLen(along));
        const PoseTurn lifts = poseSwing(goes, along * across + looks * into);
        const int last = first < 14 ? (first < 10 ? 9 : 13) : (first < 18 ? 17 : 21);
        for (int bone = first; bone <= last; ++bone) {
            hold.bone[static_cast<size_t>(bone)] = lifts * hold.bone[static_cast<size_t>(bone)];
        }
    }
}

void holdOnGround(ArmsHold& hold, float ground) { holdKeepsOff(hold, PoseVec{0.0f, 0.0f, ground}, kHoldUp); }

// Eased flat onto the back from however they lay (sneed 2026-12-25), before anybody lifts them: `flat` 0 to 1. The shoulder is
// drawn over first, the hips come after it, the arms and legs last; the head's end swings round on the way.
void holdEases(const HoldFrom& from, float flat, float wide, float deep, ArmsHold& hold) {
    const HoldLying lay = holdLying(from.bone[0]);
    const HoldLying lies = holdLying(hold.bone[0]);
    const PoseVec was = from.hips;
    const float flatAt = hold.hips.z - holdSinks(hold, wide, deep);
    ArmsHold first;
    first.size = hold.size;
    first.bone = from.bone;
    // By the shorter way; from flat on the face, towards whoever carries.
    float rolls = lay.rolled;
    const PoseVec length{std::cos(lay.heading), std::sin(lay.heading), 0.0f};
    const float nearWay = poseCross(kHoldUp, length).y > 0.0f ? -1.0f : 1.0f;  // rolled this way they look at the carrier
    if (std::fabs(rolls) > 2.4f && rolls * nearWay < 0.0f) {
        rolls += 2.0f * kPosePi * nearWay;
    }
    const auto over = [&](float t) { return 1.0f - poseEase(t, 0.16f, 0.88f); };
    const float hips = over(flat - 0.12f);
    HoldLying now;
    now.heading = lies.heading + holdWrap(lay.heading - lies.heading) * (1.0f - poseEase(flat, 0.08f, 0.72f));
    now.steep = lies.steep + lay.steep * (1.0f - poseEase(flat, 0.0f, 0.9f));
    now.rolled = rolls * hips;
    const float leads = poseClamp(rolls * (over(flat) - hips), -0.6f, 0.6f);
    const std::array<PoseTurn, kPoseBones> goal = hold.bone;
    // (What taking it apart left out, for one who sits or stands, goes the same way.)
    hold.bone[0] = poseBlend(PoseTurn{}, from.bone[0] * holdLies(lay).back(), 1.0f - poseEase(flat, 0.0f, 0.8f)) * holdLies(now);
    for (int i = 1; i < kPoseBones; ++i) {
        const auto bone = static_cast<size_t>(i);
        const auto parent = static_cast<size_t>(poseBoneParent(i));
        const bool limb = i >= 6;
        const bool leg = (i >= 10 && i <= 13) || i >= 18;
        const float t = leg ? poseEase(flat, 0.0f, 0.75f) : limb ? poseEase(flat, 0.12f, 1.0f) : poseEase(flat, 0.0f, 0.9f);
        PoseTurn local = poseBlend(from.bone[parent].back() * from.bone[bone], goal[parent].back() * goal[bone], t);
        if (i <= 3) {
            local = local * poseZ(leads / 3.0f);
        }
        if (i == 7 || i == 15) {
            // The arm goes round the body, not through it.
            local = poseY((i == 7 ? -0.55f : 0.55f) * std::sin(kPosePi * t)) * local;
        }
        hold.bone[bone] = hold.bone[parent] * local;
    }
    const float under = was.z - flatAt - holdSinks(first, wide, deep);
    const float drawn = 1.0f - poseEase(flat, 0.06f, 0.8f);
    hold.hips = PoseVec{hold.hips.x + (was.x - hold.hips.x) * drawn, hold.hips.y + (was.y - hold.hips.y) * drawn, 0.0f};
    hold.hips.z = flatAt + holdSinks(hold, wide, deep) + under * (1.0f - poseEase(flat, 0.0f, 0.5f));
}

}  // namespace

void HoldFrom::lay(const std::array<PoseTurn, kPoseBones>& bones, const PoseVec& at, float size) {
    on = true;
    bone = bones;
    hips = at;
    // The head goes to the carrier's shoulder that is nearer to it.
    mirrored = std::cos(holdLying(bones[0]).heading) < 0.0f;
    ArmsHold lies;
    lies.bone = bones;
    lies.hips = at;
    lies.size = size;
    nearest = 1.0f;
    for (int i = 0; i < kPoseBones; ++i) {
        const PoseVec joint = lies.joint(i);
        nearest = std::fabs(joint.x) < 0.35f ? std::min(nearest, -joint.y - 0.06f * size) : nearest;
    }
}

float HoldFrom::room() const { return on && !eased ? poseClamp(kHoldRoom - nearest, 0.0f, kHoldBacks) : 0.0f; }

PoseVec ArmsHold::joint(int index) const {
    PoseVec at = hips;
    std::array<int, kPoseBones> way{};
    int n = 0;
    for (int b = index; b > 0; b = poseBoneParent(b)) {
        way[static_cast<size_t>(n++)] = b;
    }
    while (n > 0) {
        const int b = way[static_cast<size_t>(--n)];
        const int parent = poseBoneParent(b);
        at = at + bone[static_cast<size_t>(parent)].turn(FlightPoser::jointAtRest(b) - FlightPoser::jointAtRest(parent)) * size;
    }
    return at;
}

void armsReach(int side, const PoseVec& at, const PoseVec& wrist, const PoseVec& elbow, const PoseVec& palm, const PoseVec& fingers, PoseTurn& upper,
               PoseTurn& fore, PoseTurn& hand) {
    const int first = side == 0 ? static_cast<int>(PoseBone::UpperArmL) : static_cast<int>(PoseBone::UpperArmR);
    const PoseVec restUpper = FlightPoser::jointAtRest(first + 1) - FlightPoser::jointAtRest(first);
    const PoseVec restFore = FlightPoser::jointAtRest(first + 2) - FlightPoser::jointAtRest(first + 1);
    const float a = poseLen(restUpper);
    const float b = poseLen(restFore);
    const PoseVec to = wrist - at;
    const float far = poseClamp(poseLen(to), 0.25f * (a + b), 0.995f * (a + b));
    const PoseVec way = poseUnit(to);
    const float along = (a * a - b * b + far * far) / (2.0f * far);
    const PoseVec bends = poseUnit(elbow - way * poseDot(elbow, way)) * std::sqrt(std::max(0.0f, a * a - along * along)) + way * along;
    upper = poseSwing(restUpper, bends);
    const PoseVec down = way * far - bends;
    fore = poseSwing(restFore, down);
    // At rest the palm looks in and down, square to the forearm. Turned over, the forearm does half of it and the wrist the rest.
    const PoseVec axis = poseUnit(restFore);
    const PoseVec in{side == 0 ? -0.74f : 0.74f, 0.0f, -0.67f};
    const PoseVec rest = poseUnit(in - axis * poseDot(in, axis));
    const PoseVec along2 = poseUnit(down);
    const PoseVec now = fore.turn(rest);
    const PoseVec wants = poseUnit(palm - along2 * poseDot(palm, along2));
    const float twist = std::atan2(poseDot(poseCross(now, wants), along2), poseDot(now, wants));
    // The hand lies as it is asked to, bent at the wrist as far as one bends.
    const PoseVec restFingers{side == 0 ? 0.437f : -0.437f, -0.725f, -0.532f};
    const PoseVec restPalm{side == 0 ? -0.821f : 0.821f, 0.121f, -0.557f};
    hand = holdOnto(restFingers, restPalm, fingers, palm);
    const float bends2 = std::acos(poseClamp(poseDot(poseUnit(fingers), along2), -1.0f, 1.0f));
    if (bends2 > kHoldWrist) {
        hand = poseBlend(PoseTurn{}, poseSwing(fingers, along2), 1.0f - kHoldWrist / bends2) * hand;
    }
    fore = poseAbout(along2, 0.6f * twist) * fore;
}

void armsHold(const HoldChest& chest, const HoldBody& carrier, const HoldBody& held, float share, float ground, float time, float limp, const HoldFrom* from,
              ArmsHold& out) {
    if (from != nullptr && from->on && from->mirrored) {
        // The head at the other shoulder: the same hold in a mirror.
        HoldFrom there;
        there.on = true;
        there.eased = from->eased;
        there.hips = holdMirror(from->hips);
        holdMirrorBones(from->bone, there.bone);
        ArmsHold seen;
        armsHold(HoldChest{holdMirror(chest.turn), holdMirror(chest.at)}, carrier, held, share, ground, time, limp, &there, seen);
        out.size = seen.size;
        out.hips = holdMirror(seen.hips);
        out.away = holdMirror(seen.away);
        out.hangs = 1 - seen.hangs;
        holdMirrorBones(seen.bone, out.bone);
        for (size_t i = 0; i < 2; ++i) {
            out.wrist[i] = holdMirror(seen.wrist[1 - i]);
            out.elbow[i] = holdMirror(seen.elbow[1 - i]);
            out.palm[i] = holdMirror(seen.palm[1 - i]);
            out.fingers[i] = holdMirror(seen.fingers[1 - i]);
        }
        return;
    }
    const float up = poseClamp((share - kHoldFlat) / (kHoldGathered - kHoldFlat), 0.0f, 1.0f);
    const float size = held.size / std::max(0.2f, carrier.size);
    out.size = size;
    const float deep = kHoldDeep * held.girth * size;
    const float wide = kHoldWide * held.girth * size;

    // ---- How they lie: across the chest, the head at its left shoulder, bent at the hips and the knees ----
    // Level with the ground as far as half the chest's own lean goes, turned with it all the way round.
    const PoseVec faced = chest.turn.turn(PoseVec{0.0f, -1.0f, 0.0f});
    const PoseVec top = chest.turn.turn(PoseVec{0.0f, 0.0f, 1.0f});
    const float lean = std::atan2(-faced.z, std::sqrt(faced.x * faced.x + faced.y * faced.y)) + (top.z < 0.0f ? 0.6f : 0.0f);
    const PoseVec left = poseUnit(chest.turn.turn(PoseVec{1.0f, 0.0f, 0.0f}));
    const PoseVec level = poseUnit(PoseVec{0.0f, 0.0f, 1.0f} - left * left.z);
    const PoseVec ahead = poseUnit(poseCross(level, left)) * -1.0f;  // away from the chest, square to it and level
    const float tips = 0.5f * poseClamp(lean, -0.6f, 1.2f);
    const PoseVec over = poseUnit(level * std::cos(tips) + ahead * std::sin(tips));
    const PoseVec under = over * -1.0f;
    const PoseVec away = poseUnit(ahead - under * poseDot(ahead, under));
    const float breath = std::sin(time * 1.9f);
    const float headUp = poseMix(0.0f, kHoldHeadUp + 0.012f * breath, up);
    const PoseVec trunk = poseUnit(left * std::cos(headUp) + over * std::sin(headUp));
    const PoseVec front = poseUnit((over * std::cos(headUp) - left * std::sin(headUp)) - away * (kHoldTurned * up));
    const PoseTurn whole = holdBasis(trunk, front);
    const float bent = poseEase(up, 0.10f, 0.75f);
    std::array<PoseTurn, kPoseBones> local{};
    local[holdAt(PoseBone::Pelvis)] = whole;
    for (const PoseBone bone : {PoseBone::Spine1, PoseBone::Spine2, PoseBone::Spine3}) {
        local[holdAt(bone)] = poseX(poseMix(0.0f, 0.07f, bent));
    }
    // The head lies against the shoulder that carries it; out cold it hangs back over the arm.
    const float back = poseMix(0.16f, -kHoldHeadBack, poseClamp(limp, 0.0f, 1.0f));
    for (const PoseBone bone : {PoseBone::Neck, PoseBone::Head}) {
        local[holdAt(bone)] = poseZ(-0.22f * bent) * poseX(back * bent);
    }
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;
        const size_t leg = side == 0 ? 10 : 18;
        // The nearer knee a little higher; the shins hang and swing.
        local[leg] = poseZ(kHoldLegsOut * bent) * poseY(way * poseMix(0.02f, -0.03f, bent)) * poseX(poseMix(0.0f, -1.02f + 0.05f * way, bent));
        local[leg + 1] = poseX(poseMix(0.08f, 1.66f - 0.06f * way, bent));
        local[leg + 2] = poseX(poseMix(0.35f, 0.42f, bent));
        local[leg + 3] = poseX(0.12f);
        // The arm next to the chest that carries lies over the belly, or it would be squeezed between the two; the other one hangs
        // down from its shoulder, straight down wherever the carrier turns.
        const size_t arm = side == 0 ? 7 : 15;
        const PoseVec restUpper = FlightPoser::jointAtRest(static_cast<int>(arm) + 1) - FlightPoser::jointAtRest(static_cast<int>(arm));
        const PoseVec restFore = FlightPoser::jointAtRest(static_cast<int>(arm) + 2) - FlightPoser::jointAtRest(static_cast<int>(arm) + 1);
        const PoseVec upperFlat{way * 0.30f, 0.0f, -0.95f};
        const PoseVec foreFlat{way * 0.12f, -0.12f, -0.98f};
        PoseVec upperLies{0.26f, -0.50f, -0.80f};
        PoseVec foreLies{0.72f, -0.01f, -0.14f};
        if (side == 0) {
            const PoseTurn ribsTurn = whole * poseX(0.21f * bent);
            const PoseVec drops{0.0f, 0.0f, -1.0f};
            const float gives = poseClamp(limp, 0.0f, 1.0f);
            upperLies = PoseVec{0.16f, -0.36f, -0.92f} * (1.0f - gives) + ribsTurn.back().turn(poseUnit(drops * 0.85f + away * 0.40f - trunk * 0.26f)) * gives;
            foreLies = PoseVec{-0.72f, -0.27f, 0.18f} * (1.0f - gives) + ribsTurn.back().turn(poseUnit(drops * 0.93f + away * 0.10f - trunk * 0.30f)) * gives;
        }
        // The elbow bends the way one does: the upper arm turns until its hollow looks where the forearm goes.
        const PoseVec upperGoes = poseUnit(upperFlat + (upperLies - upperFlat) * bent);
        const PoseVec foreGoes = poseUnit(foreFlat + (foreLies - foreFlat) * bent);
        const PoseTurn upperTurn = holdOnto(restUpper, restFore, upperGoes, foreGoes + poseSwing(restUpper, upperGoes).turn(poseUnit(restFore)) * 0.3f);
        const PoseTurn foreTurn = poseSwing(upperTurn.turn(restFore), foreGoes) * upperTurn;
        if (side != 0) {
            // Its hand lies flat on the belly.
            const PoseTurn lies = holdOnto(holdLinkRest(static_cast<int>(arm) + 2), PoseVec{0.821f, 0.121f, -0.557f}, foreGoes + PoseVec{0.0f, 0.38f, -0.05f}, PoseVec{0.35f, 1.0f, 0.0f});
            local[arm + 2] = poseBlend(PoseTurn{}, foreTurn.back() * lies, 0.85f * bent);
        }
        local[arm] = upperTurn;
        local[arm + 1] = upperTurn.back() * foreTurn;
    }
    for (int i = 0; i < kPoseBones; ++i) {
        const auto bone = static_cast<size_t>(i);
        const int parent = poseBoneParent(i);
        out.bone[bone] = parent < 0 ? local[bone] : out.bone[static_cast<size_t>(parent)] * local[bone];
    }

    // ---- Where: the ribs just clear of the chest, the back on the forearms ----
    const PoseVec ribs = chest.at + chest.turn.turn(PoseVec{0.0f, -0.020f - 0.105f * carrier.girth, 0.075f});
    PoseVec want = ribs + away * (wide + 0.027f + 0.045f * std::max(0.0f, lean) + 0.05f * std::max(0.0f, carrier.girth - 1.0f)) + left * (0.075f * size) + under * 0.05f;
    // The middle of whom is held, from their pelvis: between the hips and the chest.
    out.hips = PoseVec{};
    const PoseVec middle = (out.joint(static_cast<int>(PoseBone::Spine3)) + out.hips) * 0.5f;
    PoseVec heldHips = want - middle;
    // As high as the forearms are with the upper arms hanging: the underside of the back lies on them.
    const PoseVec shoulders = chest.at + chest.turn.turn(PoseVec{0.0f, -0.010f, 0.210f});
    const PoseVec backAt = heldHips + out.joint(static_cast<int>(PoseBone::Spine3)) + out.bone[3].turn(PoseVec{0.0f, 0.0f, 0.10f}) * size;
    heldHips = heldHips + under * (kHoldHangs - kHoldBack * held.girth * size - poseDot(backAt - shoulders, under));
    // On the ground: before the feet, on their back.
    const PoseVec straight = poseUnit(PoseVec{ahead.x, ahead.y, 0.0f});
    const PoseVec lies = PoseVec{chest.at.x, chest.at.y, 0.0f} + straight * (kHoldBeside - 0.10f + 0.8f * std::max(0.0f, wide - kHoldWide)) - middle;
    const PoseVec lying{lies.x, lies.y, ground + deep + 0.01f};
    const float rises = poseEase(up, 0.0f, 0.80f);  // drawn in to the chest while low, then up with it
    out.hips = lying + (heldHips - lying) * rises;
    out.hips.z = poseMix(lying.z, heldHips.z, up * up * (3.0f - 2.0f * up));

    const float flat = poseClamp((share - kHoldTouch) / (kHoldFlat - kHoldTouch), 0.0f, 1.0f);
    const bool eases = from != nullptr && from->on && !from->eased;
    if (eases && share < kHoldGathered) {
        holdEases(*from, flat, wide, deep, out);
        // While they are turned over, no knee and no elbow comes up into the carrier bent over them.
        const float gives = 0.45f * (1.0f - poseEase(flat, 0.0f, 0.12f) + poseEase(up, 0.0f, 0.35f));
        holdKeepsOff(out, chest.at + faced * (0.10f * carrier.girth + 0.10f - gives), faced);
    }
    holdOnGround(out, eases ? ground - 0.15f * (1.0f - poseEase(flat, 0.0f, 0.25f)) : ground);
    out.away = away;
    out.hangs = 0;

    // ---- The hands: palms flat under them, one between the shoulder blades, one in front of the hollows of both knees ----
    HoldSlice blades;
    const PoseTurn& ribsBone = out.bone[3];
    blades.axis = ribsBone.turn(kHoldUp);
    blades.side = ribsBone.turn(PoseVec{1.0f, 0.0f, 0.0f});
    blades.back = ribsBone.turn(PoseVec{0.0f, 1.0f, 0.0f});
    blades.wide = kHoldBroad * held.girth * size;
    blades.deep = kHoldRibs * held.girth * size;
    blades.middle = out.joint(3) + ribsBone.turn(PoseVec{0.0f, (kHoldBack - kHoldRibs) * held.girth, 0.10f}) * size;
    const PoseVec kneeL = out.joint(11);
    const PoseVec kneeR = out.joint(19);
    const PoseVec hipsAt = (out.joint(10) + out.joint(18)) * 0.5f;
    HoldSlice hams;
    const PoseVec thighs = poseUnit((kneeL + kneeR) * 0.5f - hipsAt);
    // While they are eased over it holds them at the hips; then it slides down to the knees.
    const float knees = poseEase(up, 0.0f, 0.30f);
    hams.axis = poseUnit(out.bone[0].turn(kHoldUp) * (knees - 1.0f) + thighs * knees);
    hams.side = poseUnit(holdSquare(out.bone[0].turn(PoseVec{1.0f, 0.0f, 0.0f}) * (1.0f - knees) + poseUnit(kneeL - kneeR) * knees, hams.axis));
    hams.back = poseCross(hams.side, hams.axis) * -1.0f;
    hams.back = poseDot(hams.back, out.bone[10].turn(PoseVec{0.0f, 1.0f, 0.0f}) + out.bone[18].turn(PoseVec{0.0f, 1.0f, 0.0f})) < 0.0f ? hams.back * -1.0f : hams.back;
    hams.wide = poseMix(0.88f * wide, 0.5f * poseLen(kneeL - kneeR) + kHoldHam * held.girth * size, knees);
    hams.deep = poseMix(deep, kHoldHam * held.girth * size, knees);
    const PoseVec crook = (kneeL + kneeR) * 0.5f - thighs * (size * (0.135f + 0.06f * std::max(0.0f, held.girth - 1.0f)));
    hams.middle = out.hips + (crook - out.hips) * knees;
    const PoseVec shoulderL = chest.at + chest.turn.turn(PoseVec{0.154f, -0.010f, 0.206f});
    const PoseVec shoulderR = chest.at + chest.turn.turn(PoseVec{-0.154f, -0.010f, 0.206f});
    holdPalm(blades, away, shoulderL, ground, out.wrist[0], out.palm[0], out.fingers[0]);
    holdPalm(hams, away, shoulderR, ground, out.wrist[1], out.palm[1], out.fingers[1]);
    out.elbow[0] = poseUnit(left * 0.25f - ahead * 0.30f + under);
    out.elbow[1] = poseUnit(left * -0.25f - ahead * 0.30f + under);
}

// ---- Loose limbs ----

namespace {

// What hangs loose from whom is held: the bone it turns with, the last bone that goes along, how far it swings off the way it
// hangs (radians), how long a pendulum it makes (metres) and how much a limp body still holds it there.
struct HoldLink {
    int bone;
    int last;
    float most;
    float length;
    float holds;
};
constexpr std::array<HoldLink, HoldSway::kLinks> kHoldLinks{{
    {4, 5, 0.22f, 0.22f, 26.0f}, {5, 5, 0.26f, 0.14f, 30.0f},
    {7, 9, 0.50f, 0.34f, 4.0f}, {8, 9, 0.62f, 0.24f, 3.0f}, {9, 9, 0.55f, 0.10f, 10.0f},
    {15, 17, 0.50f, 0.34f, 4.0f}, {16, 17, 0.62f, 0.24f, 3.0f}, {17, 17, 0.55f, 0.10f, 10.0f},
    {11, 13, 0.50f, 0.30f, 3.0f}, {12, 13, 0.30f, 0.10f, 14.0f},
    {19, 21, 0.50f, 0.30f, 3.0f}, {20, 21, 0.30f, 0.10f, 14.0f},
}};

}  // namespace

void HoldSway::step(const PoseVec& moved, float turned, float ground, float limp, float seconds, ArmsHold& hold) {
    if (seconds <= 0.0f && started_) {
        seconds = 0.0f;
    }
    const float loose = poseClamp(limp, 0.0f, 1.0f);
    const PoseTurn back = poseZ(-turned);
    const int parts = std::max(1, static_cast<int>(std::ceil(seconds / 0.009f)));
    const float dt = seconds / static_cast<float>(parts);
    for (size_t n = 0; n < kHoldLinks.size(); ++n) {
        const HoldLink& link = kHoldLinks[n];
        Link& state = link_[n];
        const auto slot = static_cast<size_t>(link.bone);
        const PoseVec rest = holdLinkRest(link.bone);
        const PoseVec target = poseUnit(hold.bone[slot].turn(rest));
        const PoseVec at = hold.joint(link.bone);
        if (!started_) {
            state.way = target;
            state.spin = PoseVec{};
            state.speed = PoseVec{};
        } else if (seconds > 0.0f) {
            // How the joint it hangs from was thrown about since the last look, seen from the carrier.
            const PoseVec speed = (at - back.turn(state.at - moved)) * (1.0f / seconds);
            const PoseVec had = back.turn(state.speed);
            state.speed = had + (speed - had) * (1.0f - std::exp(-seconds * 18.0f));
            PoseVec thrown = (state.speed - had) * (-1.0f / seconds);
            const float hard = poseLen(thrown);
            thrown = hard > 14.0f ? thrown * (14.0f / hard) : thrown;
            state.way = back.turn(state.way);
            state.spin = back.turn(state.spin);
            // The arm on the belly and whatever holds on is thrown about less.
            const bool lies = (link.bone >= 7 && link.bone <= 9) != (hold.hangs == 0) && link.bone >= 7 && link.bone <= 9;
            const bool other = link.bone >= 15 && link.bone <= 17 && hold.hangs == 0;
            const float free = (lies || other ? 0.22f : 1.0f) * (0.35f + 0.65f * loose);
            const float quick = 9.81f / (link.length * hold.size) + link.holds * (2.0f - loose);
            const float damp = 2.0f * 0.20f * std::sqrt(quick);
            for (int i = 0; i < parts; ++i) {
                const PoseVec push = poseCross(state.way, thrown * (free / (link.length * hold.size)) + target * quick);
                state.spin = (state.spin + push * dt) * std::exp(-damp * dt);
                const float turns = poseLen(state.spin);
                if (turns > 1.0e-5f) {
                    state.way = poseUnit(poseAbout(state.spin, turns * dt).turn(state.way));
                }
            }
            // As far as the joint goes and no further.
            const float most = link.most * free;
            const float off = std::acos(poseClamp(poseDot(state.way, target), -1.0f, 1.0f));
            if (off > most) {
                state.way = poseUnit(poseBlend(PoseTurn{}, poseSwing(state.way, target), 1.0f - most / off).turn(state.way));
                state.spin = state.spin * std::exp(-14.0f * seconds);
            }
            // Never in against whoever carries.
            const float in = poseDot(state.way - target, hold.away);
            if (in < 0.0f) {
                state.way = poseUnit(state.way - hold.away * in);
            }
        }
        state.at = at;
        const PoseTurn swings = poseSwing(target, state.way);
        for (int bone = link.bone; bone <= link.last; ++bone) {
            hold.bone[static_cast<size_t>(bone)] = swings * hold.bone[static_cast<size_t>(bone)];
        }
    }
    started_ = true;
    holdOnGround(hold, ground);
}

}  // namespace colony
