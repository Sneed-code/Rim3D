// The body and the wings of a flyer, posed by rule (docs/design/flight.md "The pose").
#include "ColonySim/FlightPose.h"

#include "PoseMath.h"

#include "ColonySim/ArmsHold.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <tuple>
#include <vector>

namespace colony {

namespace {

constexpr float kPoseWrist = 0.7f;  // how far a wrist bends sideways

struct PoseJoint {
    const char* name;
    int parent;
    PoseVec at;
};
// The creator's rig at rest (tools/makehuman), metres.
constexpr PoseJoint kPoseRig[kPoseBones] = {
    {"pelvis", -1, {0.0f, -0.0217f, 0.8081f}},         {"spine_01", 0, {0.0f, 0.0229f, 0.8780f}},
    {"spine_02", 1, {0.0f, 0.0016f, 0.9389f}},         {"spine_03", 2, {0.0f, -0.0109f, 1.0256f}},
    {"neck_01", 3, {0.0f, 0.0010f, 1.3146f}},          {"head", 4, {0.0f, -0.0403f, 1.4257f}},
    {"clavicle_l", 3, {0.0229f, -0.0203f, 1.2463f}},   {"upperarm_l", 6, {0.1537f, -0.0205f, 1.2313f}},
    {"lowerarm_l", 7, {0.3080f, -0.0242f, 1.0630f}},   {"hand_l", 8, {0.4154f, -0.1551f, 0.9453f}},
    {"thigh_l", 0, {0.0940f, -0.0164f, 0.7963f}},      {"calf_l", 10, {0.1327f, -0.0469f, 0.4515f}},
    {"foot_l", 11, {0.1616f, -0.0271f, 0.0668f}},      {"ball_l", 12, {0.1682f, -0.1333f, 0.0106f}},
    {"clavicle_r", 3, {-0.0229f, -0.0203f, 1.2463f}},  {"upperarm_r", 14, {-0.1537f, -0.0205f, 1.2313f}},
    {"lowerarm_r", 15, {-0.3080f, -0.0242f, 1.0630f}}, {"hand_r", 16, {-0.4154f, -0.1551f, 0.9453f}},
    {"thigh_r", 0, {-0.0940f, -0.0164f, 0.7963f}},     {"calf_r", 18, {-0.1327f, -0.0469f, 0.4515f}},
    {"foot_r", 19, {-0.1616f, -0.0271f, 0.0668f}},     {"ball_r", 20, {-0.1682f, -0.1333f, 0.0106f}},
};

// The way a shaft lies in the closed right hand, towards the thumb, with the body at rest.
constexpr PoseVec kPoseFist{0.39f, -0.84f, 0.38f};

// The toes as tools/harpy/build_leg.py makes them: the way each points from straight ahead (radians, outward), where its joints
// and its claw's point are from the foot's middle and how high they are (metres).
struct PoseToeRig {
    float angle;
    int joints;
    std::array<float, 4> at;
    std::array<float, 4> high;
};
constexpr std::array<PoseToeRig, kPoseToes> kToeRig{{
    {0.042f, 3, {0.115f, 0.195f, 0.266f, 0.394f}, {0.057f, 0.039f, 0.027f, 0.002f}},
    {-0.461f, 2, {0.121f, 0.226f, 0.340f, 0.0f}, {0.048f, 0.026f, 0.002f, 0.0f}},
    {0.517f, 3, {0.100f, 0.170f, 0.235f, 0.350f}, {0.056f, 0.038f, 0.026f, 0.002f}},
    {3.351f, 2, {0.096f, 0.150f, 0.242f, 0.0f}, {0.040f, 0.025f, 0.002f, 0.0f}},
}};
constexpr float kToeClawBack = 0.055f;    // how high a claw's back is, and how far along it
constexpr float kToeClawAt = 0.6f;
constexpr float kToeMiddle = -0.024f;     // the foot's middle from the ankle
constexpr float kToeShut = 0.698f;        // radians a joint bends to be shut (HarpyToesCurl)...
constexpr float kToeSpread = 0.192f;      // ...and back to be spread (HarpyToesOpen)
constexpr float kToeReach = 0.22f;        // metres the end of a toe goes down for being shut, near flat

int poseAt(PoseBone b) { return static_cast<int>(b); }

constexpr float kHumanToes = 0.062f;  // metres from the ball's joint to the ends of a person's toes

// How far under the ankle the lowest place of a foot is, against the ground (its upward direction `up`): the sole's two ends, and with
// a bird's toes their joints and ends, bent as they are. A person's: heel, ball and the ends of the toes, which bend at the ball.
float poseSoleLow(const PoseTurn& sole, const PoseTurn& toes, const PoseVec& up, int foot) {
    const PoseVec ball = kPoseRig[foot + 1].at - kPoseRig[foot].at;
    const float under = -0.067f - ball.z;  // from the ball's joint to the ground, standing
    const float heel = poseDot(sole.turn(PoseVec{0.0f, 0.045f, -0.067f}), up);
    const float pad = poseDot(sole.turn(PoseVec{ball.x, ball.y, -0.067f}), up);
    return std::min(std::min(heel, pad), poseDot(sole.turn(ball) + toes.turn(PoseVec{0.0f, -kHumanToes, under}), up));
}

float poseFootLow(const PoseTurn& sole, const PoseVec& up, float way, float heel, float ahead, const ToePose* toes) {
    const float ankle = 0.067f + heel;
    float low = std::min(poseDot(sole.turn(PoseVec{0.0f, 0.03f, -ankle}), up), poseDot(sole.turn(PoseVec{0.0f, -0.15f, -ankle}), up));
    if (!toes) {
        return low;
    }
    for (size_t k = 0; k < kToeRig.size(); ++k) {
        const PoseToeRig& toe = kToeRig[k];
        const float bend = (*toes)[k] * ((*toes)[k] > 0.0f ? kToeShut : kToeSpread);
        const float side = way * std::sin(toe.angle);
        const float on = -std::cos(toe.angle);
        float x = toe.at[0];
        float z = toe.high[0];
        const auto place = [&](float along, float high) { return poseDot(sole.turn(PoseVec{side * along, kToeMiddle - ahead + on * along, high - ankle}), up); };
        for (int i = 1; i <= toe.joints; ++i) {
            const auto n = static_cast<size_t>(i);
            const float c = std::cos(bend * static_cast<float>(i));
            const float d = std::sin(bend * static_cast<float>(i));
            const float along = toe.at[n] - toe.at[n - 1];
            const float drop = toe.high[n] - toe.high[n - 1];
            const bool claw = i == toe.joints;
            if (claw) {  // shut, its back is what comes down first
                const float back = kToeClawBack - toe.high[n - 1];
                low = std::min(low, place(x + c * along * kToeClawAt + d * back, z + c * back - d * along * kToeClawAt));
            }
            x += c * along + d * drop;
            z += c * drop - d * along;
            const float pad = claw ? 0.0f : toe.high[n];  // the underside, square under the joint
            low = std::min(low, place(x - d * pad, z - c * pad));
        }
    }
    return low;
}
// The turn whose own axes are x, y, z (unit, square to each other).
PoseTurn poseAxes(const PoseVec& x, const PoseVec& y, const PoseVec& z) {
    const float trace = x.x + y.y + z.z;
    PoseTurn q;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q = PoseTurn{(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s};
    } else if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1.0f + x.x - y.y - z.z) * 2.0f;
        q = PoseTurn{0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    } else if (y.y > z.z) {
        const float s = std::sqrt(1.0f + y.y - x.x - z.z) * 2.0f;
        q = PoseTurn{(y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s};
    } else {
        const float s = std::sqrt(1.0f + z.z - x.x - y.y) * 2.0f;
        q = PoseTurn{(z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s};
    }
    return poseUnit(q);
}

// ---- The wings (the numbers are tools/harpy/wings.py's) ----

constexpr int kWingGuides = 8;
struct WingSeat {
    int arm;
    float along;
};
constexpr WingSeat kWingSeats[kWingGuides] = {{0, 0.45f}, {1, 0.02f}, {1, 0.48f}, {1, 0.92f}, {2, 0.06f}, {2, 0.36f}, {2, 0.68f}, {2, 1.0f}};
constexpr float kWingFeather[kWingGuides] = {0.56f, 0.80f, 0.97f, 1.12f, 1.26f, 1.36f, 1.36f, 1.20f};
// Leather: the fingers spring from the wrist and the first goes on from the hand; the skin's guides lie between them.
constexpr WingSeat kLeatherSeats[kWingGuides] = {{0, 0.25f}, {2, 0.0f}, {2, 0.0f}, {2, 0.0f}, {2, 0.0f}, {2, 0.0f}, {2, 0.5f}, {2, 1.0f}};
constexpr float kLeatherLength[kWingGuides] = {0.62f, 1.00f, 0.86f, 1.20f, 1.02f, 1.34f, 1.05f, 1.14f};
constexpr float kLeatherRootSag = 0.35f;  // how much of the skin's swelling its inner half has
constexpr bool leatherSkin(size_t guide) { return guide % 2 == 0; }
constexpr float wingLength(WingKind kind, size_t guide) { return kind == WingKind::Leather ? kLeatherLength[guide] : kWingFeather[guide]; }

// A wing's shape before it is a pose: the arm's joints, the plane each part of it lies in, and each guide's angles (degrees).
struct WingShape {
    std::array<PoseVec, 4> joint{};
    std::array<PoseTurn, 3> armPlane{};
    std::array<PoseTurn, kWingGuides> plane{};
    std::array<float, kWingGuides> turn{};  // in the plane, from straight back outward
    std::array<float, kWingGuides> roll{};
    std::array<float, kWingGuides> bend{};  // of the outer half, up
    std::array<float, kWingGuides> hook{};  // of the outer half, sideways
    std::array<float, kWingGuides> sag{};   // leather: metres it stands over the wing's plane at its end
    WingKind kind = WingKind::Feather;
};

WingShape wingFlat(const std::array<PoseVec, 4>& joints, const std::array<float, kWingGuides>& turns) {
    WingShape s;
    s.joint = joints;
    s.turn = turns;
    return s;
}

// Spread: gliding. Half: the hand swept back, a fast glide or the middle of the upstroke. Stoop: drawn in for a dive.
const WingShape kWingSpread = wingFlat({{{0.0f, 0.0f, 0.0f}, {0.20f, 0.05f, 0.09f}, {0.68f, 0.0f, 0.22f}, {1.02f, 0.06f, 0.17f}}},
                                       {{-6.0f, 0.0f, 4.0f, 10.0f, 20.0f, 38.0f, 57.0f, 76.0f}});
const WingShape kWingHalf = wingFlat({{{0.0f, 0.0f, 0.0f}, {0.155f, 0.14f, 0.075f}, {0.615f, -0.045f, 0.155f}, {0.865f, 0.195f, 0.115f}}},
                                     {{-6.0f, -1.0f, 3.0f, 8.0f, 14.0f, 23.0f, 33.0f, 43.0f}});
const WingShape kWingStoop = wingFlat({{{0.0f, 0.0f, 0.0f}, {0.10f, 0.19f, 0.055f}, {0.40f, -0.20f, 0.105f}, {0.50f, 0.135f, 0.075f}}},
                                      {{-5.0f, -2.0f, 1.0f, 3.0f, 5.0f, 7.0f, 9.0f, 11.0f}});

WingShape wingOnGround(const std::array<PoseVec, 4>& joints, const std::array<float, kWingGuides>& turns, float tilt,
                       const std::array<float, kWingGuides>& roll, const std::array<float, kWingGuides>& bend, const std::array<float, kWingGuides>& hook) {
    WingShape s = wingFlat(joints, turns);
    s.armPlane.fill(poseX(tilt * kPoseDeg));
    s.plane.fill(poseX(tilt * kPoseDeg));
    s.roll = roll;
    s.bend = bend;
    s.hook = hook;
    return s;
}
const WingShape kWingFolded = wingOnGround({{{0.0f, 0.0f, 0.0f}, {0.075f, 0.100f, -0.090f}, {0.245f, 0.080f, 0.455f}, {0.395f, 0.0f, 0.195f}}},
                                           {{-5.0f, -3.0f, -1.0f, 1.0f, 2.0f, 2.0f, 1.0f, -1.0f}}, -88.0f,
                                           {{-16.0f, -10.0f, -2.0f, 8.0f, 18.0f, 27.0f, 36.0f, 46.0f}}, {{4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 8.0f, 7.0f, 6.0f}},
                                           {{2.0f, 2.0f, 0.0f, -4.0f, -8.0f, -11.0f, -14.0f, -16.0f}});
const WingShape kWingTight = wingOnGround({{{0.0f, 0.0f, 0.0f}, {0.045f, 0.085f, -0.100f}, {0.120f, 0.105f, 0.330f}, {0.235f, 0.060f, 0.080f}}},
                                          {{-9.0f, -7.0f, -5.0f, -4.0f, -3.0f, -2.0f, -1.0f, 0.0f}}, -90.0f,
                                          {{-8.0f, -4.0f, 0.0f, 4.0f, 9.0f, 13.0f, 17.0f, 21.0f}}, {{2.0f, 2.0f, 3.0f, 3.0f, 3.0f, 3.0f, 3.0f, 3.0f}},
                                          {{4.0f, 4.0f, 3.0f, 1.0f, -1.0f, -3.0f, -4.0f, -5.0f}});

// The same for leather: the arm alike, the fingers spread like a bat's; swept back; shut for a dive; hanging shut like an umbrella
// with the skin tucked in between the fingers; and pulled in flat.
WingShape wingLeather(WingShape s, const std::array<float, kWingGuides>& sag) {
    s.kind = WingKind::Leather;
    s.sag = sag;
    return s;
}
const WingShape kLeatherSpread = wingFlat({{{0.0f, 0.0f, 0.0f}, {0.22f, 0.07f, 0.10f}, {0.70f, -0.04f, 0.24f}, {1.02f, 0.02f, 0.20f}}},
                                          {{-10.0f, 2.0f, 14.0f, 27.0f, 40.0f, 54.0f, 66.0f, 78.0f}});
const WingShape kLeatherOpen = wingLeather(kLeatherSpread, {});
const WingShape kLeatherHalf = wingLeather(wingFlat({{{0.0f, 0.0f, 0.0f}, {0.17f, 0.16f, 0.08f}, {0.615f, -0.06f, 0.17f}, {0.865f, 0.14f, 0.125f}}},
                                                    {{-9.0f, -3.0f, 5.0f, 13.0f, 22.0f, 31.0f, 40.0f, 48.0f}}), {});
const WingShape kLeatherStoop = wingLeather(wingFlat({{{0.0f, 0.0f, 0.0f}, {0.10f, 0.21f, 0.06f}, {0.42f, -0.18f, 0.11f}, {0.52f, 0.13f, 0.075f}}},
                                                     {{-7.0f, -4.0f, -1.0f, 2.0f, 5.0f, 8.0f, 10.0f, 12.0f}}),
                                            {{0.02f, 0.03f, -0.03f, 0.03f, -0.03f, 0.03f, -0.02f, 0.0f}});
const WingShape kLeatherFolded = wingLeather(
    wingOnGround({{{0.0f, 0.0f, 0.0f}, {0.070f, 0.110f, -0.100f}, {0.225f, 0.100f, 0.460f}, {0.345f, 0.045f, 0.160f}}},
                 {{-4.0f, -9.0f, -7.0f, -5.0f, -3.0f, -1.0f, 1.0f, -2.0f}}, -88.0f, {{0.0f, 0.0f, 0.0f, 0.0f, 6.0f, 12.0f, 18.0f, 24.0f}},
                 {{2.0f, 3.0f, 3.0f, 4.0f, 4.0f, 4.0f, 4.0f, 3.0f}}, {{2.0f, 3.0f, 2.0f, 0.0f, -3.0f, -6.0f, -8.0f, -10.0f}}),
    {{0.0f, 0.045f, -0.035f, 0.055f, -0.030f, 0.045f, -0.030f, 0.0f}});
const WingShape kLeatherTight = wingLeather(
    wingOnGround({{{0.0f, 0.0f, 0.0f}, {0.045f, 0.085f, -0.100f}, {0.115f, 0.100f, 0.330f}, {0.200f, 0.065f, 0.060f}}},
                 {{-6.0f, -6.0f, -5.0f, -4.0f, -3.0f, -2.0f, -1.0f, -1.0f}}, -90.0f, {{0.0f, 0.0f, 0.0f, 0.0f, 3.0f, 6.0f, 9.0f, 12.0f}},
                 {{2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f}}, {{3.0f, 3.0f, 2.0f, 1.0f, -1.0f, -2.0f, -3.0f, -4.0f}}),
    {{0.0f, 0.020f, -0.025f, 0.025f, -0.025f, 0.020f, -0.020f, 0.0f}});

// Between two shapes, each part as far as it says: the arm's parts keep their length on the way.
WingShape wingMix(const WingShape& a, const WingShape& b, const std::array<float, 3>& arm, const std::array<float, kWingGuides>& guide) {
    WingShape s;
    s.kind = a.kind;
    for (size_t i = 0; i < 3; ++i) {
        const float t = arm[i];
        const PoseVec da = a.joint[i + 1] - a.joint[i];
        const PoseVec db = b.joint[i + 1] - b.joint[i];
        const float la = poseLen(da);
        const float lb = poseLen(db);
        const PoseTurn way = poseBlend(PoseTurn{}, poseSwing(da, db), t);
        s.joint[i + 1] = s.joint[i] + poseUnit(way.turn(da)) * poseMix(la, lb, t);
        s.armPlane[i] = poseBlend(a.armPlane[i], b.armPlane[i], t);
    }
    for (size_t g = 0; g < kWingGuides; ++g) {
        const float t = guide[g];
        s.plane[g] = poseBlend(a.plane[g], b.plane[g], t);
        s.turn[g] = poseMix(a.turn[g], b.turn[g], t);
        s.roll[g] = poseMix(a.roll[g], b.roll[g], t);
        s.bend[g] = poseMix(a.bend[g], b.bend[g], t);
        s.hook[g] = poseMix(a.hook[g], b.hook[g], t);
        s.sag[g] = poseMix(a.sag[g], b.sag[g], t);
    }
    return s;
}

WingShape wingMix(const WingShape& a, const WingShape& b, float t) {
    std::array<float, 3> arm{};
    std::array<float, kWingGuides> guide{};
    arm.fill(t);
    guide.fill(t);
    return wingMix(a, b, arm, guide);
}

PoseTurn wingFrame(const PoseVec& along, const PoseVec& up) {
    const PoseVec y = poseUnit(along);
    const PoseVec z = poseUnit(up - y * poseDot(up, y));
    return poseAxes(poseCross(y, z), y, z);
}

void wingBones(const WingShape& s, WingPose& out) {
    const PoseVec up{0.0f, 0.0f, 1.0f};
    for (size_t i = 0; i < 3; ++i) {
        out.at[i] = s.joint[i];
        out.turn[i] = wingFrame(s.joint[i + 1] - s.joint[i], s.armPlane[i].turn(up));
    }
    for (size_t g = 0; g < kWingGuides; ++g) {
        const WingSeat& seat = s.kind == WingKind::Leather ? kLeatherSeats[g] : kWingSeats[g];
        const auto arm = static_cast<size_t>(seat.arm);
        PoseVec root = s.joint[arm] + (s.joint[arm + 1] - s.joint[arm]) * seat.along;
        const float a = s.turn[g] * kPoseDeg;
        const PoseVec ahead = s.plane[g].turn(PoseVec{std::sin(a), std::cos(a), 0.0f});
        const PoseTurn r = poseAbout(ahead, s.roll[g] * kPoseDeg) * wingFrame(ahead, s.plane[g].turn(up));
        PoseVec half = root + ahead * (wingLength(s.kind, g) * 0.5f);
        if (s.kind == WingKind::Leather) {
            const PoseVec over = r.turn(up) * s.sag[g];
            root = root + over * (leatherSkin(g) ? kLeatherRootSag : 0.0f);
            half = half + over;
        }
        out.at[3 + g] = root;
        out.turn[3 + g] = r;
        out.at[3 + kWingGuides + g] = half;
        out.turn[3 + kWingGuides + g] =
            poseAbout(r.turn(up), -s.hook[g] * kPoseDeg) * poseAbout(r.turn(PoseVec{1.0f, 0.0f, 0.0f}), s.bend[g] * kPoseDeg) * r;
    }
}

// The arm and each guide turned about the shoulder: `up[i]` radians the parts are raised, `nose` how far the plane is tipped
// (positive: the trailing edge up), more so toward the tip by `twist`.
void wingRaise(WingShape& s, const std::array<float, 3>& up, float nose, float twist) {
    std::array<PoseVec, 4> joint{};
    for (size_t i = 0; i < 3; ++i) {
        const PoseTurn part = poseX(nose) * poseY(-up[i]);
        joint[i + 1] = joint[i] + part.turn(s.joint[i + 1] - s.joint[i]);
        s.armPlane[i] = part;
    }
    for (size_t g = 0; g < kWingGuides; ++g) {
        const float out = static_cast<float>(g) / static_cast<float>(kWingGuides - 1);
        // Between the arm's parts the plane goes over smoothly.
        const float raised = out < 0.4f ? poseMix(up[0], up[1], out / 0.4f) : poseMix(up[1], up[2], (out - 0.4f) / 0.6f);
        s.plane[g] = poseX(nose + twist * out) * poseY(-raised);
    }
    s.joint = joint;
}

// ---- The soft beat: a wave that starts at the shoulder and runs out to the tips ----

// Beats a second drawn softly: gliding, and what full strength adds.
constexpr float kSoftBeat = 1.05f;
constexpr float kSoftBeatFlap = 0.80f;
// The down stroke takes 55% of the beat: how far the even turn is held back for it, radians.
constexpr float kSoftLean = 0.157f;
// How far behind the shoulder the tip is, radians; and how far each moves, times the stroke.
constexpr float kSoftBehind = 1.45f;
constexpr float kSoftRoot = 0.48f;
constexpr float kSoftTip = 1.12f;
constexpr float kSkinOverTail = 0.18f;  // radians over level the inner hind edge of a leather wing keeps with a tail under it
// The stroke goes further up than down, so that the feathers clear her arms, her legs and what she holds.
constexpr float kSoftHigh = 0.24f;
// Where each of the arm's three parts is on the way out to the tip.
constexpr std::array<float, 3> kSoftParts{0.12f, 0.42f, 0.74f};

// Where a place `out` of the way along the wing (0 the shoulder, 1 the tip) is in its beat.
struct SoftBeat {
    float turn = 0.0f;    // radians, 0 at the top of the stroke
    float effort = 0.0f;

    SoftBeat behind(float radians) const { return SoftBeat{turn - radians, effort}; }
    float high() const { return std::cos(turn) * effort; }  // 1 at the top, -1 at the bottom
    float push() const { return std::sin(turn) * effort; }  // 1 going down, -1 going up
    // Going down and going up, each swelling and fading without a corner.
    float down() const { return half(std::sin(turn)); }
    float rise() const { return half(-std::sin(turn)); }

private:
    float half(float s) const { return 0.25f * (1.0f + s) * (1.0f + s) * effort; }
};

SoftBeat softBeatAt(float beat, float effort) {
    const float even = 2.0f * kPosePi * beat;
    return SoftBeat{even - kSoftLean * (1.0f - std::cos(even)), effort};
}

float softBehind(float out) { return kSoftBehind * out * (0.6f + 0.4f * out); }

// wingRaise for the soft beat: every part and every guide at its own moment of the wave. `rest` is how the parts are raised
// without a beat, as wingRaise has them; `nose` the plane's tip without one.
// `behind` and `tip`: FlightSwing's.
void wingWave(WingShape& s, const std::array<float, 3>& rest, const SoftBeat& beat, float stroke, float nose, float behind, float tip) {
    const auto raised = [&](float out) {
        return stroke * poseMix(kSoftRoot, kSoftTip, out) * beat.behind(softBehind(out) * behind).high() + tip * out * out;
    };
    // Down: the leading edge dips. Up: the other way, and more of both toward the tip.
    const auto tipped = [&](float out) {
        const SoftBeat here = beat.behind(softBehind(out) * behind);
        return nose + here.down() * (0.17f + 0.13f * out) - here.rise() * (0.21f + 0.15f * out);
    };
    std::array<PoseVec, 4> joint{};
    for (size_t i = 0; i < 3; ++i) {
        const PoseTurn part = poseX(tipped(kSoftParts[i])) * poseY(-(rest[i] + raised(kSoftParts[i])));
        joint[i + 1] = joint[i] + part.turn(s.joint[i + 1] - s.joint[i]);
        s.armPlane[i] = part;
    }
    for (size_t g = 0; g < kWingGuides; ++g) {
        const float out = static_cast<float>(g) / static_cast<float>(kWingGuides - 1);
        const float held = out < 0.4f ? poseMix(rest[0], rest[1], out / 0.4f) : poseMix(rest[1], rest[2], (out - 0.4f) / 0.6f);
        s.plane[g] = poseX(tipped(out)) * poseY(-(held + raised(out)));
    }
    s.joint = joint;
}

}  // namespace

float softBeat(float beat, float flap, float seconds) {
    const float next = beat + (kSoftBeat + kSoftBeatFlap * poseClamp(flap, 0.0f, 1.0f)) * std::max(0.0f, seconds);
    return next - std::floor(next);
}

const char* poseBoneName(int bone) { return bone >= 0 && bone < kPoseBones ? kPoseRig[bone].name : ""; }
int poseBoneParent(int bone) { return bone >= 0 && bone < kPoseBones ? kPoseRig[bone].parent : -1; }
PoseVec FlightPoser::jointAtRest(int bone) { return bone >= 0 && bone < kPoseBones ? kPoseRig[bone].at : PoseVec{}; }

PoseTurn PoseTurn::operator*(const PoseTurn& o) const {
    return PoseTurn{w * o.x + x * o.w + y * o.z - z * o.y, w * o.y - x * o.z + y * o.w + z * o.x, w * o.z + x * o.y - y * o.x + z * o.w,
                    w * o.w - x * o.x - y * o.y - z * o.z};
}

PoseVec PoseTurn::turn(const PoseVec& v) const {
    const PoseVec u{x, y, z};
    const PoseVec t = poseCross(u, v) * 2.0f;
    return v + t * w + poseCross(u, t);
}

// A piece of motion capture (tools/harpy/flight_clips.py): each bone's turn against its parent.
struct FlightPoser::Take {
    float rate = 30.0f;
    float from = 0.0f;
    size_t frames = 0;
    std::array<std::vector<PoseVec>, kPoseBones> bones;  // rotation vectors, radians

