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
constexpr float kHoldThigh = 0.070f;
constexpr float kHoldArm = 0.042f;
constexpr float kHoldGap = 0.012f;

constexpr float kHoldHeadUp = 0.42f;   // radians the head's end is higher than the hips
constexpr float kHoldTurned = 0.30f;   // and the front turned in, towards whoever carries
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

}  // namespace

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

void armsReach(int side, const PoseVec& at, const PoseVec& wrist, const PoseVec& elbow, const PoseVec& palm, PoseTurn& upper, PoseTurn& fore,
               PoseTurn& hand) {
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
    hand = poseAbout(along2, twist) * fore;
    fore = poseAbout(along2, 0.6f * twist) * fore;
}

void armsHold(const HoldChest& chest, const HoldBody& carrier, const HoldBody& held, float share, float ground, float time, float limp, ArmsHold& out) {
    const float up = poseClamp(share, 0.0f, 1.0f);
    const float size = held.size / std::max(0.2f, carrier.size);
    out.size = size;
    const float deep = kHoldDeep * held.girth * size;
    const float wide = kHoldWide * held.girth * size;
    const float thigh = kHoldThigh * held.girth * size;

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
    const float sway = 0.045f * std::sin(time * 1.3f) * up;
    std::array<PoseTurn, kPoseBones> local{};
    local[holdAt(PoseBone::Pelvis)] = whole;
    for (const PoseBone bone : {PoseBone::Spine1, PoseBone::Spine2, PoseBone::Spine3}) {
        local[holdAt(bone)] = poseX(poseMix(0.0f, 0.10f, bent));
    }
    // The head lies against the shoulder that carries it; out cold it hangs back a little over the arm.
    const float back = poseMix(0.16f, -0.16f, poseClamp(limp, 0.0f, 1.0f));
    for (const PoseBone bone : {PoseBone::Neck, PoseBone::Head}) {
        local[holdAt(bone)] = poseZ(-0.22f * bent) * poseX(back * bent + 0.02f * sway);
    }
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;
        const size_t leg = side == 0 ? 10 : 18;
        // The nearer knee a little higher; the shins hang and swing.
        local[leg] = poseY(way * poseMix(0.02f, -0.03f, bent)) * poseX(poseMix(0.0f, -1.02f + 0.05f * way, bent));
        local[leg + 1] = poseX(poseMix(0.08f, 1.52f - 0.06f * way + (0.4f + 0.6f * limp) * sway, bent));
        local[leg + 2] = poseX(poseMix(0.35f, 0.42f, bent));
        local[leg + 3] = poseX(0.12f);
        // Both hands on the belly.
        const size_t arm = side == 0 ? 7 : 15;
        const PoseVec restUpper = FlightPoser::jointAtRest(static_cast<int>(arm) + 1) - FlightPoser::jointAtRest(static_cast<int>(arm));
        const PoseVec restFore = FlightPoser::jointAtRest(static_cast<int>(arm) + 2) - FlightPoser::jointAtRest(static_cast<int>(arm) + 1);
        const PoseVec upperLies{way * 0.20f, -0.30f - 0.05f * way, -0.93f};
        const PoseVec foreLies{way * -0.72f, -0.40f - 0.10f * way, 0.10f + 0.22f * way};
        const PoseVec upperFlat{way * 0.30f, 0.0f, -0.95f};
        const PoseVec foreFlat{way * 0.12f, -0.12f, -0.98f};
        const PoseTurn upperTurn = poseSwing(restUpper, poseUnit(upperFlat + (upperLies - upperFlat) * bent));
        const PoseTurn foreTurn = poseSwing(restFore, poseUnit(foreFlat + (foreLies - foreFlat) * bent));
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
    PoseVec want = ribs + away * (wide + kHoldGap + 0.015f) + left * (0.075f * size) + under * (0.075f - 0.30f * deep);
    // The middle of whom is held, from their pelvis: between the hips and the chest.
    out.hips = PoseVec{};
    const PoseVec middle = (out.joint(static_cast<int>(PoseBone::Spine3)) + out.hips) * 0.5f;
    const PoseVec heldHips = want - middle;
    // On the ground: before the feet, on their back.
    const PoseVec straight = poseUnit(PoseVec{ahead.x, ahead.y, 0.0f});
    const PoseVec lies = PoseVec{chest.at.x, chest.at.y, 0.0f} + straight * std::max(0.15f, kHoldBeside - 0.10f) - middle;
    const PoseVec lying{lies.x, lies.y, ground + deep + 0.01f};
    const float rises = poseEase(up, 0.0f, 1.0f);
    out.hips = lying + (heldHips - lying) * rises;
    out.hips.z = poseMix(lying.z, heldHips.z, up * up * (3.0f - 2.0f * up));

    // ---- The hands: one under the shoulder blades to the far ribs, one under the thighs by the knees ----
    const PoseVec blades = out.joint(static_cast<int>(PoseBone::Spine3)) + out.bone[3].turn(PoseVec{0.0f, 0.0f, 0.10f}) * size;
    const PoseVec knees = (out.joint(static_cast<int>(PoseBone::CalfL)) + out.joint(static_cast<int>(PoseBone::CalfR))) * 0.5f;
    const PoseVec hipsAt = (out.joint(static_cast<int>(PoseBone::ThighL)) + out.joint(static_cast<int>(PoseBone::ThighR))) * 0.5f;
    const PoseVec thighs = poseUnit(knees - hipsAt);
    // Square to the back and to the thighs, the side the arms are on.
    const PoseVec belowBack = poseUnit(out.bone[3].turn(PoseVec{0.0f, 1.0f, 0.0f}) + under * 0.35f);
    const PoseVec belowLegs = poseUnit(under - thighs * poseDot(under, thighs));
    out.wrist[0] = blades + belowBack * (deep + kHoldArm + kHoldGap) + away * (0.45f * wide);
    out.wrist[1] = knees - thighs * (0.13f * size) + belowLegs * (thigh + kHoldArm + kHoldGap) + away * (0.45f * wide);
    out.elbow[0] = poseUnit(left * 0.55f - ahead * 0.15f + under * 0.85f);
    out.elbow[1] = poseUnit(left * -0.80f - ahead * 0.10f + under * 0.65f);
}

}  // namespace colony
