#include "ColonySim/Loose.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <doctest.h>
#include <vector>

// Worn cloth on a limp body (docs/design/loose-things.md, "Cloth on the dead").
using namespace colony::loose;

namespace {

Rules drapeRules() {
    Rules rules;
    JointKind cloth;
    cloth.words = {"drape"};
    cloth.way = JointKind::Way::Drape;
    JointKind leg;
    leg.words = {"thigh"};
    leg.bend = 1.1f;
    rules.joints = {cloth, leg};
    return rules;
}

void drapeRing(Bone& bone, float radius, float low, float high) {
    for (int i = 0; i < 16; ++i) {
        const float a = 0.3927f * static_cast<float>(i);
        for (const float z : {low, (low + high) * 0.5f, high}) bone.skin.push_back({bone.at.x + std::cos(a) * radius, bone.at.y + std::sin(a) * radius, z});
    }
}

// A trunk on two legs in a wide robe of eight strips, three bones each.
std::vector<Bone> drapeRobed() {
    std::vector<Bone> bones;
    Bone hips{"Hips", -1, {0.0f, 0.0f, 0.9f}, {}};
    drapeRing(hips, 0.16f, 0.85f, 1.7f);
    bones.push_back(hips);
    for (int side = -1; side <= 1; side += 2) {
        Bone leg{"thigh", 0, {0.1f * static_cast<float>(side), 0.0f, 0.88f}, {}};
        drapeRing(leg, 0.07f, 0.0f, 0.88f);
        bones.push_back(leg);
    }
    for (int row = 0; row < 3; ++row) {
        for (int i = 0; i < 8; ++i) {
            const float a = 0.7854f * static_cast<float>(i);
            const float out = 0.2f + 0.12f * static_cast<float>(row);
            Bone strip{"drape", row == 0 ? 0 : 3 + (row - 1) * 8 + i, {std::cos(a) * out, std::sin(a) * out, 0.95f - 0.3f * static_cast<float>(row)}, {}};
            strip.skin = {strip.at, {std::cos(a) * (out + 0.12f), std::sin(a) * (out + 0.12f), 0.66f - 0.3f * static_cast<float>(row)}};
            bones.push_back(strip);
        }
    }
    return bones;
}

float drapeApart(const V3& a, const V3& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

V3 drapeAt(const Pose& pose, const V3& p) {
    const V3 q = turn(pose.turned, p);
    return {pose.at.x + q.x, pose.at.y + q.y, pose.at.z + q.z};
}

}  // namespace

TEST_CASE("A robe is no part of the body that falls in it") {
    const std::vector<Bone> bones = drapeRobed();
    const Limbs limbs = readLimbs(bones, drapeRules());
    CHECK(limbs.parts.size() == 3);
    CHECK(limbs.drapes[0] == 0);
    CHECK(limbs.drapes.back() == 1);
    CHECK(limbs.partOf.back() == 0);
    // As wide as the trunk, not as the hem.
    for (const V3& c : limbs.parts[0].shape->corners) CHECK(std::hypot(c.x, c.y) < 0.25f);
}

TEST_CASE("A robe that is all there is falls as a thing of its own") {
    std::vector<Bone> bones = drapeRobed();
    for (size_t i = 0; i < 3; ++i) bones[i].skin.clear();
    const Limbs limbs = readLimbs(bones, drapeRules());
    CHECK(!limbs.parts.empty());
    CHECK(std::count(limbs.drapes.begin(), limbs.drapes.end(), uint8_t{1}) == 0);
}

TEST_CASE("The robe starts as it was drawn, falls over the body and comes to lie on the ground") {
    const std::vector<Bone> bones = drapeRobed();
    const Rules rules = drapeRules();
    const Limbs limbs = readLimbs(bones, rules);
    Drape drape(bones, limbs, std::vector<Pose>(bones.size()));
    CHECK(drape.any());
    CHECK(drape.bone(0) == nullptr);
    LooseWorld world(rules);
    Lump body;
    body.kind = Kind::Flesh;
    body.kg = 80.0f;
    const Id id = world.addJointed(limbs.parts, body);
    world.fling(id, {0.0f, 2.0f, 0.0f}, {});
    const auto floor = [&world](float x, float y, float z) { return world.floorAt(x, y, z); };
    std::vector<Pose> before;
    for (size_t b = 0; b < bones.size(); ++b) before.push_back(drape.bone(b) != nullptr ? *drape.bone(b) : Pose{});
    float jump = 0.0f, longest = 0.0f, deepest = 0.0f;
    bool lies = false;
    for (int frame = 0; frame < 60 * 14 && !lies; ++frame) {
        world.step(1.0f / 60.0f);
        std::vector<Pose> parts(limbs.parts.size());
        for (size_t p = 0; p < parts.size(); ++p) world.partPose(id, static_cast<int>(p), parts[p]);
        drape.step(1.0f / 60.0f, parts, floor);
        for (size_t b = 3; b < bones.size(); ++b) {
            const Pose now = *drape.bone(b);
            const V3 top = drapeAt(now, bones[b].at);
            const V3 end = drapeAt(now, bones[b].skin.back());
            jump = std::max(jump, drapeApart(end, drapeAt(before[b], bones[b].skin.back())));
            // Each strip hangs from the one before it.
            const Pose on = bones[b].parent == 0 ? parts[0] : *drape.bone(static_cast<size_t>(bones[b].parent));
            longest = std::max(longest, drapeApart(top, drapeAt(on, bones[b].at)));
            if (frame > 120) deepest = std::max(deepest, -end.z);
            before[b] = now;
        }
        lies = world.still(id) && drape.still();
    }
    CHECK(lies);
    CHECK(jump < 0.35f);     // no strip jumps in a frame
    CHECK(longest < 0.06f);  // none comes off
    CHECK(deepest < 0.06f);
    float high = 0.0f;
    for (size_t b = 3; b < bones.size(); ++b) high = std::max(high, drapeAt(*drape.bone(b), bones[b].at).z);
    CHECK(high < 0.75f);  // it does not stand up by itself
}

TEST_CASE("A leg that kicks stays in the robe") {
    const std::vector<Bone> bones = drapeRobed();
    const Limbs limbs = readLimbs(bones, drapeRules());
    Drape drape(bones, limbs, std::vector<Pose>(bones.size()));
    const size_t leg = 1;
    const size_t part = static_cast<size_t>(limbs.partOf[leg]);
    const V3 hip = bones[leg].at;
    for (int frame = 0; frame < 90; ++frame) {
        // Forwards to 63 degrees in a sixth of a second, and there it stays.
        const float half = 0.55f * std::min(static_cast<float>(frame) / 10.0f, 1.0f);
        std::vector<Pose> parts(limbs.parts.size());
        Pose& pose = parts[part];
        pose.turned = {std::sin(half), 0.0f, 0.0f, std::cos(half)};
        const V3 at = turn(pose.turned, hip);
        pose.at = {hip.x - at.x, hip.y - at.y, hip.z - at.z};
        drape.step(1.0f / 60.0f, parts, [](float, float, float) { return -5.0f; });
        const V3 front = turn(pose.turned, V3{0.0f, 1.0f, 0.0f});
        // The strip before the leg and the one behind it: on their own side of it all the way down.
        for (int row = 0; row < 3; ++row) {
            for (const int i : {3, 5}) {
                const size_t strip = static_cast<size_t>(3 + row * 8 + i);
                const V3 end = drapeAt(*drape.bone(strip), bones[strip].skin.back());
                const V3 off{end.x - hip.x, end.y - hip.y, end.z - hip.z};
                const float side = off.x * front.x + off.y * front.y + off.z * front.z;
                CHECK((i == 3 ? side : -side) > 0.04f);
            }
        }
    }
}