    PoseTurn at(int bone, float seconds) const {
        const std::vector<PoseVec>& keys = bones[static_cast<size_t>(bone)];
        if (keys.empty()) {
            return PoseTurn{};
        }
        const float f = poseClamp((seconds - from) * rate, 0.0f, static_cast<float>(keys.size() - 1));
        const size_t i = std::min(static_cast<size_t>(f), keys.size() - 1);
        const size_t j = std::min(i + 1, keys.size() - 1);
        const PoseVec v = keys[i] + (keys[j] - keys[i]) * (f - static_cast<float>(i));
        return poseAbout(v, poseLen(v));
    }
};

FlightPoser::FlightPoser(const DefDatabase& defs) {
    const auto load = [&defs](const char* name) {
        auto take = std::make_unique<Take>();
        const Def* def = defs.find("FlightClips", name);
        if (def == nullptr) {
            return take;
        }
        take->rate = std::max(1.0f, static_cast<float>(def->number("rate", 30.0)));
        take->from = static_cast<float>(def->number("from", 0.0));
        for (int b = 0; b < kPoseBones; ++b) {
            const std::string path = std::string("bones.") + kPoseRig[b].name;
            std::vector<PoseVec>& keys = take->bones[static_cast<size_t>(b)];
            for (size_t i = 0; i + 2 < def->count(path.c_str()); i += 3) {
                const auto axis = [&](size_t k) { return static_cast<float>(def->numberAt(path.c_str(), i + k)) * kPoseDeg; };
                keys.push_back(PoseVec{axis(0), axis(1), axis(2)});
            }
            take->frames = std::max(take->frames, keys.size());
        }
        return take;
    };
    kick_ = load("Flight_Kick");
    swing_ = load("Flight_Blow");
}

FlightPoser::~FlightPoser() = default;

const WingPose& FlightPoser::wingAtRest(WingKind kind) {
    static const std::array<WingPose, 2> rest = [] {
        std::array<WingPose, 2> p;
        wingBones(kWingSpread, p[0]);
        wingBones(kLeatherOpen, p[1]);
        return p;
    }();
    return rest[kind == WingKind::Leather ? 1 : 0];
}

const char* wingBoneName(int bone) {
    static constexpr const char* kNames[kWingBones] = {"wing_01", "wing_02", "wing_03", "quill_0", "quill_1", "quill_2", "quill_3", "quill_4", "quill_5", "quill_6", "quill_7",
                                                      "quilltip_0", "quilltip_1", "quilltip_2", "quilltip_3", "quilltip_4", "quilltip_5", "quilltip_6", "quilltip_7"};
    return bone >= 0 && bone < kWingBones ? kNames[bone] : "";
}

void FlightPoser::foldedWing(float tight, WingPose& out, WingKind kind) {
    const bool leather = kind == WingKind::Leather;
    wingBones(wingMix(leather ? kLeatherFolded : kWingFolded, leather ? kLeatherTight : kWingTight, poseClamp(tight, 0.0f, 1.0f)), out);
}

void FlightPoser::foldedWing(const WingFold& fold, WingPose& out, WingKind kind) {
    const bool leather = kind == WingKind::Leather;
    static_assert(std::tuple_size_v<decltype(WingFold::guide)> == kWingGuides);
    WingFold tight;
    WingFold open;
    bool opens = false;
    const auto split = [&opens](const auto& from, auto& in, auto& away) {
        for (size_t i = 0; i < from.size(); ++i) {
            in[i] = poseClamp(from[i], 0.0f, 1.0f);
            away[i] = poseClamp(-from[i], 0.0f, 1.0f);
            opens = opens || away[i] > 0.0f;
        }
    };
    split(fold.arm, tight.arm, open.arm);
    split(fold.guide, tight.guide, open.guide);
    WingShape shape = wingMix(leather ? kLeatherFolded : kWingFolded, leather ? kLeatherTight : kWingTight, tight.arm, tight.guide);
    if (opens) {
        shape = wingMix(shape, leather ? kLeatherHalf : kWingHalf, open.arm, open.guide);
    }
    wingBones(shape, out);
}

float FlightPoser::guideLength(int guide, WingKind kind) { return guide >= 0 && guide < kWingGuides ? wingLength(kind, static_cast<size_t>(guide)) : 0.0f; }

namespace {

// From the wrist to the end of the hand: the last guide sits there.
float wingHandLength(const WingPose& wing) { return poseLen(wing.at[2 + kWingGuides] - wing.at[2]); }

}  // namespace

void FlightPoser::packWing(const WingPack& pack, WingPose& wing) {
    const float length = poseClamp(pack.length, 0.05f, 1.0f);
    const auto drop = [&pack](PoseVec v) { return PoseVec{v.x, v.y, v.z > 0.0f ? v.z * pack.rise : v.z}; };
    // The arm's bones keep on reaching each other's joints. The elbow comes in to the back, or it stands out as a stub.
    const PoseVec hand = wing.at[2] + wing.turn[2].turn(PoseVec{0.0f, wingHandLength(wing), 0.0f});
    const std::array<PoseVec, 4> joint{wing.at[0], wing.at[1], wing.at[2], hand};
    std::array<PoseVec, 4> to;
    for (size_t i = 0; i < 4; ++i) {
        to[i] = drop(i == 1 ? joint[0] + (joint[1] - joint[0]) * pack.elbow : joint[i]);
    }
    constexpr std::array<float, 3> kThin{1.0f, 0.65f, 0.25f};
    for (size_t i = 0; i < 3; ++i) {
        const PoseVec was = joint[i + 1] - joint[i];
        const PoseVec now = to[i + 1] - to[i];
        wing.turn[i] = poseSwing(was, now) * wing.turn[i];
        wing.drawn[i] = 1.0f - poseLen(now) / std::max(1.0e-4f, poseLen(was));
        wing.thin[i] = pack.thin * kThin[i];
        wing.at[i] = to[i];
    }
    for (size_t g = 0; g < kWingGuides; ++g) {
        const size_t quill = 3 + g;
        const size_t tip = quill + kWingGuides;
        const float mine = poseMix(1.0f, length, poseClamp(pack.slid[g], 0.0f, 1.0f));
        // The outer half goes up under the inner one, so that a feather gets shorter without looking squashed; the end is where it
        // would be anyway.
        const float shown = poseMix(1.0f, mine, pack.squash);
        const float slide = std::max(0.0f, 2.0f * mine - shown);
        const PoseVec along = (wing.at[tip] - wing.at[quill]) * slide;
        const auto arm = static_cast<size_t>(kWingSeats[g].arm);
        wing.at[quill] = to[arm] + (to[arm + 1] - to[arm]) * kWingSeats[g].along;
        wing.at[tip] = wing.at[quill] + along;
        wing.drawn[quill] = wing.drawn[tip] = 1.0f - std::min(shown, 2.0f * mine);
    }
    for (size_t i = 0; i < kWingBones; ++i) {
        wing.at[i] = PoseVec{wing.at[i].x * pack.across, wing.at[i].y * pack.flat, wing.at[i].z};
    }
}

namespace {

// Where the ankles are, from under the hips, when it stands: this far to the side and more with longer legs, and behind.
constexpr float kStandApart = 0.120f;
constexpr float kStandLegs = 0.067f;
constexpr float kStandBehind = 0.025f;

// Bends a leg so that its ankle comes to `ankle` (from the hips), the knee to the leg's own front, the foot turned as it was.
void poseReach(FlightPose& pose, int thigh, const std::array<float, 2>& legs, PoseVec& ankle) {
    const auto up = static_cast<size_t>(thigh);
    const PoseVec hip = pose.bone[0].turn(kPoseRig[up].at - kPoseRig[0].at);
    const PoseVec upper = pose.bone[up].turn(kPoseRig[up + 1].at - kPoseRig[up].at) * legs[0];
    const PoseVec shin = pose.bone[up + 1].turn(kPoseRig[up + 2].at - kPoseRig[up + 1].at) * legs[1];
    const float a = poseLen(upper);
    const float b = poseLen(shin);
    const PoseVec to = ankle - hip;
    const float far = poseClamp(poseLen(to), 0.3f * (a + b), 0.9995f * (a + b));
    const PoseVec way = poseUnit(to);
    ankle = hip + way * far;
    const float along = (a * a - b * b + far * far) / (2.0f * far);
    const PoseVec front = pose.bone[up].turn(PoseVec{0.0f, -1.0f, 0.0f}) + pose.bone[up + 1].turn(PoseVec{0.0f, -1.0f, 0.0f});
    const PoseVec knee = way * along + poseUnit(front - way * poseDot(front, way)) * std::sqrt(std::max(0.0f, a * a - along * along));
    pose.bone[up] = poseSwing(upper, knee) * pose.bone[up];
    pose.bone[up + 1] = poseSwing(shin, way * far - knee) * pose.bone[up + 1];
}

}  // namespace

namespace {

// Where a way lies seen from a turned chest: radians up from straight ahead of it, and round to its left.
struct PoseAim {
    float up = 0.0f;
    float left = 0.0f;
};
PoseAim poseAimFrom(const PoseTurn& chest, const PoseVec& at) {
    const PoseVec d = chest.back().turn(at);
    const float flat = std::sqrt(d.x * d.x + d.y * d.y);
    return PoseAim{std::atan2(d.z, flat), std::atan2(d.x, -d.y) * poseEase(flat, 0.10f, 0.50f)};
}

constexpr float kPoseAimReach = 1.30f;  // radians off straight before the chest at which arms can still hold a weapon to the eye

// The arms bring the weapon up before the eye, whichever way the body lies. The bones above them are made.
constexpr float kBowSlant = 0.5f;

// From one turn to another at an even pace: a hand that comes round by half a turn doesn't do it all in the middle.
PoseTurn poseEven(const PoseTurn& a, const PoseTurn& b, float t) {
    const PoseTurn way = a.back() * b;
    const float sign = way.w < 0.0f ? -1.0f : 1.0f;
    const PoseVec axis{way.x * sign, way.y * sign, way.z * sign};
    const float size = poseLen(axis);
    return size < 1.0e-4f ? poseBlend(a, b, t) : a * poseAbout(axis * (1.0f / size), 2.0f * std::atan2(size, way.w * sign) * t);
}

void poseAimArms(const FlightPoseIn& in, float aim, FlightPose& out) {
    const PoseTurn& chest = out.bone[static_cast<size_t>(PoseBone::Spine3)];
    const PoseVec before = chest.turn(PoseVec{0.0f, -1.0f, 0.0f});
    const PoseVec wants = poseUnit(in.aimAt);
    const float off = std::acos(poseClamp(poseDot(before, wants), -1.0f, 1.0f));
    out.aimWay = off > kPoseAimReach ? poseUnit(poseBlend(PoseTurn{}, poseSwing(before, wants), kPoseAimReach / off).turn(before)) : wants;
    const PoseVec& way = out.aimWay;
    // Up for the weapon is toward its head, or its back where its head is where it aims.
    PoseVec top = chest.turn(PoseVec{0.0f, 1.0f, 1.0f});
    if (in.aims == FlightAimKind::Bow) {
        // A bow is held aslant, across its legs and not along them: its lower end goes by beside the knees. Level with it, upright, clear of the wings.
        const PoseVec legs = out.bone[0].turn(PoseVec{0.0f, 0.0f, -1.0f});
        const PoseVec across = poseCross(way, legs);
        const float slant = kBowSlant * poseEase(poseDot(way, legs), -0.15f, 0.45f);
        top = poseUnit(top) * 0.5f + across * (poseDot(across, top) < 0.0f ? -slant : slant);
    }
    out.aimUp = poseUnit(top - way * poseDot(top, way));
    const PoseVec& up = out.aimUp;
    const PoseVec right = poseCross(way, up);
    const auto shoulderAt = [&](size_t clavicle) {
        return chest.turn(kPoseRig[clavicle].at - kPoseRig[3].at) + out.bone[clavicle].turn(kPoseRig[clavicle + 1].at - kPoseRig[clavicle].at);
    };
    const PoseVec left0 = shoulderAt(6);
    const PoseVec right0 = shoulderAt(14);
    const auto lay = [&](int side, const PoseVec& from, const PoseVec& wrist, const PoseVec& elbow, const PoseVec& palm, const PoseVec& fingers) {
        std::array<PoseTurn, 3> arm;
        armsReach(side, from, wrist, elbow, palm, fingers, arm[0], arm[1], arm[2]);
        const size_t first = side == 0 ? 7 : 15;
        // Joint by joint, each against the one before it: the elbow never takes the long way round.
        PoseTurn was;
        PoseTurn is;
        for (size_t i = 0; i < 3; ++i) {
            PoseTurn& bone = out.bone[first + i];
            const PoseTurn old = bone;
            const PoseTurn loose = i == 0 ? old : was.back() * old;
            const PoseTurn held = i == 0 ? arm[0] : arm[i - 1].back() * arm[i];
            bone = i == 0 ? poseEven(loose, held, aim) : is * poseEven(loose, held, aim);
            was = old;
            is = bone;
        }
    };
    if (in.aims == FlightAimKind::Bow) {
        lay(0, left0, left0 + way * 0.425f, right * -1.0f - up * 0.4f, right, way);
        // The string drawn to the cheek, the elbow behind it.
        lay(1, right0, right0 + way * 0.10f + up * 0.09f - right * 0.10f, right - way * 0.5f + up * 0.2f, right * -1.0f - way * 0.2f, way - right * 0.6f);
        return;
    }
    if (in.aims == FlightAimKind::Pistol) {
        lay(1, right0, right0 + way * 0.385f + up * 0.06f - right * 0.10f, right * 0.6f - up, right * -1.0f, way);
        return;
    }
    const PoseVec grip = right0 + way * 0.215f - up * 0.045f - right * 0.035f;
    lay(1, right0, grip, right * 0.7f - up, right * -1.0f, way + up * 0.25f);
    lay(0, left0, grip + way * 0.17f + up * 0.02f, up * -1.0f - right * 0.3f, up * 0.8f + right * 0.6f, way + right * 0.35f);
}

}  // namespace

void FlightPoser::pose(const FlightPoseIn& in, FlightPose& out) const {
    // How much of a strike it is now: the body comes round for it, the blow falls, the body goes back to flying.
    const bool feet = in.attack == FlightAttack::Talons || in.attack == FlightAttack::Grab;
    const bool blade = in.attack == FlightAttack::Weapon;
    const float strike = feet || blade ? poseEase(in.blow, in.swing.on ? -0.95f : -0.80f, -0.38f) * (1.0f - poseEase(in.blow, 0.14f, in.swing.on ? 1.0f : 0.75f)) : 0.0f;
    const float prone = poseEase(in.pitch, 0.3f, 1.25f);
    const FlightSwing& swing = in.swing;
    const float landing = swing.on ? swing.landing : in.phase == FlightPhase::Land ? poseEase(4.0f - in.lift, 0.0f, 3.0f) * (1.0f - prone * 0.6f) : 0.0f;
    const float grounded = 1.0f - poseEase(in.lift, 0.0f, 0.9f);  // the feet are where the ground is
    const bool leaping = in.phase == FlightPhase::TakeOff;
    const float crouch = swing.on ? swing.crouch : leaping ? poseEase(in.seconds, 0.0f, 0.22f) * (1.0f - poseEase(in.seconds, 0.24f, 0.38f)) : 0.0f;
    const float thrust = swing.on ? swing.thrust : leaping ? poseEase(in.seconds, 0.24f, 0.36f) * (1.0f - poseEase(in.seconds, 0.50f, 0.95f)) : 0.0f;
    const float carries = poseClamp(in.carries, 0.0f, 1.0f);
    // Somebody in its arms: it goes down on its knees for them, and flies more upright with them against its chest.
    const float holds = poseClamp(in.holds, 0.0f, 1.0f);
    const float hugs = poseEase(holds, 0.0f, 0.30f);
    const float stoops = poseEase(holds, 0.0f, kHoldTouch + 0.04f) * (1.0f - poseEase(holds, kHoldRises, 1.0f));

    // The beat: down in a little over half of it, up in the rest with the hand drawn in.
    const float b = in.beat - std::floor(in.beat);
    const float round = b < 0.55f ? 0.5f * b / 0.55f : 0.5f + 0.5f * (b - 0.55f) / 0.45f;
    const float effort = std::pow(poseClamp(in.flap, 0.0f, 1.0f), 0.7f);
    const float wave = std::cos(2.0f * kPosePi * round);
    const float down = std::max(0.0f, std::sin(2.0f * kPosePi * round)) * effort;
    const float rise = std::max(0.0f, -std::sin(2.0f * kPosePi * round)) * effort;
    // The soft flight, and how loose the body hangs in it: not in a blow, a leap or a landing.
    const SoftBeat soft = softBeatAt(b, effort);
    const float busy = std::max(std::max(strike, landing), std::max(std::max(crouch, thrust), grounded));
    const float loose = in.soft ? 1.0f - busy : 0.0f;
    const float push = in.soft ? soft.push() : down - rise;  // the body sinks into the up stroke and is carried by the down stroke
    const auto drift = [&](float rate, float from) { return std::sin(in.time * rate + from); };

    // ---- The trunk ----
    float lean = in.pitch - in.slope * prone * 0.9f;
    lean = poseMix(lean, swing.on ? 0.14f - 0.26f * (1.0f - grounded) : 0.10f, landing);  // fluid: it leans back into the brake, then comes up over its feet
    lean = poseMix(lean, blade ? 0.95f : (in.attack == FlightAttack::Grab ? 0.36f : 0.40f), strike);
    lean = poseMix(lean, std::min(lean, 1.05f), carries);
    lean = poseMix(lean, std::min(lean, 0.62f), hugs);
    lean = poseMix(lean, 0.03f, swing.stand * (1.0f - hugs));
    lean = poseMix(lean, -0.05f, 0.6f * hugs * grounded);  // the weight in front of it leans it back a little
    lean += 0.95f * stoops;
    if (in.from != nullptr && in.from->on && !in.from->eased) {
        // Bent further over to reach whoever it eases onto their back, the more so if it had to step away from them; before a big
        // body on its side it stays more upright.
        const float big = poseClamp(in.held.size * in.held.girth / std::max(0.2f, in.self.size) - 1.2f, 0.0f, 1.0f);
        lean += ((0.10f + 0.9f * in.from->room()) * (1.0f - big) - 0.45f * big) * poseEase(holds, 0.4f * kHoldTouch, 1.2f * kHoldTouch) * (1.0f - poseEase(holds, 0.8f * kHoldFlat, 1.2f * kHoldFlat)) * grounded;
    }
    // Aiming, the whole body helps: the hips come up for a target ahead, the back bends and turns the chest to it, the head looks
    // along the weapon, and the arms do the rest.
    const float aim = poseClamp(in.aim, 0.0f, 1.0f) * (1.0f - strike) * (1.0f - hugs) * (1.0f - landing);
    if (aim > 0.0f) {
        const float ahead = std::atan2(in.aimAt.z, std::max(0.0f, -in.aimAt.y)) + lean;  // over where its chest looks
        lean -= aim * poseClamp(0.6f * (ahead - 0.35f), 0.0f, 0.50f) * poseEase(-in.aimAt.y, -0.2f, 0.5f);
        lean += aim * poseClamp(0.9f * (-ahead - 0.15f), 0.0f, 0.60f);  // hanging upright over them: its legs go back out of the way
    }
    lean = lean + 0.62f * crouch - 0.10f * thrust + 0.38f * swing.touch;
    const auto take = [&](const Take& t, PoseBone bone, float share) { return poseBlend(PoseTurn{}, t.at(poseAt(bone), in.blow), share * strike); };
    const Take& clip = blade ? *swing_ : *kick_;
    std::array<PoseTurn, kPoseBones> local{};
    local[0] = poseY(-in.bank + swing.tilt) * poseX(lean) * take(clip, PoseBone::Pelvis, blade ? 0.35f : 0.8f);
    const float arch = -0.10f * prone + 0.045f * (down - rise) + 0.12f * crouch + 0.05f * landing;
    // Loose, each beat runs down the back from the wings, and the hips swing out of a turn under the chest.
    const float outside = 0.30f * poseClamp(in.swing.on ? in.swing.bank : in.bank, -0.9f, 0.9f) * loose;
    if (in.soft) {
        local[0] = local[0] * poseY(-outside) * poseX(-0.05f * soft.behind(1.5f).push() * loose);
        if (swing.knocked != 0.0f) {
            local[0] = poseY(-swing.knocked) * local[0] * poseX(0.5f * std::fabs(swing.knocked)) * poseZ(0.6f * swing.knocked);
        }
    }
    float behind = 1.1f;
    for (const PoseBone bone : {PoseBone::Spine1, PoseBone::Spine2, PoseBone::Spine3}) {
        const float held = -0.10f * prone * (1.0f - 0.55f * loose) + 0.12f * crouch + 0.05f * landing;
        const float bent = in.soft ? held + poseMix(0.045f, 0.065f, loose) * soft.behind(behind * loose).push() : arch;
        behind -= 0.45f;
        local[static_cast<size_t>(bone)] = poseX(bent * (1.0f - strike)) * take(clip, bone, blade ? 1.0f : 0.7f);
        if (in.soft) {
            local[static_cast<size_t>(bone)] = poseY(outside / 3.0f + 0.12f * swing.knocked) * local[static_cast<size_t>(bone)] * poseZ(swing.twist / 3.0f) * poseX(swing.bow / 3.0f);
        }
    }
    float aimTurn = 0.0f;  // radians the back has turned the chest to its left for its aim
    if (aim > 0.0f) {
        const PoseAim to = poseAimFrom(local[0] * local[1] * local[2] * local[3], in.aimAt);
        // A long gun and a bow are held side on, the left shoulder ahead.
        aimTurn = aim * poseClamp(0.55f * to.left - (in.aims == FlightAimKind::Pistol ? 0.0f : 0.30f), -0.75f, 0.60f);
        const float bends = aim * poseClamp(0.75f * to.up, -0.30f, 0.60f);
        for (size_t i = 1; i < 4; ++i) {
            local[i] = local[i] * poseX(-bends / 3.0f) * poseZ(aimTurn / 3.0f);
        }
    }
    // It looks where it goes; before a blow, at whom it is for.
    const PoseTurn chest = local[0] * local[1] * local[2] * local[3];
    const PoseVec faced = poseY(-in.bank).back().turn(chest.turn(PoseVec{0.0f, -1.0f, 0.0f}));
    const float chestLean = std::atan2(-faced.z, -faced.y);
    const float look = poseMix(poseMix(0.12f - in.slope * 0.75f, swing.look, swing.sees), 0.55f, strike);
    const float nod = poseClamp(look - chestLean, -1.25f, 0.45f + 0.20f * swing.sees);
    // The head keeps still while the shoulders turn and the hips tip under it.
    local[4] = poseZ(-0.45f * swing.twist) * poseY(-0.4f * swing.tilt) * poseX(nod * 0.45f);
    local[5] = poseZ(-0.45f * swing.twist) * poseY(-0.4f * swing.tilt) * poseX(nod * 0.55f);

    if (aim > 0.0f) {
        const PoseAim eyes = poseAimFrom(chest, in.aimAt);
        const PoseTurn half = poseZ(0.5f * poseClamp(eyes.left, -1.25f, 1.25f)) * poseX(-0.5f * poseClamp(eyes.up, -0.7f, 1.25f));
        local[4] = poseBlend(local[4], half, aim);
        local[5] = poseBlend(local[5], half, aim);
    }

    // What the toes do: closed in flight, wide open before a blow, shut on whom it holds; the fluid flight has them by themselves
    // near the ground.
    for (size_t side = 0; side < 2; ++side) {
        for (size_t k = 0; k < static_cast<size_t>(kPoseToes); ++k) {
            float shut = swing.on ? poseMix(0.72f, 0.78f, prone) : poseMix(0.35f, 0.6f, prone);
            if (swing.toes) {
                shut = swing.toe[side][k];
            } else if (!swing.on) {
                shut = poseMix(shut, 0.0f, std::max(crouch, grounded));
                shut = poseMix(shut, -0.7f, landing);
            }
            if (feet) {
                const float grips = in.attack == FlightAttack::Grab ? 0.95f : 0.55f;
                shut = poseMix(shut, poseMix(-1.0f, grips, poseEase(in.blow, -0.02f, 0.10f)), strike);
            }
            out.toe[side][k] = poseMix(shut, 0.95f, carries);
        }
    }

    const float tailed = poseClamp(in.tail, 0.0f, 1.0f);
    // ---- The legs: trailing, hanging, reaching for the ground, or kicking as somebody really did ----
    std::array<float, 2> pitched{};  // how far each heel is over its toes
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;
        const size_t thigh = side == 0 ? 10 : 18;
        const float sway = 0.07f * std::sin(2.0f * kPosePi * b - 1.1f + 0.35f * way) * effort;
        float hip = poseMix(-0.42f + 0.10f * way, 0.10f + 0.05f * way, prone) + sway;
        float knee = poseMix(0.85f - 0.12f * way, 0.30f + 0.09f * way, prone) - 0.5f * sway;
        float ankle = poseMix(0.60f, 1.00f, prone);
        float wide = 0.02f + 0.05f * (1.0f - prone);
        if (loose > 0.0f) {
            // They hang from the hips, one lower than the other, and each joint follows the one above it a little later.
            const float later = 0.30f * way;
            const float hipLoose = poseMix(-0.34f + 0.13f * way, -0.27f + 0.05f * way, prone) + 0.09f * soft.behind(1.9f + later).push() + 0.035f * drift(0.9f, 1.3f * way);
            const float kneeLoose = poseMix(0.92f - 0.16f * way, 0.32f + 0.06f * way, prone) + 0.10f * soft.behind(2.8f + later).push() + 0.05f * drift(0.7f, 2.0f + way);
            const float ankleLoose = poseMix(0.55f, 0.82f, prone) + 0.12f * soft.behind(3.6f + later).push() + 0.05f * drift(1.1f, 0.6f * way);
            hip = poseMix(hip, hipLoose + in.swing.legs - tailed * (0.24f * prone + 0.25f * poseEase(in.pitch, 0.80f, 1.25f)), loose);  // the tail lies over and between them
            knee = poseMix(knee, kneeLoose - 0.4f * in.swing.legs, loose);
            ankle = poseMix(ankle, ankleLoose, loose);
            wide = poseMix(wide, 0.045f + 0.03f * (1.0f - prone) + 0.09f * tailed * prone + 0.012f * drift(0.6f, way), loose);
        }
        const auto toward = [&](float h, float k, float a, float w, float t) {
            hip = poseMix(hip, h, t);
            knee = poseMix(knee, k, t);
            ankle = poseMix(ankle, a, t);
            wide = poseMix(wide, w, t);
        };
        toward(-0.62f - 0.4f * poseClamp(lean, 0.0f, 1.0f), 0.62f, 0.45f, 0.09f, carries);
        if (swing.on) {
            // The legs swing forward to meet the ground, one a little before the other, and are under it when they take the weight.
            const float ahead = 1.0f - grounded;
            toward(poseMix(-0.40f, -0.95f, ahead) + 0.09f * way * ahead, poseMix(0.72f, 0.58f, ahead), poseMix(0.0f, 0.12f, ahead), 0.07f, landing);
            toward(-0.04f, 0.08f, 0.0f, 0.03f, swing.stand);
            toward(-0.88f - 0.04f * way, 1.38f, 0.0f, 0.08f + 0.06f * tailed, swing.touch);
            hip -= 0.30f * std::fabs(swing.knocked);
            knee += 0.55f * std::fabs(swing.knocked) + poseClamp(-2.0f * swing.bob, -0.1f, 0.25f) * carries;
        } else {
            toward(-0.85f + 0.06f * way, 0.62f, 0.05f, 0.07f, landing);
        }
        toward(-1.25f, 1.85f, 0.0f, 0.10f, crouch);
        toward(-1.55f - 0.10f * way, 2.05f, 0.0f, 0.16f, stoops);
        if (crouch > 0.0f) {
            ankle = poseMix(ankle, 1.25f - 1.85f - lean, crouch);  // the soles flat on the ground
        }
        toward(0.12f, 0.10f, 1.05f, 0.03f, thrust);
        if (swing.on) {
            // The feet hang from the ankles until they touch, whatever the legs do over them, and then lie down flat.
            const auto foot = static_cast<size_t>(side);
            ankle = poseMix(ankle, swing.heel[foot] - (hip + knee + lean), std::max(grounded, landing) * (1.0f - thrust));
            pitched[foot] = hip + knee + lean + ankle;
        }
        // A person's toes hang a little curled, and stretch for the ground.
        const float curls = in.human ? poseMix(0.20f, 0.06f, landing) : 0.25f * prone;
        const PoseTurn rule[4] = {poseY(-way * wide) * poseX(hip), poseX(knee), poseX(ankle), poseX(curls)};
        for (size_t i = 0; i < 4; ++i) {
            const float share = feet ? strike : 0.0f;
            local[thigh + i] = poseBlend(rule[i], kick_->at(static_cast<int>(thigh + i), in.blow), share);
        }
    }

