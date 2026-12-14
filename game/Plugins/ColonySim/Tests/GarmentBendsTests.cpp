#include "ColonySim/GarmentBends.h"

#include <doctest.h>

#include <cmath>
#include <cstring>
#include <string>

using colony::BendJoints;
using colony::BendVec;
namespace bends = colony::bends;

namespace {

// The CreatorFemale rig's rest pose (Blender, cm: x to her left, -y forward, z up): an A pose.
BendJoints garmentBendsRest() {
    BendJoints j;
    j.pelvis = {0.0f, -2.17f, 80.8f};
    j.neck = {0.0f, 0.1f, 131.5f};
    j.thighL = {9.4f, -1.64f, 79.6f};
    j.thighR = {-9.4f, -1.64f, 79.6f};
    j.calfL = {13.27f, -4.69f, 45.15f};
    j.calfR = {-13.27f, -4.69f, 45.15f};
    j.footL = {16.16f, -2.71f, 6.68f};
    j.footR = {-16.16f, -2.71f, 6.68f};
    j.ballL = {16.82f, -13.33f, 1.06f};
    j.upperarmL = {15.37f, -2.05f, 123.13f};
    j.upperarmR = {-15.37f, -2.05f, 123.13f};
    j.lowerarmL = {30.8f, -2.42f, 106.3f};
    j.lowerarmR = {-30.8f, -2.42f, 106.3f};
    j.handL = {41.54f, -15.51f, 94.53f};
    j.handR = {-41.54f, -15.51f, 94.53f};
    return j;
}

// Puts the left upper arm along (side, forward, up) of the rest frame, keeping its length (the forearm and hand move
// with it).
void garmentBendsAimArm(BendJoints& j, const bends::Frame& f, float side, float fwd, float up) {
    const BendVec d = bends::unit({side, fwd, up});
    const BendVec world = {f.side.x * d.x + f.forward.x * d.y + f.up.x * d.z, f.side.y * d.x + f.forward.y * d.y + f.up.y * d.z,
                           f.side.z * d.x + f.forward.z * d.y + f.up.z * d.z};
    const BendVec old = bends::sub(j.lowerarmL, j.upperarmL);
    const float len = std::sqrt(bends::dot(old, old));
    const BendVec moved = {j.upperarmL.x + world.x * len, j.upperarmL.y + world.y * len, j.upperarmL.z + world.z * len};
    const BendVec shift = bends::sub(moved, j.lowerarmL);
    j.lowerarmL = moved;
    j.handL = {j.handL.x + shift.x, j.handL.y + shift.y, j.handL.z + shift.z};
}

int garmentBendsIndex(const char* name) {
    char buf[64];
    for (int i = 0; i < bends::kMorphCount; ++i) {
        bends::morphName(i, buf, sizeof(buf));
        if (std::strcmp(buf, name) == 0) {
            return i;
        }
    }
    return -1;
}

BendJoints garmentBendsMirror(BendJoints j) {
    for (BendVec* v : {&j.pelvis, &j.neck, &j.thighL, &j.thighR, &j.calfL, &j.calfR, &j.footL, &j.footR, &j.ballL, &j.upperarmL,
                       &j.upperarmR, &j.lowerarmL, &j.lowerarmR, &j.handL, &j.handR}) {
        v->y = -v->y;  // Unreal's axes are Blender's mirrored
    }
    return j;
}

}  // namespace

