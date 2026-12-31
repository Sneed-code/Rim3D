// Laying an egg, posed by rule (EggPose.h, docs/design/egg-laying.md "The motion").
#include "ColonySim/EggPose.h"

#include "PoseMath.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kEggSquatHips = 0.36f;  // how high the pelvis is squatting, of standing
constexpr float kEggLean = 0.26f;       // radians the trunk leans forward squatting
constexpr float kEggStance = 0.205f;    // metres each ankle is to the side
constexpr float kEggToesOut = 0.42f;    // radians the feet and knees turn out
constexpr float kEggStepHigh = 0.20f;   // where the foot on the bed stands, metres in from the edge
constexpr float kEggStepLow = -0.28f;   // and the one on the floor
constexpr float kEggStepClose = -0.21f;  // before a high edge the foot goes up here
constexpr float kEggLag = 0.06f;        // the hips stay back meanwhile

// The turn that brings y to `along` and z to `up`. Straight from its three axes: a swing from y has no answer for a thigh held straight out ahead (-y).
PoseTurn eggFrame(const PoseVec& along, const PoseVec& up) {
    const PoseVec y = poseUnit(along);
    const PoseVec z = poseUnit(up - y * poseDot(up, y));
    const PoseVec x = poseCross(y, z);
    const std::array<float, 4> four{1.0f + x.x + y.y + z.z, 1.0f + x.x - y.y - z.z, 1.0f - x.x + y.y - z.z, 1.0f - x.x - y.y + z.z};
    const auto most = static_cast<size_t>(std::max_element(four.begin(), four.end()) - four.begin());
    const float half = 0.5f / std::sqrt(four[most]);
    const float whole = four[most] * half;
    PoseTurn t;
    if (most == 0) {
        t = PoseTurn{(y.z - z.y) * half, (z.x - x.z) * half, (x.y - y.x) * half, whole};
    } else if (most == 1) {
        t = PoseTurn{whole, (x.y + y.x) * half, (x.z + z.x) * half, (y.z - z.y) * half};
    } else if (most == 2) {
        t = PoseTurn{(x.y + y.x) * half, whole, (y.z + z.y) * half, (z.x - x.z) * half};
    } else {
        t = PoseTurn{(x.z + z.x) * half, (y.z + z.y) * half, whole, (x.y - y.x) * half};
    }
    return t;
}

// Bends a limb of two parts so that its end comes to `end` with the middle joint towards `bend`. All from the body's point.
void eggReach(FlightPose& pose, const std::array<PoseVec, kPoseBones>& at, int upper, float upperLong, float lowerLong, PoseVec end, const PoseVec& bend) {
    const auto up = static_cast<size_t>(upper);
    const PoseVec restUp = FlightPoser::jointAtRest(upper + 1) - FlightPoser::jointAtRest(upper);
    const PoseVec restLow = FlightPoser::jointAtRest(upper + 2) - FlightPoser::jointAtRest(upper + 1);
    const float a = poseLen(restUp) * upperLong;
    const float b = poseLen(restLow) * lowerLong;
    const PoseVec to = end - at[up];
    const float far = poseClamp(poseLen(to), std::fabs(a - b) + 0.02f, 0.998f * (a + b));
    const PoseVec way = poseUnit(to);
    const float along = (a * a - b * b + far * far) / (2.0f * far);
    const PoseVec side = poseUnit(bend - way * poseDot(bend, way));
    const PoseVec knee = way * along + side * std::sqrt(std::max(0.0f, a * a - along * along));
    // The hinge keeps its axis: first the whole limb turned so that its own bending plane is the wanted one.
    const PoseVec front = upper == static_cast<int>(PoseBone::ThighL) || upper == static_cast<int>(PoseBone::ThighR) ? PoseVec{0.0f, -1.0f, 0.0f} : PoseVec{0.0f, 1.0f, 0.0f};
    // Ahead of each part is square to it in that plane, also when a leg is folded so far that the thigh points back past the foot.
    const PoseVec hinge = poseCross(way, side);
    const auto aim = [&front, &hinge](const PoseVec& rest, const PoseVec& now) {
        return eggFrame(now, poseCross(hinge, now)) * eggFrame(rest, front).back();
    };
    pose.bone[up] = aim(restUp, knee);
    pose.bone[up + 1] = aim(restLow, way * far - knee);
}