    const float upright = swing.upright * grounded;

    // ---- The arms: back along the body, or the weapon's ready beside it ----
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;
        const size_t clavicle = side == 0 ? 6 : 14;
        const float armed = side == 1 ? poseClamp(in.armed, 0.0f, 1.0f) : 0.0f;
        const float lifted = 0.06f * push;
        float shrug = 0.0f;  // radians the shoulder goes up with the arm
        float flex = 0.0f;   // and the wrist hangs back behind it
        const auto between = [&](const PoseVec& p, const PoseVec& q, float t) { return poseUnit(p + (q - p) * t); };
        PoseVec upper = between(PoseVec{0.55f, 0.10f, -0.83f}, PoseVec{0.40f, 0.34f, -0.85f}, prone);
        PoseVec lower = between(PoseVec{0.40f, -0.38f, -0.83f}, PoseVec{0.22f, 0.02f, -0.97f}, prone);
        if (loose > 0.0f) {
            // Loose at the shoulder and the elbow: they hang a little under her, the forearms trailing after the beat.
            const float later = 0.35f * way;
            const float sways = 0.10f * soft.behind(1.2f + later).push() + 0.03f * drift(0.8f, 0.9f * way);
            const float trail = 0.16f * soft.behind(2.1f + later).push() + 0.05f * drift(0.65f, 1.7f * way);
            upper = between(upper, PoseVec{0.36f, -0.06f + 0.05f * way + sways, -0.90f}, loose);
            lower = between(lower, PoseVec{0.10f + 0.03f * way, -0.36f + 0.08f * way + trail, -0.90f}, loose);
        }
        upper = between(upper, between(PoseVec{0.42f, 0.30f, -0.86f}, PoseVec{0.42f, 0.0f, -0.90f}, loose), armed);
        // The hand with the weapon hangs below the chest whichever way she lies, so that a shaft points where she goes.
        const PoseVec hangs = chest.back().turn(PoseVec{-0.16f, -0.22f - 0.20f * loose, -0.95f});
        lower = between(lower, PoseVec{-hangs.x, hangs.y, hangs.z}, armed);
        if (upright > 0.0f) {
            const PoseVec held = chest.back().turn(PoseVec{-0.30f, -0.93f, -0.05f});
            lower = between(lower, PoseVec{-held.x, held.y, held.z}, armed * upright);
        }
        if (swing.on) {
            // Standing they hang. In a leap and a landing they swing by FlightFlow's springs: back, up ahead, out for balance.
            // A hand with a weapon does it too, but less, and one that holds somebody hardly.
            const auto arm = static_cast<size_t>(side);
            upper = between(upper, PoseVec{0.26f, 0.05f, -0.96f}, swing.stand * (1.0f - armed));
            lower = between(lower, PoseVec{0.14f, -0.16f, -0.97f}, swing.stand * (1.0f - armed));
            // Along the arc, not straight through the joint: from far behind to far ahead that would snap over.
            const auto swung = [](const PoseVec& p, const PoseVec& q, float t) { return poseBlend(PoseTurn{}, poseSwing(p, q), t).turn(poseUnit(p)); };
            const float share = (1.0f - 0.7f * armed) * (1.0f - 0.8f * carries) * (1.0f - strike) * (1.0f - hugs);
            const float beaten = 0.10f * push * swing.aside[arm];  // the strokes that brake are felt in the arms
            upper = swung(upper, PoseVec{0.50f, 0.66f, -0.56f}, swing.back[arm] * share);
            lower = swung(lower, PoseVec{0.26f, 0.42f, -0.87f}, swing.back[arm] * share * (1.0f - armed));
            upper = swung(upper, PoseVec{0.44f, -0.86f, -0.10f}, swing.fore[arm] * share);
            lower = swung(lower, PoseVec{0.16f, -0.92f, 0.36f}, swing.fore[arm] * share * (1.0f - armed));
            upper = swung(upper, PoseVec{0.88f, -0.16f, -0.44f + beaten}, swing.aside[arm] * share);
            lower = swung(lower, PoseVec{0.62f, -0.64f, -0.44f - beaten}, swing.aside[arm] * share * (1.0f - armed));
            shrug = (0.16f * swing.fore[arm] + 0.10f * swing.aside[arm]) * share;
            flex = swing.drag[arm] * share * (1.0f - armed);
        } else {
            upper = between(upper, PoseVec{0.60f, 0.55f, -0.58f}, crouch);
        }
        const float aside = feet ? armed * strike : 0.0f;  // the shaft passes beside whoever the feet are for
        upper = between(upper, PoseVec{0.92f, 0.12f, -0.36f}, aside);
        upper.z += lifted;
        upper.x *= way;
        lower.x *= way;
        const PoseVec restUpper = kPoseRig[clavicle + 2].at - kPoseRig[clavicle + 1].at;
        const PoseVec restLower = kPoseRig[clavicle + 3].at - kPoseRig[clavicle + 2].at;
        const PoseTurn up = poseSwing(restUpper, upper);
        const PoseTurn fore = poseSwing(restLower, lower);
        PoseTurn hand;
        if (armed > 0.0f) {
            // The wrist brings the shaft in line with the way she goes, as far as a wrist can.
            const PoseTurn arm = chest * fore;
            const PoseVec shaft = arm.turn(kPoseFist);
            const float aims = in.slope + (swing.on ? 0.45f * carries * (1.0f - poseEase(prone, 0.5f, 1.0f)) : 0.0f);  // upright over a load: its butt down, clear of the wing
            PoseVec go{0.0f, -std::cos(aims), std::sin(aims)};
            if (upright > 0.0f) {
                go = between(go, between(PoseVec{0.10f, -0.22f, 0.97f}, PoseVec{0.66f, -0.22f, 0.72f}, crouch), upright);  // crouched, its butt out to the side
            }
            const float apart = std::acos(poseClamp(shaft.x * go.x + shaft.y * go.y + shaft.z * go.z, -1.0f, 1.0f));
            const float share = armed * std::min(1.0f, kPoseWrist / std::max(apart, 0.01f));
            hand = arm.back() * poseSwing(shaft, between(shaft, go, share)) * arm;
        }
        if (flex != 0.0f) {
            hand = fore.back() * poseX(flex) * fore;
        }
        const PoseTurn shoulder = poseY(-way * shrug);
        const PoseTurn rule[4] = {shoulder, shoulder.back() * up, up.back() * fore, hand};
        for (size_t i = 0; i < 4; ++i) {
            local[clavicle + i] = poseBlend(rule[i], clip.at(static_cast<int>(clavicle + i), in.blow), strike * (blade ? 1.0f : 0.55f * (1.0f - armed)));
        }
    }

