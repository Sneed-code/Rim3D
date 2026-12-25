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

PoseTurn eggFrame(const PoseVec& along, const PoseVec& up) {
    const PoseVec y = poseUnit(along);
    const PoseVec z = poseUnit(up - y * poseDot(up, y));
    // The turn that brings y to `along` and z to `up`.
    const PoseTurn first = poseSwing(PoseVec{0.0f, 1.0f, 0.0f}, y);
    const PoseVec over = first.turn(PoseVec{0.0f, 0.0f, 1.0f});
    const float c = poseClamp(poseDot(over, z), -1.0f, 1.0f);
    const float s = poseDot(poseCross(over, z), y);
    return poseAbout(y, std::atan2(s, c)) * first;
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
    const auto aim = [&front](const PoseVec& rest, const PoseVec& now, const PoseVec& ahead) {
        return eggFrame(now, ahead) * eggFrame(rest, front).back();
    };
    pose.bone[up] = aim(restUp, knee, side);
    const PoseVec low = way * far - knee;
    pose.bone[up + 1] = aim(restLow, low, side);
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
    const float squat = poseEase(within(EggPhase::Squat), 0.0f, 1.0f) * (1.0f - poseEase(within(EggPhase::Rise), 0.0f, 1.0f));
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
        pose.bone[t + 2] = poseZ(out);
        pose.bone[t + 3] = pose.bone[t + 2];
        pose.foot[static_cast<size_t>(side)] = foot;
        pose.toe[static_cast<size_t>(side)].fill(in.human ? 0.0f : poseMix(in.toes, 0.30f, push));  // the talons dig in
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
    speed = PoseVec{0.0f, -0.8f, -0.3f};
}

}  // namespace colony