TEST_CASE("Garment bends: names, rest and examples") {
    char buf[64];
    bends::morphName(0, buf, sizeof(buf));
    CHECK(std::string(buf) == "Bend_ArmDown_l");
    bends::morphName(6, buf, sizeof(buf));
    CHECK(std::string(buf) == "Bend_Elbow_l");
    bends::morphName(12, buf, sizeof(buf));
    CHECK(std::string(buf) == "Bend_Knee_l");
    bends::morphName(13, buf, sizeof(buf));
    CHECK(std::string(buf) == "Bend_ArmDown_r");
    CHECK(bends::kMorphCount == 26);

    const BendJoints rest = garmentBendsRest();
    const bends::Frame frame = bends::restFrame(rest);
    CHECK(frame.forward.y < -0.9f);  // the toes point to -y: forward
    const bends::Features restF = bends::features(rest, frame);
    for (float w : bends::weights(restF, restF)) {
        CHECK(w == doctest::Approx(0.0f));
    }

    // The arm straight down at her side: all of ArmDown, nothing on the right side.
    BendJoints down = rest;
    garmentBendsAimArm(down, frame, 0.12f, 0.05f, -1.0f);
    const auto w = bends::weights(bends::features(down, frame), restF);
    CHECK(w[static_cast<std::size_t>(garmentBendsIndex("Bend_ArmDown_l"))] == doctest::Approx(1.0f).epsilon(0.001));
    CHECK(w[static_cast<std::size_t>(garmentBendsIndex("Bend_ArmUp_l"))] == doctest::Approx(0.0f));
    CHECK(w[static_cast<std::size_t>(garmentBendsIndex("Bend_ArmDown_r"))] == doctest::Approx(0.0f));

    // Half way between rest and level out to the side: some ArmSide, all the shares under 1.
    BendJoints half = rest;
    garmentBendsAimArm(half, frame, 0.85f, 0.0f, -0.35f);
    const auto h = bends::weights(bends::features(half, frame), restF);
    float sum = 0.0f;
    for (int i = 0; i < 6; ++i) {
        sum += h[static_cast<std::size_t>(i)];
    }
    CHECK(h[static_cast<std::size_t>(garmentBendsIndex("Bend_ArmSide_l"))] > 0.2f);
    CHECK(sum < 1.0f);
}

TEST_CASE("Garment bends: elbows and knees, and mirrored axes give the same weights") {
    const BendJoints rest = garmentBendsRest();
    const bends::Frame frame = bends::restFrame(rest);
    const bends::Features restF = bends::features(rest, frame);
    // The right knee bent: the shin swung back to 130 degrees from the thigh.
    BendJoints bent = rest;
    const BendVec thigh = bends::unit(bends::sub(rest.calfR, rest.thighR));
    const float len = std::sqrt(bends::dot(bends::sub(rest.footR, rest.calfR), bends::sub(rest.footR, rest.calfR)));
    const float a = 130.0f / 57.29578f;
    const BendVec back = bends::scale(frame.forward, -1.0f);
    const BendVec shin = bends::unit({thigh.x * std::cos(a) + back.x * std::sin(a), thigh.y * std::cos(a) + back.y * std::sin(a),
                                      thigh.z * std::cos(a) + back.z * std::sin(a)});
    bent.footR = {rest.calfR.x + shin.x * len, rest.calfR.y + shin.y * len, rest.calfR.z + shin.z * len};
    const auto w = bends::weights(bends::features(bent, frame), restF);
    CHECK(w[static_cast<std::size_t>(garmentBendsIndex("Bend_Knee_r"))] > 0.95f);
    CHECK(w[static_cast<std::size_t>(garmentBendsIndex("Bend_Knee_l"))] == doctest::Approx(0.0f));

    // Mirrored (as Unreal sees the same skeleton): the frame flips with it, so every weight is the same.
    BendJoints down = rest;
    garmentBendsAimArm(down, frame, 0.1f, 1.0f, 0.0f);
    const auto plain = bends::weights(bends::features(down, frame), restF);
    const BendJoints mRest = garmentBendsMirror(rest);
    const bends::Frame mFrame = bends::restFrame(mRest);
    const auto mirrored = bends::weights(bends::features(garmentBendsMirror(down), mFrame), bends::features(mRest, mFrame));
    for (std::size_t i = 0; i < plain.size(); ++i) {
        CHECK(mirrored[i] == doctest::Approx(plain[i]).epsilon(0.001));
    }
    CHECK(plain[static_cast<std::size_t>(garmentBendsIndex("Bend_ArmFront_l"))] == doctest::Approx(1.0f).epsilon(0.001));
}