    for (int i = 0; i < kPoseBones; ++i) {
        const auto bone = static_cast<size_t>(i);
        const int parent = kPoseRig[i].parent;
        out.bone[bone] = parent < 0 ? local[bone] : out.bone[static_cast<size_t>(parent)] * local[bone];
    }

    if (aim > 0.0f) {
        poseAimArms(in, aim, out);
    }

    // ---- Where the hips are: over the ground while it stands on it, in reach of whom it strikes, else at their own height ----
    const float shins = swing.on ? in.shin : 1.0f;
    const std::array<float, 2> legs{2.0f * in.legs / (1.0f + shins), 2.0f * in.legs / (1.0f + shins) * shins};  // thigh and shin
    std::array<PoseVec, 2> ankleAt{};
    std::array<float, 2> stands{};  // how high the hips are when this foot stands on the ground
    const float planted = swing.plant * grounded * (1.0f - strike) * (1.0f - carries);
    const PoseVec above = swing.on ? poseUnit(in.ground) : PoseVec{0.0f, 0.0f, 1.0f};
    for (int side = 0; side < 2; ++side) {
        const int thigh = side == 0 ? 10 : 18;
        const float way = side == 0 ? 1.0f : -1.0f;
        PoseVec at = out.bone[0].turn(kPoseRig[thigh].at - kPoseRig[0].at);
        for (int i = thigh; i < thigh + 2; ++i) {
            at = at + out.bone[static_cast<size_t>(i)].turn(kPoseRig[i + 1].at - kPoseRig[i].at) * legs[static_cast<size_t>(i - thigh)];
        }
        const auto foot = static_cast<size_t>(side);
        PoseTurn& sole = out.bone[static_cast<size_t>(thigh) + 2];
        if (planted > 0.0f) {
            // On the ground as it lies there, however the shin leans, and in its place while the heel rolls over the toes.
            const PoseTurn lies = poseSwing(PoseVec{0.0f, 0.0f, 1.0f}, above);
            const PoseTurn flat = poseBlend(sole, lies * poseX(pitched[foot]), planted);
            PoseTurn& ball = out.bone[static_cast<size_t>(thigh) + 3];
            ball = flat * sole.back() * ball;
            sole = flat;
            // A bird's foot rolls over its toes; a person's over the ball, whose toes lie down first.
            PoseVec rolls{0.0f, -0.20f - in.ahead, -0.067f - in.heel};
            if (in.human) {
                ball = poseBlend(ball, lies, planted * swing.lain[foot]);
                const PoseVec joint = kPoseRig[thigh + 3].at - kPoseRig[thigh + 2].at;
                rolls = PoseVec{0.0f, joint.y - kHumanToes * (1.0f - swing.lain[foot]), -0.067f};
            }
            const PoseVec moved = lies.turn(rolls) - lies.turn(poseX(pitched[foot]).turn(rolls));
            at.x = poseMix(at.x, way * (kStandApart + kStandLegs * in.legs) + moved.x, planted);
            at.y = poseMix(at.y, kStandBehind + moved.y, planted);
        }
        ankleAt[foot] = at;
        const float low = in.human ? poseSoleLow(sole, out.bone[static_cast<size_t>(thigh) + 3], above, thigh + 2)
                                   : poseFootLow(sole, above, way, in.heel, in.ahead, swing.on ? &out.toe[foot] : nullptr);
        stands[foot] = -(poseDot(at, above) + low) / above.z;
    }
    const PoseVec middle = (ankleAt[0] + ankleAt[1]) * 0.5f;
    PoseVec hips{0.0f, 0.0f, 0.02f + 0.76f * in.legs + in.heel - 0.045f * push};
    hips = hips + (PoseVec{0.0f, 0.02f, -0.12f} - middle - hips) * carries;
    // Somebody lying too near to kneel before: it makes room with a step back as it goes down, one foot after the other, and
    // steps forward again as it stands up with them.
    std::array<PoseVec, 2> strides{};
    if (in.from != nullptr && in.from->on && holds > 0.0f) {
        const float room = in.from->room() * planted;
        const auto went = [&](float sets, float lands) {
            return room * (poseEase(holds, 0.75f * kHoldTouch * sets, 0.75f * kHoldTouch * lands) - poseEase(holds, poseMix(0.72f, 1.0f, sets), poseMix(0.72f, 1.0f, lands)));
        };
        const float body = went(0.0f, 1.0f);
        for (size_t foot = 0; foot < 2; ++foot) {
            const float first = foot == 0 ? 0.0f : 0.5f;
            const float there = went(first, first + 0.5f);
            strides[foot] = PoseVec{0.0f, there - body, 0.22f * room * std::sin(kPosePi * poseClamp(room > 0.0f ? there / room : 0.0f, 0.0f, 1.0f))};
        }
        hips.y += body;
    }
    if (feet) {
        hips = hips + (PoseVec{0.0f, -0.62f, 0.0f} - middle - hips) * strike;
    }
    // Both feet on the ground: one leg gives where the ground, or the other foot's heel, is higher.
    const float higher = std::max(stands[0], stands[1]);
    const float lower = std::min(stands[0], stands[1]);
    if (planted > 0.0f) {
        for (int side = 0; side < 2; ++side) {
            const auto foot = static_cast<size_t>(side);
            const int thigh = side == 0 ? 10 : 18;
            ankleAt[foot].z += (stands[foot] - lower + swing.late[foot]) * planted;
            ankleAt[foot] = ankleAt[foot] + strides[foot];
            poseReach(out, thigh, legs, ankleAt[foot]);
        }
    }
    hips.z = poseMix(hips.z, poseMix(higher, lower, planted), grounded) + swing.above + swing.bob;
    out.hips = hips;
    out.foot[0] = hips + ankleAt[0];
    out.foot[1] = hips + ankleAt[1];