// How far down she has to stay under something low, of a whole squat. Standing she is about 1.76 m high (at height 1), squatting 1.14.
float eggCrouch(const EggPoseIn& in) {
    const float tall = 1.76f + 0.9f * (in.legs - 1.0f);
    return in.room > 0.0f ? poseClamp((tall + 0.04f - in.room) / 0.62f, 0.0f, 1.0f) : 0.0f;
}

// Up at `from`, down at `to`, both softly.
float eggBump(float v, float from, float full, float fades, float to) { return poseEase(v, from, full) * (1.0f - poseEase(v, fades, to)); }

}  // namespace

void eggPose(const EggPoseIn& in, FlightPose& pose, EggLook& look) {
    look = EggLook{};
    const auto within = [&in](EggPhase p) { return in.phase < p ? 0.0f : in.phase > p ? 1.0f : poseClamp(in.share, 0.0f, 1.0f); };
    const float undress = within(EggPhase::Undress);
    const float dress = within(EggPhase::Dress);
    const float strain = within(EggPhase::Strain);
    const float drop = within(EggPhase::Drop);
    const float lookDown = within(EggPhase::Look);

    // ---- What she does ----
    look.bare = eggBare(in.phase, in.share);
    const float down = poseEase(within(EggPhase::Squat), 0.0f, 1.0f) * (1.0f - poseEase(within(EggPhase::Rise), 0.0f, 1.0f));
    const float squat = down + (1.0f - down) * eggCrouch(in);
    // Bent down to the ankles and up again, once for off and once for on.
    const float stoop = std::max(eggBump(undress, 0.22f, 0.58f, 0.64f, 1.0f), eggBump(dress, 0.0f, 0.36f, 0.42f, 0.78f));
    // Each push: a breath in, held, and let go; the last one the longest.
    float push = 0.0f;
    float breath = 0.0f;
    if (in.phase == EggPhase::Strain) {
        const float each = strain * static_cast<float>(kEggPushes);
        const float at = each - std::floor(std::min(each, static_cast<float>(kEggPushes) - 0.001f));
        const bool last = each >= static_cast<float>(kEggPushes) - 1.0f;
        breath = eggBump(at, 0.0f, 0.20f, 0.24f, 0.36f);
        push = poseEase(at, 0.22f, 0.40f) * (last ? 1.0f : 1.0f - poseEase(at, 0.76f, 0.96f)) * (last ? 1.0f : 0.72f);
    } else if (in.phase == EggPhase::Drop) {
        push = 1.0f - poseEase(drop, 0.0f, 0.16f);
    }
    look.strain = push;
    const float after = in.phase == EggPhase::Drop ? poseEase(drop, 0.10f, 0.45f) : in.phase == EggPhase::Look ? 1.0f - poseEase(lookDown, 0.0f, 0.55f) * 0.6f
                        : in.phase == EggPhase::Rise ? 0.4f * (1.0f - in.share) : 0.0f;
    look.relief = after;
    look.down = in.phase == EggPhase::Look ? poseEase(lookDown, 0.12f, 0.36f) : in.phase == EggPhase::Rise ? 1.0f - poseEase(in.share, 0.1f, 0.6f) : 0.0f;
    const float tremble = push * (0.0022f * std::sin(in.time * 51.0f) + 0.0016f * std::sin(in.time * 37.0f + 1.0f));
    const float calm = std::sin(in.time * 1.5f);

    // ---- The trunk ----
    const PoseVec rest = FlightPoser::jointAtRest(0);
    const float legLong = in.legs;
    const float ankle = 0.0668f + in.heel;
    const float standing = ankle + (rest.z - 0.0668f) * legLong;
    const float low = std::max(ankle + 0.17f, standing * kEggSquatHips);
    pose.hips = PoseVec{0.0f, rest.y + 0.10f * squat + 0.05f * stoop * (1.0f - squat), poseMix(standing, low, std::max(squat, 0.42f * stoop))};
    pose.hips.z += -0.020f * push + 0.022f * breath + 0.030f * after * squat + tremble;
    const float lean = kEggLean * squat + 0.09f * push - 0.08f * breath - 0.10f * after * squat + 0.30f * stoop * (1.0f - squat);
    const float curl = 0.05f * squat + 0.09f * push - 0.05f * breath - 0.03f * after + 0.16f * stoop + 0.008f * calm;
    pose.bone[0] = poseX(lean);
    for (size_t i = 1; i <= 3; ++i) {
        pose.bone[i] = pose.bone[i - 1] * poseX(curl);
    }
    // The head: down into the push, up and a little back in relief, then down to what lies there.
    const float back = lean + 3.0f * curl;
    const float faces = 0.10f * squat + 0.30f * push - 0.16f * breath - 0.30f * after * (1.0f - look.down) + 0.62f * look.down + 0.50f * stoop;
    const float nod = poseClamp(faces - back, -1.1f, 0.6f);
    pose.bone[4] = pose.bone[3] * poseX(0.45f * nod);
    pose.bone[5] = pose.bone[4] * poseX(0.55f * nod) * poseY(0.05f * after * calm);

    std::array<PoseVec, kPoseBones> at{};
    const auto joints = [&](size_t from, size_t to) {
        for (size_t i = from; i <= to; ++i) {
            const int parent = poseBoneParent(static_cast<int>(i));
            const auto p = static_cast<size_t>(parent);
            at[i] = at[p] + pose.bone[p].turn(FlightPoser::jointAtRest(static_cast<int>(i)) - FlightPoser::jointAtRest(parent));
        }
    };
    at[0] = pose.hips;
    joints(1, 5);

    // ---- The legs: both soles flat, the knees out over the feet ----
    // The thigh and the shin share the legs' length as FlightPoseIn has them.
    const float thighRest = poseLen(FlightPoser::jointAtRest(11) - FlightPoser::jointAtRest(10));
    const float shinRest = poseLen(FlightPoser::jointAtRest(12) - FlightPoser::jointAtRest(11));
    const float thighLong = legLong * (thighRest + shinRest) / (thighRest + shinRest * in.shin);
    const float shinLong = thighLong * in.shin;
    std::array<PoseVec, 2> knee{};
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;
        const int thigh = static_cast<int>(side == 0 ? PoseBone::ThighL : PoseBone::ThighR);
        const auto t = static_cast<size_t>(thigh);
        at[t] = at[0] + pose.bone[0].turn(FlightPoser::jointAtRest(thigh) - rest);
        const float opens = std::max(squat, 0.35f * stoop);
        const PoseVec foot{way * poseMix(0.1616f, kEggStance, opens), -0.0271f + 0.02f * squat, ankle};
        const float out = way * kEggToesOut * opens;
        const PoseVec ahead = poseZ(out).turn(PoseVec{0.0f, -1.0f, 0.0f});
        eggReach(pose, at, thigh, thighLong, shinLong, foot, ahead + PoseVec{0.0f, 0.0f, 0.05f});
        knee[static_cast<size_t>(side)] = at[t] + pose.bone[t].turn((FlightPoser::jointAtRest(thigh + 1) - FlightPoser::jointAtRest(thigh)) * thighLong);
        pose.bone[t + 2] = poseZ(in.onBed && !in.human ? 0.1f * out : out);
        pose.bone[t + 3] = pose.bone[t + 2];
        pose.foot[static_cast<size_t>(side)] = foot;
        pose.toe[static_cast<size_t>(side)].fill(in.human ? 0.0f : in.toes + 0.04f * push);  // the talons take hold: a centimetre, no more, or they go through what she squats on
    }

    // ---- The arms: hands at the waistband and down with it; squatting, on the knees ----
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;
        const auto s = static_cast<size_t>(side);
        const auto clavicle = static_cast<size_t>(side == 0 ? PoseBone::ClavicleL : PoseBone::ClavicleR);
        pose.bone[clavicle] = pose.bone[3] * poseY(way * (0.10f * breath - 0.06f * after - 0.05f * push));
        at[clavicle] = at[3] + pose.bone[3].turn(FlightPoser::jointAtRest(static_cast<int>(clavicle)) - FlightPoser::jointAtRest(3));
        at[clavicle + 1] = at[clavicle] + pose.bone[clavicle].turn(FlightPoser::jointAtRest(static_cast<int>(clavicle) + 1) - FlightPoser::jointAtRest(static_cast<int>(clavicle)));
        const PoseVec shoulder = at[clavicle + 1];
        const PoseVec hangs = shoulder + PoseVec{way * 0.10f, -0.06f, -0.44f};
        const PoseVec waist = pose.hips + pose.bone[0].turn(PoseVec{way * 0.185f, -0.045f, 0.10f});
        const PoseVec shinSide = knee[s] + PoseVec{way * 0.055f, -0.05f, -0.09f};
        const PoseVec onKnee = knee[s] + PoseVec{way * -0.01f, 0.015f, 0.055f - 0.01f * push};
        const float busy = std::max(eggBump(undress, 0.0f, 0.22f, 0.72f, 1.0f), eggBump(dress, 0.0f, 0.24f, 0.82f, 1.0f));
        PoseVec hand = hangs + (waist - hangs) * busy;
        hand = hand + (shinSide - hand) * stoop;
        hand = hand + (onKnee - hand) * squat;
        const PoseVec elbow = PoseVec{way * poseMix(0.55f, 0.95f, squat), poseMix(1.0f, 0.35f, squat), -0.25f};
        eggReach(pose, at, static_cast<int>(clavicle) + 1, 1.0f, 1.0f, hand, elbow);
        // Flat on the knee, else as the forearm goes.
        const PoseTurn fore = pose.bone[clavicle + 2];
        pose.bone[clavicle + 3] = poseBlend(fore, poseSwing(fore.turn(FlightPoser::jointAtRest(static_cast<int>(clavicle) + 3) - FlightPoser::jointAtRest(static_cast<int>(clavicle) + 2)), PoseVec{way * 0.05f, -0.62f, -0.70f}) * fore, 0.7f * squat);
    }
}