    // ---- Both arms round whom it holds ----
    if (hugs > 0.0f) {
        HoldChest breast;
        breast.turn = out.bone[3];
        breast.at = hips;
        for (size_t i = 1; i <= 3; ++i) {
            breast.at = breast.at + out.bone[i - 1].turn(kPoseRig[i].at - kPoseRig[i - 1].at);
        }
        ArmsHold hold;
        armsHold(breast, in.self, in.held, holds, -in.lift, in.time, 1.0f, in.from, hold);
        for (int side = 0; side < 2; ++side) {
            const size_t clavicle = side == 0 ? 6 : 14;
            const PoseVec shoulder = breast.at + out.bone[3].turn(kPoseRig[clavicle].at - kPoseRig[3].at) +
                                     out.bone[clavicle].turn(kPoseRig[clavicle + 1].at - kPoseRig[clavicle].at);
            std::array<PoseTurn, 3> arm;
            const auto n = static_cast<size_t>(side);
            armsReach(side, shoulder, hold.wrist[n], hold.elbow[n], hold.palm[n], hold.fingers[n], arm[0], arm[1], arm[2]);
            for (size_t i = 0; i < 3; ++i) {
                out.bone[clavicle + 1 + i] = poseBlend(out.bone[clavicle + 1 + i], arm[i], hugs);
            }
        }
    }

    // ---- The wings: level with the air it moves through, however the body hangs under them ----
    const PoseTurn& back = out.bone[static_cast<size_t>(PoseBone::Spine3)];
    const PoseVec backFaced = poseY(-in.bank).back().turn(back.turn(PoseVec{0.0f, -1.0f, 0.0f}));
    const float backLean = std::atan2(-backFaced.z, -backFaced.y);
    const float open = poseMix(poseClamp((in.spread - 0.3f) / 0.7f, 0.0f, 1.0f), 1.0f, strike);
    const float slow = 1.0f - prone;
    const float brake = std::max(landing * 0.8f, strike * (blade ? 0.45f : 0.9f));
    // The plane against the way it goes: a few degrees nose-up, more when slow, far more to brake.
    const float attackAngle = 0.07f + 0.22f * slow + 0.50f * brake;
    const float level = -(in.slope * (1.0f - 0.7f * brake)) - attackAngle;
    const bool leather = in.wings == WingKind::Leather;
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;  // the right wing is down with a positive bank: it draws in a little
        const float up = in.soft ? soft.behind(0.45f).rise() : rise;
        const float buckled = std::max(0.0f, 0.9f * way * swing.knocked);  // the wing on the side it is thrown to gives
        const float drawn = poseClamp(1.0f - open + (leather ? 0.84f : 0.62f) * up + 0.10f * way * -in.bank * open + buckled, 0.0f, 1.0f);
        const WingShape& halfway = leather ? kLeatherHalf : kWingHalf;
        WingShape s = drawn < 0.5f ? wingMix(leather ? kLeatherOpen : kWingSpread, halfway, drawn * 2.0f) : wingMix(halfway, leather ? kLeatherStoop : kWingStoop, drawn * 2.0f - 1.0f);
        const float stroke = (0.95f + 0.15f * slow) * effort;
        const float lag = std::cos(2.0f * kPosePi * round - 0.55f) - wave;  // the hand comes after the arm
        // The wing over whom she strikes in passing is held up clear of their head (the weapon is in the right hand).
        const float clear = blade && side == 1 ? 0.95f * strike : 0.0f;
        // And the one on the side it aims to beats higher, over the barrel.
        const float barrel = aim * 0.55f * poseEase(way * in.aimAt.x, 0.15f, 0.85f);
        const float high = 0.10f + 0.22f * brake + 0.10f * crouch + clear + barrel + (swing.on ? 0.40f * crouch : 0.0f) + 0.35f * swing.touch;
        const float still = high + 0.45f * crouch + stroke * kSoftHigh;
        const float arm = high + stroke * (wave * 0.86f + 0.02f) + 0.45f * crouch;
        const std::array<float, 3> raised{arm * 0.72f, arm, arm + stroke * lag * 0.75f + 0.06f * open};
        // Down: the leading edge dips and the tips bend up under the load. Up: the other way.
        if (in.soft) {
            const auto wingSide = static_cast<size_t>(side);
            wingWave(s, {still * 0.72f, still, still + 0.06f * open}, soft, (0.95f + 0.15f * slow) * in.swing.reach[wingSide], level - backLean, in.swing.behind,
                     in.swing.tip[wingSide] * (1.0f - busy));
        } else {
            wingRaise(s, raised, 0.20f * down - 0.26f * rise + level - backLean, 0.10f * down - 0.12f * rise);
        }
        const float load = 5.0f + 17.0f * down - 9.0f * rise + 5.0f * brake;
        for (size_t g = 0; g < kWingGuides; ++g) {
            const float outward = static_cast<float>(g) / static_cast<float>(kWingGuides - 1);
            s.bend[g] = load * (0.35f + 0.95f * outward);
            s.roll[g] = (down * 6.0f - rise * 24.0f) * outward * outward;  // up through the air edge on
            if (in.soft) {
                // A feather gives last of all: its end is still going the way the wing went.
                const SoftBeat here = soft.behind(softBehind(outward) * in.swing.behind);
                const SoftBeat end = here.behind(in.swing.on ? 0.45f + 0.30f * outward : 0.35f);
                s.bend[g] = (5.0f + 19.0f * end.down() - 12.0f * end.rise() + 5.0f * brake) * (0.35f + 0.95f * outward);
                s.roll[g] = (here.down() * 6.0f - here.rise() * 22.0f) * outward * outward;
            }
            if (leather) {
                // Bone gives little and only near its end; the skin does the rest. It fills like a sail going down and braking,
                // hangs slack as the half shut wing goes up, and its hind edge never lies quite still in the wind.
                const SoftBeat here = in.soft ? soft.behind(softBehind(outward) * in.swing.behind) : soft;
                const float full = in.soft ? here.down() : down;
                const float slack = in.soft ? here.rise() : rise;
                s.bend[g] = (3.0f + 11.0f * full - 7.0f * slack + 5.0f * brake) * (0.25f + 0.95f * outward);
                s.roll[g] *= 0.4f;
                if (leatherSkin(g)) {
                    const float nth = static_cast<float>(g);
                    const float ripple = std::sin(31.0f * in.time + 1.9f * nth + 0.8f * way) + 0.6f * std::sin(47.0f * in.time - 1.3f * nth);
                    s.sag[g] += 0.030f + 0.115f * full + 0.085f * brake - 0.075f * slack + ripple * (0.004f + 0.012f * slack + 0.006f * brake) * open;
                    s.bend[g] += 5.0f * full - 16.0f * slack + 3.0f * ripple * (0.35f + slack) * open;
                }
            }
        }
        // From folded on its back to open, and home again.
        const float folded = (1.0f - poseEase(in.spread, 0.02f, swing.on ? poseMix(0.34f, 0.90f, grounded) : 0.34f)) * (1.0f - strike);
        WingPose& made = out.wing[static_cast<size_t>(side)];
        wingBones(folded > 0.0f ? wingMix(s, leather ? kLeatherFolded : kWingFolded, folded) : s, made);
        if (aimTurn != 0.0f) {
            // The wings stay square to the way it flies while the chest turns between them.
            const PoseTurn square = poseZ(-0.8f * way * aimTurn);
            for (size_t i = 0; i < kWingBones; ++i) {
                made.at[i] = square.turn(made.at[i]);
                made.turn[i] = square * made.turn[i];
            }
        }
        if (tailed > 0.0f && folded < 1.0f) {
            // The skin next to the body stays over the tail: its hind edge never dips to where the tail comes out.
            const PoseVec rib = back.turn(made.at[3 + kWingGuides] - made.at[3]);
            const float dips = kSkinOverTail - in.slope - std::atan2(rib.z, std::max(0.05f, rib.y));
            const float lifts = 0.5f * (dips + std::sqrt(dips * dips + 0.02f)) * tailed * (1.0f - folded);
            const PoseTurn over = poseX(poseClamp(lifts, 0.0f, 0.9f));
            made.at[3 + kWingGuides] = made.at[3] + over.turn(made.at[3 + kWingGuides] - made.at[3]);
            made.turn[3] = over * made.turn[3];
            made.turn[3 + kWingGuides] = over * made.turn[3 + kWingGuides];
        }
        const float parted = in.tail * std::max(folded, 1.0f - poseEase(in.lift, 0.3f, 1.2f));
        if (parted > 0.0f) {
            // Folded, and as they open off the ground, the two are a hand further apart, with the tail coming out between them.
            for (size_t i = 1; i < kWingBones; ++i) {
                made.at[i].x += 0.063f * parted * (i < 3 ? 0.5f : 1.0f);
            }
        }
    }
}

// ---- The fluid flight ----

namespace {

constexpr float kFlowHang = 0.55f;     // radians a foot hangs from its ankle, and the heel is up when the toes touch
constexpr float kFlowShut = 0.75f;     // the toes in the air
constexpr float kFlowOpens = 0.42f;    // ...and just before they touch
constexpr float kFlowRoll = 0.42f;     // seconds from the toes' touch to the heel's
constexpr float kFlowSecond = 0.06f;   // seconds the right foot is behind the left
// A person's feet: the toes reach further down, the foot rolls from their ends over the ball to the heel more slowly, and the
// second foot comes a step behind the first.
constexpr float kFlowHumanHang = 0.74f;
constexpr float kFlowHumanRoll = 0.58f;
constexpr float kFlowHumanSecond = 0.17f;
constexpr float kFlowHumanLate = 0.075f;  // metres the second foot is still up when the first one touches
constexpr float kFlowHumanGives = 0.68f;  // of a full crouch the knees give
constexpr float kFlowHumanLain = 0.15f;   // seconds the toes take to lie down
// Seconds after the foot's touch each toe lies down, and into the leap it lets go of the ground (PoseToe).
constexpr std::array<float, kPoseToes> kFlowLies{0.0f, 0.06f, 0.13f, 0.22f};
constexpr std::array<float, kPoseToes> kFlowLeaves{0.29f, 0.26f, 0.23f, 0.14f};

constexpr float kFlowStep = 1.0f / 60.0f;  // the springs are worked out in steps no longer than this
constexpr float kFlowLongest = 0.25f;      // seconds: after a longer look away it starts from where it is
constexpr float kFlowEffortBends = 0.7f;   // FlightPoser::pose's own bend of `flap`

// Seconds each part of the body takes to come after its pose, and the wings' arms and, more and more outward, their feathers.
float flowLag(size_t bone) {
    switch (static_cast<PoseBone>(bone)) {
        case PoseBone::Pelvis: case PoseBone::Spine1: case PoseBone::Spine2: case PoseBone::Spine3: return 0.040f;
        case PoseBone::Neck: case PoseBone::Head: return 0.055f;
        case PoseBone::CalfL: case PoseBone::CalfR: case PoseBone::LowerArmL: case PoseBone::LowerArmR: return 0.055f;
        case PoseBone::FootL: case PoseBone::FootR: case PoseBone::BallL: case PoseBone::BallR: return 0.070f;
        default: return 0.045f;
    }
}
constexpr float kFlowWingLag = 0.040f;
constexpr float kFlowFeatherLag = 0.040f;
constexpr float kFlowFeatherMore = 0.035f;

float flowShare(float lag, float seconds) { return lag > 1.0e-4f ? 1.0f - std::exp(-seconds / lag) : 1.0f; }

constexpr float kFlowLeatherBeat = 0.88f;    // leather wings are heavier: slower strokes...
constexpr float kFlowSkinQuick = 17.0f;      // ...whose skin fills with a snap, goes a little past and comes back
constexpr float kFlowSkinDamping = 0.38f;

constexpr float kFlowLeap = 0.30f;    // seconds from the crouch to the leap (FlightRules::crouchSteps)
constexpr float kFlowSettle = 1.0f;   // metres a second it lets itself down at least over the last hand's breadth...
constexpr float kFlowSink = 4.0f;     // ...and this much more for every metre it is still up
constexpr float kFlowNear = 0.6f;     // metres: below this it does
constexpr float kFlowLongAgo = 100.0f;

// How much a blow has hold of the body: then it goes by the blow's own time.
float flowBlow(const FlightPoseIn& in) {
    return in.attack == FlightAttack::None ? 0.0f : poseEase(in.blow, -0.95f, -0.38f) * (1.0f - poseEase(in.blow, 0.14f, 1.0f));
}

}  // namespace

void FlightFlow::Spring::toward(float goal, float quickness, float damping, float seconds) {
    while (seconds > 1.0e-6f) {
        const float step = std::min(seconds, kFlowStep);
        speed += ((goal - at) * quickness * quickness - 2.0f * damping * quickness * speed) * step;
        at += speed * step;
        seconds -= step;
    }
}

void FlightFlow::start(uint32_t who) {
    *this = FlightFlow{};
    who_ = who;
}

// -1 to 1: this stroke's own number, going over smoothly into the next one's.
float FlightFlow::stroke(uint32_t what) const {
    const auto roll = [&](uint32_t n) {
        const uint64_t mixed = splitMix64((static_cast<uint64_t>(who_) << 32) ^ (static_cast<uint64_t>(n) * 0x9E3779B9ULL) ^ (static_cast<uint64_t>(what) << 17));
        return static_cast<float>(mixed % 20001U) / 10000.0f - 1.0f;
    };
    return poseMix(roll(strokes_), roll(strokes_ + 1U), poseEase(beat_, 0.0f, 1.0f));
}

void FlightFlow::hit(float hard, float toLeft) {
    const float much = poseClamp(hard, 0.0f, 1.0f);
    knocked_.speed = poseClamp(knocked_.speed + 7.5f * much * (toLeft < 0.0f ? -1.0f : 1.0f), -7.5f, 7.5f);
    bob_.speed -= 0.5f * much;
    winded_ = std::max(winded_, much);
}