void eggStart(const EggPoseIn& in, PoseVec& at, PoseVec& speed) {
    EggPoseIn then = in;
    then.phase = EggPhase::Drop;
    then.share = 0.0f;
    FlightPose pose;
    EggLook look;
    eggPose(then, pose, look);
    at = PoseVec{0.0f, pose.hips.y - 0.02f, std::max(0.12f, pose.hips.z - 0.13f)};
    // Bedding gives and holds it: it stays between her feet, clear of the talons. On hard ground it rolls out in front of them.
    speed = PoseVec{0.0f, in.onBed ? -0.6f : -0.8f, -0.3f};
}

float eggStepBefore(float rise) { return kEggStepReach + 0.30f * poseEase(rise, 0.10f, 0.55f); }

float eggStepLift(const EggStep& step) { return step.rise * poseEase(step.at, -0.10f, 0.32f); }

void eggStepPose(const EggPoseIn& in, const EggStep& step, FlightPose& pose) {
    const float before = eggStepBefore(step.rise);
    const float high = (before - kEggStepReach) / 0.30f;  // 0 for a low step, 1 for a high one
    const float at = poseClamp(step.at, -before, kEggStepReach);
    const float lift = eggStepLift(step);
    const float busy = poseEase(at, -before, -0.10f) * (1.0f - poseEase(at, 0.10f, kEggStepReach));
    const PoseVec rest = FlightPoser::jointAtRest(0);
    const float ankle = 0.0668f + in.heel;
    const float standing = ankle + (rest.z - 0.0668f) * in.legs;
    const float bent = eggCrouch(in) * poseEase(at, -0.10f, 0.34f);  // under a canopy she goes in stooping
    pose.hips = PoseVec{0.0f, rest.y + 0.10f * bent + kEggLag * high * busy * (step.down ? -1.0f : 1.0f), poseMix(standing - 0.05f * busy, std::max(ankle + 0.17f, standing * kEggSquatHips), bent)};
    pose.bone[0] = poseX(0.16f * busy + kEggLean * bent);
    for (size_t i = 1; i <= 3; ++i) {
        pose.bone[i] = pose.bone[i - 1] * poseX(0.05f * busy);
    }
    pose.bone[4] = pose.bone[3] * poseX(-0.05f * busy);
    pose.bone[5] = pose.bone[4] * poseX(0.04f * busy);

    std::array<PoseVec, kPoseBones> joint{};
    joint[0] = pose.hips;
    const auto put = [&](size_t i, size_t parent) {
        joint[i] = joint[parent] + pose.bone[parent].turn(FlightPoser::jointAtRest(static_cast<int>(i)) - FlightPoser::jointAtRest(static_cast<int>(parent)));
    };
    for (size_t i = 1; i <= 3; ++i) {
        put(i, i - 1);
    }
    const float thighRest = poseLen(FlightPoser::jointAtRest(11) - FlightPoser::jointAtRest(10));
    const float shinRest = poseLen(FlightPoser::jointAtRest(12) - FlightPoser::jointAtRest(11));
    const float thighLong = in.legs * (thighRest + shinRest) / (thighRest + shinRest * in.shin);
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;
        const auto s = static_cast<size_t>(side);
        // The left foot is the one that is up first and down last. Each goes up before it goes in over the edge.
        const float moved = side == 0 ? (at + before) / (0.32f + before - kEggStepReach) : (at + 0.08f) / 0.42f;
        const float in01 = poseEase(moved, poseMix(0.30f, 0.48f, high), 1.0f);
        const float near01 = poseEase(moved, 0.0f, 0.45f) * high;
        const float up01 = poseEase(moved, 0.0f, 0.55f);
        const float over = side == 0 ? poseMix(poseMix(-before, kEggStepClose, near01), kEggStepHigh, in01) : poseMix(kEggStepLow, kEggStepReach - 0.02f, in01);
        const float clear = poseMix(0.07f, 0.04f, high) * eggBump(moved, 0.0f, 0.5f, 0.55f, 1.0f);
        const PoseVec foot{way * 0.105f, -0.0271f - (over - at) * (step.down ? -1.0f : 1.0f), ankle + step.rise * up01 + clear - lift};
        const auto t = static_cast<size_t>(side == 0 ? PoseBone::ThighL : PoseBone::ThighR);
        put(t, 0);
        // The knee comes up in front of a leg that hangs, and above one that is held out ahead: always square to the leg.
        const PoseVec leg = poseUnit(foot - joint[t]);
        const PoseVec ahead = poseUnit(PoseVec{0.0f, leg.z, -leg.y}) + PoseVec{way * 0.08f, 0.0f, 0.0f};
        eggReach(pose, joint, static_cast<int>(t), thighLong, thighLong * in.shin, foot, ahead);
        pose.bone[t + 2] = PoseTurn{};
        pose.bone[t + 3] = PoseTurn{};
        pose.foot[s] = foot;
        pose.toe[s].fill(in.human ? 0.0f : in.toes);
        const auto c = static_cast<size_t>(side == 0 ? PoseBone::ClavicleL : PoseBone::ClavicleR);
        pose.bone[c] = pose.bone[3];
        put(c, 3);
        put(c + 1, c);
        eggReach(pose, joint, static_cast<int>(c) + 1, 1.0f, 1.0f, joint[c + 1] + PoseVec{way * (0.10f + 0.07f * busy), -0.05f - 0.06f * busy, -0.44f}, PoseVec{way * 0.55f, 1.0f, -0.25f});
        pose.bone[c + 3] = pose.bone[c + 2];
    }
}

}  // namespace colony