void FlightFlow::follow(FlightPoseIn& in, float seconds) {
    const float effort = std::pow(poseClamp(in.flap, 0.0f, 1.0f), kFlowEffortBends);
    bool fresh = false;
    if (!started_ || seconds > kFlowLongest) {
        fresh = true;
        const uint32_t who = who_;
        const float winded = winded_;
        start(who);
        winded_ = winded;
        started_ = true;
        landed_ = in.phase == FlightPhase::Ground ? kFlowLongAgo : -1.0f;
        height_ = in.lift;
        carried_ = in.carries;
        leap_ = in.phase == FlightPhase::TakeOff ? in.seconds : 0.0f;
        beat_ = in.beat - std::floor(in.beat);
        effort_.at = effort;
        bank_.at = hangs_.at = in.bank;
        slope_.at = trails_.at = in.slope;
        pitch_.at = in.pitch;
        spread_.at = in.spread;
        aim_.at = poseClamp(in.aim, 0.0f, 1.0f);
        aimAt_ = in.aimAt;
        for (size_t side = 0; side < 2; ++side) {
            tips_[side].at = 0.6f * in.slope + (side == 0 ? 0.5f : -0.5f) * in.bank;
        }
        seconds = 0.0f;
    }
    seconds = std::max(0.0f, seconds);
    time_ = std::fmod(time_ + seconds, 3600.0f);
    const bool ground = in.phase == FlightPhase::Ground;
    const bool leaping = in.phase == FlightPhase::TakeOff;
    leap_ = leaping ? std::min(in.seconds, leap_ + 1.5f * seconds) : 0.0f;  // from its first moment, whenever the sim was looked at
    const bool winding = leaping && leap_ < kFlowLeap - 0.04f;  // the wings go up for the first stroke
    // The last bit down to the ground it lets itself down, whenever the sim has it there already.
    height_ = (ground || in.phase == FlightPhase::Land) && height_ < kFlowNear ? std::max(in.lift, height_ - (kFlowSettle + kFlowSink * height_) * seconds) : in.lift;
    const float above = height_ - in.lift;
    if (!ground) {
        landed_ = -1.0f;
    } else if (landed_ >= 0.0f || above < 0.03f) {
        landed_ = std::min(kFlowLongAgo, std::max(0.0f, landed_) + seconds);
    }
    winded_ = std::max(0.0f, winded_ - 1.6f * seconds);
    // Into a stroke quickly, out of the last one slowly: it runs out into the glide. A leap takes all it has.
    const float strong = (leaping ? std::max(effort, poseEase(leap_, 0.02f, 0.24f)) : ground ? 0.0f : effort) * (1.0f - 0.8f * winded_);
    effort_.toward(strong, leaping ? 24.0f : ground ? 9.0f : strong > effort_.at ? 10.0f : 5.5f, 1.0f, seconds);
    bank_.toward(in.bank, 11.0f, 1.0f, seconds);
    slope_.toward(in.slope, 11.0f, 1.0f, seconds);
    pitch_.toward(in.pitch, 8.0f, 1.0f, seconds);
    spread_.toward(ground ? 1.0f - poseEase(landed_, 0.06f, 0.72f) : in.spread, leaping ? 24.0f : 12.0f, 1.0f, seconds);
    landing_.toward(in.phase == FlightPhase::Land || (ground && landed_ < 0.0f) ? poseEase(4.0f - in.lift, 0.0f, 3.2f) * (1.0f - 0.6f * poseEase(pitch_.at, 0.3f, 1.25f)) : 0.0f, 9.0f, 1.0f, seconds);
    // Whom it takes hold of pulls it down, whom it lets go sends it up; both swing out.
    bob_.speed -= 0.75f * (in.carries - carried_);
    carried_ = in.carries;
    bob_.toward(0.0f, 7.0f, 0.35f, seconds);
    knocked_.toward(0.0f, 8.0f, 0.45f, seconds);
    // What hangs swings a little past and back; the tips give and spring.
    hangs_.toward(bank_.at, 5.5f, 0.5f, seconds);
    trails_.toward(slope_.at - 0.35f * pitch_.at, 6.0f, 0.5f, seconds);
    const float blow = flowBlow(in);
    const float strength = poseClamp(effort_.at, 0.0f, 1.0f);
    const float before = beat_;
    const float first = leaping ? 0.35f * (1.0f - poseEase(leap_, 0.5f, 1.3f)) : 0.0f;  // the leap's strokes come quicker
    beat_ = softBeat(beat_, std::pow(strength, 1.0f / kFlowEffortBends), seconds * (1.0f + 0.10f * stroke(1U) + first) * (in.wings == WingKind::Leather ? kFlowLeatherBeat : 1.0f));
    const bool over = beat_ < before;
    strokes_ += over ? 1U : 0U;
    if (winding && (over || spread_.at < 0.3f)) {
        beat_ = 0.0f;
    }

    // The weapon comes up and goes down in its own time, and the aim follows whom it is on a little behind.
    aim_.toward(poseClamp(in.aim, 0.0f, 1.0f), 9.0f, 1.0f, seconds);
    if (in.aim > 0.0f) {
        const PoseVec nearer = aimAt_ + (in.aimAt - aimAt_) * (aim_.at < 0.05f ? 1.0f : 1.0f - std::exp(-12.0f * seconds));
        const float long2 = poseDot(nearer, nearer);
        aimAt_ = long2 > 0.01f ? nearer * (1.0f / std::sqrt(long2)) : in.aimAt;
    }

    in.aim = aim_.at > 0.002f ? poseClamp(aim_.at, 0.0f, 1.0f) : 0.0f;
    in.aimAt = aimAt_;
    in.soft = true;
    in.beat = beat_;
    in.time = time_;
    in.flap = std::pow(strength, 1.0f / kFlowEffortBends);
    in.bank = poseMix(bank_.at, in.bank, blow);
    in.slope = poseMix(slope_.at, in.slope, blow);
    in.pitch = poseMix(pitch_.at, in.pitch, blow);
    in.spread = poseClamp(spread_.at, 0.0f, 1.0f);
    FlightSwing& swing = in.swing;
    swing.on = true;
    in.lift = height_;
    swing.above = above;
    swing.crouch = leaping ? 0.80f * poseEase(leap_, 0.0f, 0.15f) * (1.0f - poseEase(leap_, 0.14f, 0.36f)) : 0.0f;
    swing.thrust = leaping ? poseEase(leap_, 0.18f, 0.36f) * (1.0f - poseEase(leap_, 0.45f, 1.25f)) : 0.0f;
    swing.landing = poseClamp(landing_.at, 0.0f, 1.0f);
    swing.touch = landed_ >= 0.0f ? (in.human ? kFlowHumanGives : 0.95f) * poseEase(landed_, -0.02f, 0.18f) * (1.0f - poseEase(landed_, 0.19f, 0.80f)) : 0.0f;
    swing.stand = landed_ >= 0.0f ? poseEase(landed_, 0.05f, 0.60f) : leaping ? 1.0f - poseEase(leap_, 0.05f, 0.30f) : 0.0f;
    swing.upright = leaping ? 1.0f - poseEase(leap_, 0.20f, 0.42f) : swing.stand * (1.0f - poseClamp(1.3f * swing.touch, 0.0f, 1.0f));
    swing.bob = poseClamp(bob_.at, -0.12f, 0.12f) * (1.0f - poseEase(0.9f - height_, 0.0f, 0.9f));
    swing.knocked = poseClamp(knocked_.at, -0.6f, 0.6f) * (1.0f - 0.7f * blow);
    swing.behind = 1.12f + 0.14f * stroke(2U);
    swing.bank = hangs_.at;
    swing.legs = poseClamp((slope_.at - 0.35f * pitch_.at - trails_.at) * 0.5f, -0.20f, 0.20f);
    // The whole body leaps and lands, for every flyer alike. What drives it are goals along the leap, the way down and the time
    // since the touch; springs a little too soft for them make it flow, swing past and come to rest.
    float back = 0.0f;
    float fore = 0.0f;
    float aside = 0.0f;
    float bow = 0.0f;
    float twist = 0.0f;
    float tilt = 0.0f;
    float look = 0.0f;
    if (leaping) {
        // The arms go back as the knees bend, are thrown up ahead with the push, and come down and out with the first stroke.
        back = poseEase(leap_, 0.0f, 0.12f) * (1.0f - poseEase(leap_, 0.15f, 0.27f));
        fore = poseEase(leap_, 0.15f, 0.34f) * (1.0f - poseEase(leap_, 0.42f, 0.85f));
        aside = 0.55f * poseEase(leap_, 0.45f, 0.75f) * (1.0f - poseEase(leap_, 0.80f, 1.40f));
        bow = 0.16f * back - 0.42f * fore;
        twist = 0.10f * poseEase(leap_, 0.20f, 0.35f) * (1.0f - poseEase(leap_, 0.40f, 0.90f));
        look = -0.30f - 0.15f * fore;  // up, where it is going
        swing.sees = poseEase(leap_, 0.0f, 0.12f) * (1.0f - poseEase(leap_, 0.60f, 1.30f));
    } else if (landed_ < 0.0f) {
        // Out for balance as it brakes, then the hands reach down ahead for the ground its eyes are on.
        const float close = swing.landing > 0.0f ? 1.0f - poseEase(height_, 0.10f, 1.60f) : 0.0f;
        aside = swing.landing * (0.85f - 0.25f * close);
        fore = 0.50f * close * swing.landing;
        bow = swing.landing * (0.24f * close - 0.12f);
        look = 0.50f + 0.22f * close;
        swing.sees = swing.landing;
    } else {
        // The body goes on when the feet have stopped: the arms swing forward and down, out again as the knees catch it, and
        // sink to its sides one after the other; the back rounds and comes up last of all with the head.
        const float caught = poseEase(landed_, 0.04f, 0.20f);
        const float sinks = 1.0f - poseEase(landed_, 0.26f, 0.80f);
        fore = 0.62f * (1.0f - poseEase(landed_, 0.10f, 0.42f));
        aside = (0.60f + 0.22f * caught) * sinks;
        back = 0.16f * poseEase(landed_, 0.38f, 0.60f) * (1.0f - poseEase(landed_, 0.60f, 0.90f));
        bow = 0.12f * (1.0f - caught) + 0.36f * caught * (1.0f - poseEase(landed_, 0.20f, 0.62f));
        const float shifts = in.human ? 1.0f : 0.5f;  // the first foot takes it all for a moment, the second comes up beside it
        twist = 0.16f * shifts * poseEase(landed_, 0.0f, 0.14f) * (1.0f - poseEase(landed_, 0.18f, 0.55f));
        tilt = 0.06f * shifts * poseEase(landed_, 0.0f, 0.10f) * (1.0f - poseEase(landed_, 0.14f, 0.46f));
        look = poseMix(0.72f, 0.03f, poseEase(landed_, 0.22f, 0.75f));
        swing.sees = 1.0f - poseEase(landed_, 0.70f, 1.10f);
    }
    if (fresh) {
        back_ = fore_ = aside_ = std::array<Spring, 2>{};
        back_[0].at = back_[1].at = back;
        fore_[0].at = fore_[1].at = fore;
        aside_[0].at = aside_[1].at = aside;
        bow_.at = bow;
        twist_.at = twist;
        tilt_.at = tilt;
        look_.at = look;
    }
    for (size_t side = 0; side < 2; ++side) {
        const float quick = (side == 0 ? 15.0f : 13.0f) * (1.0f + 0.06f * stroke(6U + static_cast<uint32_t>(side)));  // no two arms are quite together
        back_[side].toward(back, quick, 0.62f, seconds);
        fore_[side].toward(fore, quick, 0.58f, seconds);
        aside_[side].toward(aside, 0.85f * quick, 0.60f, seconds);
        swing.back[side] = poseClamp(back_[side].at, -0.2f, 1.1f);
        swing.fore[side] = poseClamp(fore_[side].at, -0.2f, 1.1f);
        swing.aside[side] = poseClamp(aside_[side].at, -0.1f, 1.0f);
        swing.drag[side] = poseClamp(0.075f * (fore_[side].speed - back_[side].speed) - 0.05f * aside_[side].speed, -0.45f, 0.45f);
    }
    bow_.toward(bow, 13.0f, 0.60f, seconds);
    twist_.toward(twist, 12.0f, 0.65f, seconds);
    tilt_.toward(tilt, 14.0f, 0.75f, seconds);
    look_.toward(look, 11.0f, 0.90f, seconds);
    swing.bow = bow_.at;
    swing.twist = twist_.at;
    swing.tilt = tilt_.at;
    swing.look = look_.at;
    // The feet hang with the toes curled down. The toes open a little for the ground, touch it first, and lie down one after
    // another while the heel comes down behind them; for a leap the heel goes first and the middle toe last.
    swing.toes = leaping || ground || in.phase == FlightPhase::Land;
    swing.plant = leaping ? 1.0f - poseEase(leap_, 0.22f, 0.40f) : swing.toes ? 1.0f : 0.0f;
    const float near = 1.0f - poseEase(height_, 0.05f, 0.55f);
    for (size_t side = 0; side < 2; ++side) {
        const float since = landed_ - (in.human ? kFlowHumanSecond : kFlowSecond) * static_cast<float>(side);  // the foot's own time on the ground
        const float down = leaping ? 1.0f - poseEase(leap_, 0.12f, 0.30f) : landed_ >= 0.0f ? poseEase(since, 0.0f, in.human ? kFlowHumanRoll : kFlowRoll) : 0.0f;
        swing.heel[side] = (in.human ? kFlowHumanHang : kFlowHang) * (1.0f - down);
        if (in.human) {
            swing.lain[side] = leaping ? 1.0f - poseEase(leap_, 0.24f, 0.36f) : landed_ >= 0.0f ? poseEase(since, 0.0f, kFlowHumanLain) : 0.0f;
            swing.late[side] = side == 0 || leaping ? 0.0f : kFlowHumanLate * (landed_ >= 0.0f ? 1.0f - poseEase(landed_, 0.0f, kFlowHumanSecond) : 1.0f);
        }
        for (size_t k = 0; k < static_cast<size_t>(kPoseToes); ++k) {
            const bool hind = k == static_cast<size_t>(PoseToe::Hind);
            // Lying on the ground: bent back while the heel is up, and as the ground goes; the hind toe hangs until the heel is down.
            const float rest = poseClamp(in.toes + (hind ? 0.0f : in.falls[side] / kToeReach), -1.0f, 1.0f);
            const float lies = rest + (1.0f - down) * (hind ? 0.35f : -1.0f - std::min(rest, 0.0f));
            if (leaping) {
                swing.toe[side][k] = poseMix(lies, kFlowShut, poseEase(leap_ - kFlowLeaves[k], 0.0f, 0.28f));
                continue;
            }
            const float own = since - kFlowLies[k];
            const float gives = landed_ >= 0.0f ? 0.16f * poseEase(own, 0.14f, 0.30f) * (1.0f - poseEase(own, 0.30f, 0.70f)) : 0.0f;  // spread under the weight
            swing.toe[side][k] = poseMix(poseMix(kFlowShut, kFlowOpens, near), std::max(-1.0f, lies - gives), landed_ >= 0.0f ? poseEase(own, 0.0f, 0.27f) : 0.0f);
        }
    }
    const float size = 0.96f + 0.09f * stroke(3U);
    for (size_t side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;
        const float goes = 0.6f * slope_.at + 0.5f * way * bank_.at;
        tips_[side].toward(goes, 13.0f, 0.4f, seconds);
        swing.tip[side] = poseClamp((tips_[side].at - goes) * 0.9f, -0.26f, 0.26f);
        swing.reach[side] = size + 0.03f * stroke(4U + static_cast<uint32_t>(side));
    }
}

void FlightFlow::settle(const FlightPoseIn& in, FlightPose& pose, float seconds) {
    if (!posed_) {
        posed_ = true;
        last_ = pose;
        return;
    }
    // Not where its feet stand on the ground or a blow lands.
    const float free = (1.0f - 0.85f * flowBlow(in)) * poseEase(in.lift, 0.0f, 0.9f);
    seconds = std::max(0.0f, seconds);
    for (size_t i = 0; i < pose.bone.size(); ++i) {
        pose.bone[i] = poseBlend(last_.bone[i], pose.bone[i], flowShare(flowLag(i) * free, seconds));
    }
    const float body = flowShare(flowLag(0) * free, seconds);
    pose.hips = last_.hips + (pose.hips - last_.hips) * body;
    for (size_t side = 0; side < 2; ++side) {
        pose.foot[side] = last_.foot[side] + (pose.foot[side] - last_.foot[side]) * body;
        WingPose& wing = pose.wing[side];
        const WingPose& was = last_.wing[side];
        const float arm = flowShare(kFlowWingLag * free, seconds);
        std::array<PoseVec, kWingGuides> boundFor{};
        for (size_t g = 0; g < kWingGuides; ++g) {
            boundFor[g] = wing.at[3 + g];
        }
        for (size_t i = 0; i < 3 + kWingGuides; ++i) {
            wing.at[i] = was.at[i] + (wing.at[i] - was.at[i]) * arm;
        }
        for (size_t i = 0; i < 3; ++i) {
            wing.turn[i] = poseBlend(was.turn[i], wing.turn[i], arm);
        }
        const bool leather = in.wings == WingKind::Leather;
        for (size_t g = 0; g < kWingGuides; ++g) {
            const float outward = static_cast<float>(g) / static_cast<float>(kWingGuides - 1);
            const float lag = (kFlowFeatherLag + kFlowFeatherMore * outward) * free;
            const size_t root = 3 + g;
            const size_t end = root + kWingGuides;
            // Where the outer half hangs on the inner one, which a leather wing's skin moves.
            PoseVec hung = leather ? wing.turn[root].back().turn(wing.at[end] - boundFor[g]) : PoseVec{0.0f, kWingFeather[g] * 0.5f, 0.0f};
            if (leather && leatherSkin(g)) {
                Spring& skin = skins_[side * 4 + g / 2];
                skin.toward(hung.z, kFlowSkinQuick, kFlowSkinDamping, seconds);
                hung.z = poseMix(hung.z, skin.at, free);
            }
            wing.turn[root] = poseBlend(was.turn[root], wing.turn[root], flowShare(lag, seconds));
            wing.turn[end] = poseBlend(was.turn[end], wing.turn[end], flowShare(lag * 1.4f, seconds));
            wing.at[end] = wing.at[root] + wing.turn[root].turn(hung);
        }
    }
    for (size_t side = 0; side < 2; ++side) {
        for (size_t k = 0; k < static_cast<size_t>(kPoseToes); ++k) {
            pose.toe[side][k] = poseMix(last_.toe[side][k], pose.toe[side][k], flowShare(0.05f * free, seconds));
        }
    }
    last_ = pose;
}

namespace {

constexpr float kTailSwimHz = 0.42f;       // the wave's beat gliding...
constexpr float kTailSwimMore = 0.30f;     // ...and what full strength adds
constexpr float kTailWave = 0.80f;         // radians the wave is behind from one part to the next (of seven)
constexpr float kTailSwim = 0.19f;         // radians it swings out at the root, and three times that at the tip
constexpr float kTailStands = -1.40f;  // radians its root hangs on one who stands
constexpr float kTailRudder = 0.55f;       // of the bank, how far the tail lies into the turn
constexpr float kTailCounter = 0.55f;      // radians it is thrown the other way for each radian a second it rolls
constexpr float kTailHeave = 0.27f;        // radians it is lifted and dropped by the beat
constexpr float kTailPull = 0.10f;         // radians for each metre a second its owner's climb has just changed by
constexpr float kTailQuickRoot = 9.5f;     // how quickly each part follows what is before it
constexpr float kTailQuickTip = 4.6f;
constexpr float kTailDamping = 0.42f;
constexpr float kTailPass = 0.70f;         // of what the part before it is out of its place, a part goes along with
constexpr float kTailLength = 1.25f;       // metres, a full grown snake's
constexpr float kTailLays = 0.30f;         // metres: the curve in which it comes down to the ground
constexpr float kTailClear = 0.045f;       // metres it keeps under the wings
constexpr int kTailStations = 5;           // points along each half of a guide the wing is felt at

// How steeply each part of it goes down when it is flown (radians), root to tip: over the hips, down behind the legs, and out.
float tailHangs(float along) {
    constexpr std::array<float, 8> kDown{0.10f, -0.52f, -0.74f, -0.84f, -0.84f, -0.72f, -0.50f, -0.34f};
    const float at = poseClamp(along, 0.0f, 1.0f) * 7.0f;
    const size_t n = std::min<size_t>(6, static_cast<size_t>(at));
    return poseMix(kDown[n], kDown[n + 1], poseEase(at - static_cast<float>(n), 0.0f, 1.0f));
}

// Points all over both wings' skins or feathers, in the pose's frame.
struct TailWings {
    std::array<PoseVec, 2 * (2 * kWingGuides - 1) * 2 * kTailStations> at{};
    size_t count = 0;
};

void tailWings(const FlightPoseIn& in, const FlightPose& pose, TailWings& out) {
    // Where the back is, by the bones the pose has turned.
    PoseVec chest = pose.hips;
    for (size_t i = 1; i <= 3; ++i) {
        chest = chest + pose.bone[i - 1].turn(kPoseRig[i].at - kPoseRig[i - 1].at);
    }
    const PoseTurn& back = pose.bone[3];
    const WingPose& rest = FlightPoser::wingAtRest(in.wings);
    for (size_t side = 0; side < 2; ++side) {
        const WingPose& wing = pose.wing[side];
        std::array<std::array<PoseVec, 2 * kTailStations>, kWingGuides> lines;
        for (size_t g = 0; g < kWingGuides; ++g) {
            const size_t quill = 3 + g;
            const size_t tip = quill + kWingGuides;
            const float half = FlightPoser::guideLength(static_cast<int>(g), in.wings) - poseLen(rest.at[tip] - rest.at[quill]);
            const PoseVec end = wing.at[tip] + wing.turn[tip].turn(PoseVec{0.0f, half * (1.0f - wing.drawn[tip]), 0.0f});
            for (size_t k = 0; k < kTailStations; ++k) {
                const float t = static_cast<float>(k + 1) / static_cast<float>(kTailStations);
                lines[g][k] = wing.at[quill] + (wing.at[tip] - wing.at[quill]) * t;
                lines[g][kTailStations + k] = wing.at[tip] + (end - wing.at[tip]) * t;
            }
        }
        const float way = side == 0 ? 1.0f : -1.0f;
        for (size_t g = 0; g + 1 < 2 * kWingGuides; ++g) {
            for (size_t k = 0; k < 2 * kTailStations; ++k) {
                PoseVec p = g % 2 == 0 ? lines[g / 2][k] : (lines[g / 2][k] + lines[g / 2 + 1][k]) * 0.5f;
                p = PoseVec{(p.x + 0.055f) * way, p.y + 0.105f, p.z + 0.115f};  // the wing's root on the back
                out.at[out.count++] = chest + back.turn(p);
            }
        }
    }
}

}  // namespace

float FlightTail::thickness(float along) {
    constexpr std::array<float, 8> kAt{0.0f, 0.05f, 0.12f, 0.25f, 0.45f, 0.70f, 0.90f, 1.0f};
    constexpr std::array<float, 8> kThick{0.082f, 0.078f, 0.071f, 0.060f, 0.046f, 0.028f, 0.014f, 0.004f};
    for (size_t i = 1; i < kAt.size(); ++i) {
        if (along <= kAt[i]) {
            return poseMix(kThick[i - 1], kThick[i], (along - kAt[i - 1]) / (kAt[i] - kAt[i - 1]));
        }
    }
    return kThick.back();
}

// Every part is as long as the next, whatever the tail: tools/kin/build_parts.py puts the joints there.
float FlightTail::linkLength(int /*link*/, int links) { return kTailLength / static_cast<float>(std::max(1, links)); }

PoseVec FlightTail::root(const FlightPose& pose) { return pose.hips + pose.bone[0].turn(PoseVec{0.0f, 0.081f, 0.003f}); }

void FlightTail::step(const FlightPoseIn& in, const FlightPose& pose, int links, float seconds) {
    const int count = std::clamp(links, 1, kFlightTailLinks);
    seconds = poseClamp(seconds, 0.0f, kFlowLongest);
    const float effort = poseClamp(in.flap, 0.0f, 1.0f);
    const float landing = poseClamp(in.swing.on ? in.swing.landing : 0.0f, 0.0f, 1.0f);
    const float fast = poseEase(in.pitch, 0.35f, 1.15f);  // flat out: the wind has the tail; hanging upright it falls
    phase_ = std::fmod(phase_ + seconds * (kTailSwimHz + kTailSwimMore * effort) * (1.0f - 0.5f * landing), 1.0f);
    // What its owner has just done: rolled, or been lifted or dropped. The tail stays behind it a moment.
    if (!started_) {
        bank_ = in.bank;
        height_ = in.lift;
    }
    if (seconds > 1.0e-4f) {
        rolls_ += (poseClamp((in.bank - bank_) / seconds, -3.0f, 3.0f) - rolls_) * flowShare(0.10f, seconds);
        rises_ += (poseClamp((in.lift - height_) / seconds, -6.0f, 6.0f) - rises_) * flowShare(0.08f, seconds);
        heaved_ += (rises_ - heaved_) * flowShare(0.35f, seconds);
    }
    bank_ = in.bank;
    height_ = in.lift;
    const float stands = 1.0f - poseEase(in.lift, 0.02f, 0.45f);
    const float pulled = poseClamp(rises_ - heaved_, -4.0f, 4.0f);
    TailWings wings;
    tailWings(in, pose, wings);
    // The root goes on from the hips; the wind blows straight along the way it goes.
    const PoseVec behind = pose.bone[0].turn(PoseVec{0.0f, 1.0f, 0.0f});
    const float hips = std::atan2(behind.z, std::max(0.05f, std::fabs(behind.y)));
    PoseVec joint = root(pose);
    float gone = 0.0f;
    float whole = 0.0f;
    for (int i = 0; i < count; ++i) {
        whole += linkLength(i, count);
    }
    float sideOff = 0.0f;  // how far the part before is out of its place
    float upOff = 0.0f;
    for (int i = 0; i < count; ++i) {
        const auto n = static_cast<size_t>(i);
        const float along = (static_cast<float>(i) + 0.5f) / static_cast<float>(count);  // the same tail however many parts it has
        const float down = 2.0f * kPosePi * (phase_ - along * 7.0f * kTailWave / (2.0f * kPosePi));
        const float swim = kTailSwim * (0.45f + 0.35f * effort + 0.35f * landing) * (0.35f + 2.6f * along) * std::sin(down);
        // A roll throws it the other way; then it lies into the turn: to the right with the right wing down, the tip last and furthest.
        const float rudder = -kTailRudder * poseClamp(in.bank, -0.9f, 0.9f) * (0.25f + 1.15f * along);
        const float counter = kTailCounter * rolls_ * (0.35f + 0.85f * along);
        const float beats = kTailHeave * effort * std::sin(2.0f * kPosePi * in.beat - 2.4f * along) * (0.35f + along) - kTailPull * pulled * (0.4f + along);
        const float flown = poseMix(-1.10f + 0.30f * along, tailHangs(along) - 0.75f * in.slope, fast);
        float lift = poseMix(poseClamp(hips, -1.2f, 0.35f), flown, poseEase(along, -0.05f, 0.25f)) + beats;
        // Bent for the leap the tail goes up behind to balance the chest, is left behind by it, and coming down it drops under
        // her as she leans back, its end curled up clear of the ground.
        lift += 0.45f * in.swing.crouch * (0.4f + along) - 0.30f * in.swing.thrust * along + 0.40f * in.swing.touch * (0.3f + along);
        lift = poseMix(lift, -1.15f + 1.35f * along * along, 0.85f * landing);
        // Once down it hangs from the root on: the wings fold over it there, and must find it out of their way already.
        lift = poseMix(lift, kTailStands + 0.9f * along * along * along, stands);
        // On to the ground in a curve, and along it.
        const float reach = linkLength(i, count);
        const float low = thickness((gone + reach) / whole) - in.lift;
        const float lays = -poseLayDown(joint.z - low, reach, kTailLays);
        lift = std::max(lift, lays);
        const float sideAim = swim + rudder + counter + kTailPass * sideOff;
        const float upAim = lift + kTailPass * upOff;
        if (!started_) {
            side_[n] = sideAim;
            up_[n] = upAim;
            sideSpeed_[n] = upSpeed_[n] = 0.0f;
        }
        const float quick = poseMix(kTailQuickRoot, kTailQuickTip, along);
        for (float left = seconds; left > 1.0e-6f;) {
            const float h = std::min(left, kFlowStep);
            left -= h;
            sideSpeed_[n] += ((sideAim - side_[n]) * quick * quick - 2.0f * kTailDamping * quick * sideSpeed_[n]) * h;
            side_[n] += sideSpeed_[n] * h;
            upSpeed_[n] += ((upAim - up_[n]) * quick * quick - 2.0f * kTailDamping * quick * upSpeed_[n]) * h;
            up_[n] += upSpeed_[n] * h;
        }
        up_[n] = poseClamp(up_[n], -1.45f, 0.9f);
        sideOff = side_[n] - (swim + rudder + counter);
        upOff = up_[n] - lift;
        // Never up into a wing: wherever one comes down on it, this part gives way under it.
        const auto shape = [&](float up) { return PoseVec{std::sin(side_[n]) * std::cos(up), std::cos(side_[n]) * std::cos(up), std::sin(up)}; };
        float up = up_[n];
        for (int pass = 0; pass < 4; ++pass) {
            float deepest = 0.0f;
            const PoseVec way = shape(up);
            for (int k = 1; k <= 4; ++k) {
                const float t = static_cast<float>(k) / 4.0f;
                const PoseVec p = joint + way * (reach * t);
                const float wide = thickness((gone + reach * t) / whole) + kTailClear + 0.03f;
                for (size_t w = 0; w < wings.count; ++w) {
                    const PoseVec& c = wings.at[w];
                    const float apart = (c.x - p.x) * (c.x - p.x) + (c.y - p.y) * (c.y - p.y);
                    if (apart < wide * wide) {
                        const float over = p.z - (c.z - std::sqrt(wide * wide - apart));
                        // Only from under it: what is far above the tail's end or already past it leaves it be.
                        if (over > 0.0f && over < 0.45f) {
                            deepest = std::max(deepest, over / (reach * t));
                        }
                    }
                }
            }
            if (deepest <= 1.0e-3f) {
                break;
            }
            up = std::max(-1.45f, up - std::min(0.6f, deepest));
        }
        if (up < up_[n]) {
            up_[n] = up;
            upSpeed_[n] = std::min(upSpeed_[n], 0.0f);
        }
        // Nor into the ground.
        if (const float least = std::max(lays, std::asin(poseClamp((low - joint.z) / reach, -1.0f, 0.6f))); up_[n] < least) {
            up_[n] = least;
            upSpeed_[n] = std::max(upSpeed_[n], 0.0f);
        }
        way_[n] = shape(up_[n]);
        joint = joint + way_[n] * reach;
        gone += reach;
    }
    started_ = true;
}

FlightPoseIn flightPoseIn(const ThingView& view) {
    const ThingView::Flying& fly = view.flying;
    FlightPoseIn in;
    const float level = std::sqrt(fly.vx * fly.vx + fly.vy * fly.vy);
    in.phase = static_cast<FlightPhase>(fly.phase);
    in.seconds = static_cast<float>(fly.step) / 30.0f;
    in.lift = fly.lift;
    in.slope = level + std::fabs(fly.vz) > 0.8f ? std::atan2(fly.vz, std::max(level, 2.5f)) : 0.0f;
    in.bank = fly.bank;
    in.pitch = fly.pitch;
    in.flap = fly.flap;
    in.beat = fly.beat;
    in.spread = fly.spread;
    if (fly.strikeIn > 0) {
        in.attack = static_cast<FlightAttack>(fly.attack);
        in.blow = -static_cast<float>(fly.strikeIn) / 30.0f;
    } else if (fly.sinceBlow >= 0) {
        in.attack = static_cast<FlightAttack>(fly.blow);
        in.blow = static_cast<float>(fly.sinceBlow) / 30.0f;
    }
    if (fly.aims) {
        flightPoseAim(in, static_cast<FlightAimKind>(fly.aimKind), fly.aimX, fly.aimY, fly.aimZ, fly.yaw);
    }
    in.carries = fly.prey != kNoEntity && !fly.arms ? 1.0f : 0.0f;
    in.holds = fly.prey != kNoEntity && fly.arms ? std::max(0.001f, fly.held) : 0.0f;
    return in;
}

FlightPoseIn flightPoseBetween(const ThingView& before, const ThingView& now, float t) {
    const FlightPoseIn b = flightPoseIn(now);
    // On its feet too, with somebody half way up into its arms.
    const auto shown = [](const ThingView::Flying& fly) { return fly.on || (fly.arms && fly.prey != kNoEntity); };
    if (!shown(before.flying) || !shown(now.flying)) {
        return b;
    }
    const FlightPoseIn a = flightPoseIn(before);
    FlightPoseIn out = t < 0.5f ? a : b;
    out.lift = poseMix(a.lift, b.lift, t);
    out.slope = poseMix(a.slope, b.slope, t);
    out.bank = poseMix(a.bank, b.bank, t);
    out.pitch = poseMix(a.pitch, b.pitch, t);
    out.flap = poseMix(a.flap, b.flap, t);
    out.spread = poseMix(a.spread, b.spread, t);
    out.holds = poseMix(a.holds, b.holds, t);
    const float beat = poseMix(a.beat, b.beat < a.beat - 0.4f ? b.beat + 1.0f : b.beat, t);  // round to the next stroke
    out.beat = beat >= 1.0f ? beat - 1.0f : beat;
    if (a.phase == b.phase) {
        out.seconds = poseMix(a.seconds, b.seconds, t);
    }
    if (a.attack == b.attack && b.attack != FlightAttack::None) {
        out.blow = std::fabs(b.blow - a.blow) < 0.3f ? poseMix(a.blow, b.blow, t) : b.blow;
    }
    return out;
}

void flightPoseAim(FlightPoseIn& in, FlightAimKind kind, float dx, float dy, float dz, float yaw) {
    const float far = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (far < 0.2f) {
        in.aim = 0.0f;
        return;
    }
    const float ahead = dx * std::cos(yaw) + dy * std::sin(yaw);
    const float toRight = -dx * std::sin(yaw) + dy * std::cos(yaw);
    in.aim = 1.0f;
    in.aims = kind;
    in.aimAt = PoseVec{-toRight / far, -ahead / far, dz / far};
}

void flightPoseGround(const Map& map, float x, float y, int level, float yaw, FlightPoseIn& in) {
    constexpr float kHeel = 0.30f;   // metres behind the feet...
    constexpr float kClaws = 0.33f;  // ...and ahead of them where the ground counts
    constexpr float kApart = 0.17f;  // from the middle to a foot
    constexpr float kSteepest = 0.7f;
    const float ahead[2] = {std::cos(yaw), std::sin(yaw)};
    const float left[2] = {ahead[1], -ahead[0]};
    const auto high = [&](float on, float aside) { return map.heightAt(x + ahead[0] * on + left[0] * aside, y + ahead[1] * on + left[1] * aside, level); };
    // The lie of the ground goes by what is under the feet and behind them, so that past an edge the toes find nothing and shut.
    const float under = high(0.0f, 0.0f);
    const float climbs = poseClamp((under - high(-kHeel, 0.0f)) / kHeel, -kSteepest, kSteepest);
    const float leans = poseClamp((high(0.0f, kApart) - high(0.0f, -kApart)) / (2.0f * kApart), -kSteepest, kSteepest);
    in.ground = poseUnit(PoseVec{-leans, climbs, 1.0f});
    for (size_t side = 0; side < 2; ++side) {
        const float aside = side == 0 ? kApart : -kApart;
        in.falls[side] = poseClamp(under + climbs * kClaws + leans * aside - high(kClaws, aside), -kToeReach, kToeReach);
    }
}

}  // namespace colony
