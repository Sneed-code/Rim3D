#include "ColonySim/LegGait.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

using namespace colony;

// These tests check docs/design/insect-motion.md.

namespace {

// A body `pairs` pairs of legs long, 1 m from the middle to a foot at its sides, each leg of three bones.
std::vector<LegChain> gaitLegs(int pairs) {
    std::vector<LegChain> legs;
    for (int p = 0; p < pairs; ++p) {
        const float x = (static_cast<float>(pairs - 1) * 0.5f - static_cast<float>(p)) * 0.7f;
        for (const float side : {1.0f, -1.0f}) {
            LegChain leg;
            leg.pair = p;
            leg.leftSide = side > 0.0f;
            leg.rest = {{x * 0.6f, 0.2f * side, 0.6f}, {x * 0.8f, 0.6f * side, 0.95f}, {x, 0.95f * side, 0.55f}, {x * 1.1f, 1.0f * side, 0.0f}};
            legs.push_back(leg);
        }
    }
    return legs;
}

LegFrame gaitAt(float x, float y, float yaw) {
    LegFrame f;
    f.at = {x, y, 0.0f};
    f.forward = {std::cos(yaw), std::sin(yaw), 0.0f};
    f.left = {-std::sin(yaw), std::cos(yaw), 0.0f};
    return f;
}

float gaitGap(LegVec a, LegVec b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

}  // namespace

TEST_CASE("Leg gait: planted feet never slide, each leg steps, and enough feet stand at any speed") {
    const auto flat = [](LegVec near, LegVec& out) {
        out = {near.x, near.y, 0.0f};
        return true;
    };
    for (const int pairs : {2, 3, 4, 9}) {
        for (const float speed : {0.3f, 1.5f, 5.0f}) {
            CAPTURE(pairs);
            CAPTURE(speed);
            LegGait gait;
            gait.init(gaitLegs(pairs), LegGaitRules{});
            gait.reset(gaitAt(0, 0, 0), flat);
            std::vector<LegVec> had(gait.count());
            std::vector<int> steps(gait.count(), 0);
            int fewest = 99;
            float worst = 0.0f;
            for (int i = 0; i < 360; ++i) {
                std::vector<bool> stood(gait.count());
                for (size_t l = 0; l < gait.count(); ++l) {
                    had[l] = gait.foot(l).at;
                    stood[l] = gait.foot(l).swing < 0.0f;
                }
                const float t = static_cast<float>(i + 1) / 60.0f;
                gait.step(1.0f / 60.0f, gaitAt(speed * t, 0.0f, 0.0f), flat);
                int stand = 0;
                for (size_t l = 0; l < gait.count(); ++l) {
                    const LegFoot& f = gait.foot(l);
                    if (stood[l] && f.swing < 0.0f && !f.landed) {
                        worst = std::max(worst, gaitGap(f.at, had[l]));
                    }
                    CHECK(f.at.z >= -1e-4f);
                    steps[l] += f.landed ? 1 : 0;
                    stand += f.swing < 0.0f ? 1 : 0;
                    if (i > 60) {
                        CHECK(gaitGap(f.at, gait.frame().toWorld(gaitLegs(pairs)[l].rest.back())) < gait.size() * 1.2f);  // it keeps up
                    }
                }
                fewest = std::min(fewest, stand);
            }
            CHECK(worst == 0.0f);
            CHECK(*std::min_element(steps.begin(), steps.end()) >= (speed < 1.0f ? 1 : 3));
            if (speed < 2.0f) {
                CHECK(fewest >= pairs);  // half of them; flat out it may leave the ground
            }
        }
    }
}

TEST_CASE("Leg gait: standing still nothing moves; turning on the spot the feet follow") {
    const auto flat = [](LegVec near, LegVec& out) {
        out = {near.x, near.y, 0.0f};
        return true;
    };
    LegGait gait;
    gait.init(gaitLegs(3), LegGaitRules{});
    gait.reset(gaitAt(0, 0, 0), flat);
    for (int i = 0; i < 60; ++i) {
        gait.step(1.0f / 60.0f, gaitAt(0, 0, 0), flat);
        CHECK(gait.foot(0).swing < 0.0f);
    }
    for (int i = 0; i <= 120; ++i) {
        gait.step(1.0f / 60.0f, gaitAt(0, 0, 1.57f * static_cast<float>(std::min(i, 90)) / 90.0f), flat);
    }
    for (int i = 0; i < 60; ++i) {
        gait.step(1.0f / 60.0f, gaitAt(0, 0, 1.57f), flat);
    }
    const std::vector<LegChain> legs = gaitLegs(3);
    for (size_t l = 0; l < gait.count(); ++l) {
        CHECK(gaitGap(gait.foot(l).at, gaitAt(0, 0, 1.57f).toWorld(legs[l].rest.back())) < 0.3f * gait.size());
    }
}

TEST_CASE("Leg gait: on a slope the body lies to it and every foot is on the ground; a leg keeps its lengths") {
    const auto slope = [](LegVec near, LegVec& out) {
        out = {near.x, near.y, near.x * 0.4f + near.y * 0.1f};
        return true;
    };
    LegGait gait;
    gait.init(gaitLegs(3), LegGaitRules{});
    LegFrame at = gaitAt(0, 0, 0);
    gait.reset(at, slope);
    for (int i = 0; i < 240; ++i) {
        at = gaitAt(static_cast<float>(i) / 60.0f, 0.0f, 0.0f);
        at.at.z = at.at.x * 0.4f;
        gait.step(1.0f / 60.0f, at, slope);
    }
    CHECK(gait.frame().forward.z == doctest::Approx(std::sin(std::atan(0.4f))).epsilon(0.12));
    CHECK(gait.frame().left.z > 0.05f);
    const std::vector<LegChain> legs = gaitLegs(3);
    for (size_t l = 0; l < gait.count(); ++l) {
        if (gait.foot(l).swing < 0.0f) {
            CHECK(gait.foot(l).at.z == doctest::Approx(gait.foot(l).at.x * 0.4f + gait.foot(l).at.y * 0.1f).epsilon(0.01));
        }
        std::vector<LegVec> joints;
        for (const LegVec& j : legs[l].rest) {
            joints.push_back(gait.frame().toWorld(j));
        }
        const std::vector<LegVec> before = joints;
        gait.bend(l, joints);
        CHECK(gaitGap(joints.front(), before.front()) < 1e-4f);
        CHECK(gaitGap(joints.back(), gait.foot(l).at) < 0.02f);
        for (size_t j = 0; j + 1 < joints.size(); ++j) {
            CHECK(gaitGap(joints[j], joints[j + 1]) == doctest::Approx(gaitGap(before[j], before[j + 1])).epsilon(0.01));
        }
        CHECK(joints[1].z > gait.foot(l).at.z);  // knees up
    }
}

TEST_CASE("Leg gait: in a strike the feet hold while the body goes forward over them") {
    const auto flat = [](LegVec near, LegVec& out) {
        out = {near.x, near.y, 0.0f};
        return true;
    };
    LegGait gait;
    gait.init(gaitLegs(3), LegGaitRules{});
    gait.reset(gaitAt(0, 0, 0), flat);
    for (int i = 1; i <= 12; ++i) {
        gait.step(1.0f / 60.0f, gaitAt(0.04f * static_cast<float>(i), 0, 0), flat, true);
        for (size_t l = 0; l < gait.count(); ++l) {
            CHECK(gait.foot(l).swing < 0.0f);
        }
    }
}

namespace {
float gaitBumps(float x, float y) { return 0.10f * std::sin(x * 4.1f) * std::sin(y * 3.7f + 0.4f) + 0.07f * std::sin(x * 7.3f + y * 5.9f); }
}  // namespace

TEST_CASE("Leg gait: rough ground makes steps shorter and higher, by the ground alone, and the feet clear it") {
    const auto run = [](float rough, int pairs, int& steps, float& highest, int& slips, float& roughness, float& under) {
        const auto ground = [rough](LegVec near, LegVec& out) {
            out = {near.x, near.y, rough * gaitBumps(near.x, near.y)};
            return true;
        };
        LegGait gait;
        gait.init(gaitLegs(pairs), LegGaitRules{});
        gait.reset(gaitAt(0, 0, 0), ground);
        steps = 0;
        highest = 0.0f;
        under = 0.0f;
        roughness = 0.0f;
        for (int i = 1; i <= 900; ++i) {
            gait.step(1.0f / 60.0f, gaitAt(0.9f * static_cast<float>(i) / 60.0f, 0, 0), ground);
            for (size_t l = 0; l < gait.count(); ++l) {
                const LegFoot& f = gait.foot(l);
                const float over = f.at.z - rough * gaitBumps(f.at.x, f.at.y);
                steps += f.landed ? 1 : 0;
                highest = std::max(highest, over);
                under = std::min(under, over);
                CHECK(gaitGap(f.at, gait.frame().toWorld(gaitLegs(pairs)[l].rest.back())) < gait.size() * 1.3f);
            }
            roughness += gait.roughness() / 900.0f;
        }
        slips = gait.slips();
    };
    for (const int pairs : {1, 2, 3, 4}) {
        CAPTURE(pairs);
        int steps[2], slips[2];
        float high[2], rough[2], under[2];
        run(0.0f, pairs, steps[0], high[0], slips[0], rough[0], under[0]);
        run(1.0f, pairs, steps[1], high[1], slips[1], rough[1], under[1]);
        CHECK(rough[0] < 0.01f);
        CHECK(slips[0] == 0);
        CHECK(static_cast<float>(steps[1]) > 1.05f * static_cast<float>(steps[0]));  // the same way in more, shorter steps
        CHECK(high[1] > 1.3f * high[0]);
        CHECK(under[1] > -0.08f);  // no foot through the ground
        if (pairs > 1) {
            CHECK(rough[1] > 0.3f);
            CHECK(slips[1] > 0);
            CHECK(slips[1] * 8 < steps[1]);  // now and then
        }
        int again = 0, slipsAgain = 0;
        float a = 0.0f, b = 0.0f, c = 0.0f;
        run(1.0f, pairs, again, a, slipsAgain, b, c);
        CHECK(again == steps[1]);
        CHECK(slipsAgain == slips[1]);
    }
}

TEST_CASE("Leg gait: a clip's own walk stays as it is on an even floor and lies on the ground where it isn't") {
    for (const int pairs : {1, 2}) {
        CAPTURE(pairs);
        const std::vector<LegChain> legs = gaitLegs(pairs);
        std::vector<LegVec> clip;
        for (const LegChain& leg : legs) {
            clip.push_back(leg.rest.back());
        }
        clip[0].x += 0.2f;
        clip[0].z += 0.15f;
        LegGait gait;
        gait.init(legs, LegGaitRules{});
        const auto flat = [](LegVec near, LegVec& out) {
            out = {near.x, near.y, 0.0f};
            return true;
        };
        const auto slope = [](LegVec near, LegVec& out) {
            out = {near.x, near.y, near.x * 0.35f};
            return true;
        };
        for (int i = 0; i < 60; ++i) {
            gait.follow(1.0f / 60.0f, gaitAt(0, 0, 0), flat, clip);
        }
        for (size_t l = 0; l < clip.size(); ++l) {
            CHECK(gaitGap(gait.foot(l).at, clip[l]) < 1e-4f);
        }
        CHECK(gaitGap(gait.frame().at, {0, 0, 0}) < 1e-4f);
        CHECK(gait.frame().up.z == doctest::Approx(1.0f));
        for (int i = 0; i < 120; ++i) {
            gait.follow(1.0f / 60.0f, gaitAt(0, 0, 0), slope, clip);
        }
        CHECK(gait.foot(1).at.z == doctest::Approx(gait.foot(1).at.x * 0.35f).epsilon(0.01));
        CHECK(gait.foot(0).at.z > gait.foot(0).at.x * 0.35f + 0.14f);
        CHECK(gait.stride() < 0.95f);
        if (pairs == 2) {
            CHECK(gait.frame().forward.z > 0.25f);
        } else {
            CHECK(gait.frame().forward.z < 0.1f);  // on two legs it stays upright
        }
    }
}

TEST_CASE("Leg gait: legs are found in any skeleton by shape: a dog, a man, a six-legged one; none in a snake") {
    // A dog: toes, a tail that hangs down the middle, a head.
    std::vector<LegBone> dog = {{-1, {0, 0, 0.5f}}, {0, {0.3f, 0, 0.55f}}, {1, {0.5f, 0, 0.7f}}, {2, {0.7f, 0, 0.8f}}, {0, {-0.2f, 0, 0.5f}}, {4, {-0.5f, 0, 0.3f}}, {5, {-0.6f, 0, 0.05f}}};
    for (const float x : {0.3f, -0.2f}) {
        for (const float y : {0.1f, -0.1f}) {
            const int hip = static_cast<int>(dog.size());
            dog.push_back({x > 0 ? 1 : 0, {x, y, 0.45f}});
            dog.push_back({hip, {x + 0.02f, y, 0.25f}});
            dog.push_back({hip + 1, {x, y, 0.05f}});
            dog.push_back({hip + 2, {x + 0.05f, y + 0.02f, 0.01f}});
            dog.push_back({hip + 2, {x + 0.05f, y - 0.02f, 0.01f}});
        }
    }
    const std::vector<LegFound> four = findLegs(dog);
    CHECK(four.size() == 4);
    if (four.size() != 4) {
        return;
    }
    CHECK(four[0].bones == std::vector<int>{7, 8, 9});
    CHECK(four[0].leftSide);
    CHECK(four[0].pair == 0);
    CHECK(four[3].pair == 1);
    CHECK_FALSE(four[3].leftSide);
    // A man: arms end at the hip's height.
    std::vector<LegBone> man = {{-1, {0, 0, 1.0f}}, {0, {0, 0, 1.4f}}, {1, {0, 0, 1.75f}}};
    for (const float y : {0.12f, -0.12f}) {
        const int at = static_cast<int>(man.size());
        man.push_back({0, {0, y, 0.95f}});
        man.push_back({at, {0.02f, y, 0.5f}});
        man.push_back({at + 1, {-0.02f, y, 0.08f}});
        man.push_back({at + 2, {0.12f, y, 0.02f}});
        man.push_back({1, {0, y * 2.0f, 1.45f}});
        man.push_back({at + 4, {0, y * 2.5f, 1.1f}});
        man.push_back({at + 5, {0.05f, y * 2.5f, 0.8f}});
    }
    const std::vector<LegFound> two = findLegs(man);
    CHECK(two.size() == 2);
    if (two.size() != 2) {
        return;
    }
    CHECK(two[0].bones == std::vector<int>{3, 4, 5, 6});
    // A six-legged one, made like the gait's own.
    std::vector<LegBone> six = {{-1, {0, 0, 0.6f}}};
    for (const LegChain& leg : gaitLegs(3)) {
        int parent = 0;
        for (const LegVec& j : leg.rest) {
            six.push_back({parent, j});
            parent = static_cast<int>(six.size()) - 1;
        }
    }
    CHECK(findLegs(six).size() == 6);
    std::vector<LegBone> snake;
    for (int i = 0; i < 12; ++i) {
        snake.push_back({i - 1, {static_cast<float>(-i) * 0.1f, 0.03f * std::sin(static_cast<float>(i)), 0.03f}});
    }
    CHECK(findLegs(snake).empty());
}

TEST_CASE("Leg gait: no part of a leg goes into the ground, however broken it is, and bones keep their length") {
    const LegGait::Ground ground = [](LegVec near, LegVec& out) {
        out = {near.x, near.y, 1.4f * gaitBumps(near.x, near.y)};
        return true;
    };
    for (const int pairs : {2, 3, 4}) {
        CAPTURE(pairs);
        const std::vector<LegChain> legs = gaitLegs(pairs);
        LegGait gait;
        gait.init(legs, LegGaitRules{});
        gait.reset(gaitAt(0, 0, 0), ground);
        float deepest = 0.0f, deepestWithout = 0.0f, stretched = 0.0f;
        for (int i = 1; i <= 600; ++i) {
            gait.step(1.0f / 60.0f, gaitAt(0.9f * static_cast<float>(i) / 60.0f, 0, 0), ground);
            for (size_t l = 0; l < gait.count(); ++l) {
                std::vector<LegVec> clip;
                for (const LegVec& j : legs[l].rest) {
                    clip.push_back(gait.frame().toWorld(j));
                }
                const auto sunk = [&](const LegGait::Ground* with) {
                    std::vector<LegVec> joints = clip;
                    gait.bend(l, joints, with);
                    float worst = 0.0f;
                    for (size_t j = 0; j + 1 < joints.size(); ++j) {
                        stretched = std::max(stretched, std::fabs(gaitGap(joints[j], joints[j + 1]) - gaitGap(clip[j], clip[j + 1])));
                        for (int k = 0; k <= 4; ++k) {
                            const LegVec p = joints[j] + (joints[j + 1] - joints[j]) * (0.25f * static_cast<float>(k));
                            worst = std::max(worst, 1.4f * gaitBumps(p.x, p.y) - p.z);
                        }
                    }
                    return worst;
                };
                deepest = std::max(deepest, sunk(&ground));
                deepestWithout = std::max(deepestWithout, sunk(nullptr));
            }
        }
        CAPTURE(deepestWithout);
        CHECK(deepest < 0.02f);
        CHECK(stretched < 0.001f);
    }
}

TEST_CASE("Leg gait: a striking arm skims over the ground instead of going through it, smoothly") {
    const LegGait::Ground ground = [](LegVec near, LegVec& out) {
        out = {near.x, near.y, 0.5f * gaitBumps(near.x, near.y)};
        return true;
    };
    LegGait gait;
    gait.init(gaitLegs(2), LegGaitRules{});
    gait.reset(gaitAt(0, 0, 0), ground);
    std::vector<LegVec> last;
    float jump = 0.0f, deepest = 0.0f, touched = 0.0f;
    for (int i = 0; i <= 120; ++i) {
        // A claw comes down from in front and sweeps back under the body, a third of a metre too deep.
        const float a = 0.6f - 2.6f * static_cast<float>(i) / 120.0f;
        const LegVec shoulder{0.5f, 0.4f, 0.8f}, elbow{0.75f, 0.45f, 0.45f};
        std::vector<LegVec> arm = {shoulder, elbow, elbow + LegVec{0.65f * std::cos(a), 0.0f, 0.65f * std::sin(a)}};
        const std::vector<LegVec> clip = arm;
        gait.keepUp(arm, ground);
        for (size_t j = 0; j + 1 < arm.size(); ++j) {
            CHECK(gaitGap(arm[j], arm[j + 1]) == doctest::Approx(gaitGap(clip[j], clip[j + 1])).epsilon(0.01));
        }
        const LegVec tip = arm.back();
        deepest = std::max(deepest, 0.5f * gaitBumps(tip.x, tip.y) - tip.z);
        touched = std::max(touched, gaitGap(tip, clip.back()));
        if (i == 0) {
            CHECK(gaitGap(tip, clip.back()) < 1e-4f);  // well up: the clip's own
        } else {
            jump = std::max(jump, gaitGap(tip, last.back()));
        }
        last = arm;
    }
    CHECK(touched > 0.2f);
    CHECK(deepest <= 0.0f);
    CHECK(jump < 0.08f);
}

// The Guess (docs/design/party-line.md "How it moves"): the rules it has in assets/animal_art.json, on legs like its own.
namespace {

LegGaitRules gaitFastRules() {
    LegGaitRules r;
    for (const auto& [name, value] : std::vector<std::pair<const char*, float>>{
             {"reachShare", 0.34f}, {"reachFast", 0.86f}, {"paceFast", 9.0f}, {"restShare", 0.20f}, {"liftShare", 0.17f},
             {"swayShare", 0.03f}, {"dipShare", 0.02f}, {"swingMost", 0.13f}, {"swingLeast", 0.045f}, {"swingOfCycle", 0.44f},
             {"overlapFrom", 0.62f}, {"tiltRate", 15.0f}, {"crouchShare", 0.40f}, {"holdShare", 0.24f}, {"girthShare", 0.045f},
             {"flatFoot", 1.0f}, {"footTiltDeg", 38.0f}, {"lookAhead", 0.14f}, {"clearMost", 0.9f}, {"surgeRate", 24.0f},
             {"surgeDamp", 0.52f}, {"surgePitchDeg", 1.9f}, {"leanDeg", 20.0f}, {"roughSlow", 0.15f}}) {
        CHECK(setLegRule(r, name, value));
    }
    return r;
}

std::vector<LegChain> gaitLongLegs() {
    std::vector<LegChain> legs;
    for (int p = 0; p < 2; ++p) {
        const float x = p == 0 ? 0.25f : -0.5f;
        for (const float side : {1.0f, -1.0f}) {
            LegChain leg;
            leg.pair = p;
            leg.leftSide = side > 0.0f;
            leg.rest = {{x, 0.16f * side, 1.55f}, {x * 1.1f, 0.65f * side, 1.85f}, {x * 1.6f, 0.75f * side, 1.0f}, {x * 1.9f, 0.7f * side, 0.2f}, {x * 1.9f, 0.7f * side, 0.0f}};
            legs.push_back(leg);
        }
    }
    return legs;
}

}  // namespace

TEST_CASE("Leg gait: a rule is set by its name, and there is no other") {
    LegGaitRules r;
    CHECK(setLegRule(r, "leanDeg", 12.0f));
    CHECK(r.leanDeg == 12.0f);
    CHECK(setLegRule(r, "flatFoot", 1.0f));
    CHECK(r.flatFoot);
    CHECK_FALSE(setLegRule(r, "leandeg", 1.0f));
}

TEST_CASE("Leg gait: at 11 m a second over a crate, through a turn and a dead stop, feet hold and nothing jumps") {
    const auto ground = [](LegVec near, LegVec& out) {
        const bool crate = near.x > 9.0f && near.x < 10.0f && std::abs(near.y) < 1.2f;
        out = {near.x, near.y, crate ? 0.8f : 0.0f};
        return true;
    };
    constexpr float kDt = 1.0f / 60.0f;
    LegGait gait;
    gait.init(gaitLongLegs(), gaitFastRules());
    float x = 0.0f, y = 0.0f, yaw = 0.0f;
    gait.reset(gaitAt(x, y, yaw), ground);
    std::vector<int> steps(gait.count(), 0);
    float slid = 0.0f, fastest = 0.0f, bodyJump = 0.0f, stretched = 0.0f, over = 99.0f;
    LegVec bodyWas = gait.frame().at;
    for (int i = 0; i < 240; ++i) {
        const float speed = i < 20 ? 0.0f : i < 150 ? 11.0f : 0.0f;  // starts and stops at once
        if (i > 85 && i < 115) {
            yaw += 0.05f;
        }
        x += speed * std::cos(yaw) * kDt;
        y += speed * std::sin(yaw) * kDt;
        std::vector<LegVec> had(gait.count());
        std::vector<bool> stood(gait.count());
        for (size_t l = 0; l < gait.count(); ++l) {
            had[l] = gait.foot(l).at;
            stood[l] = gait.foot(l).swing < 0.0f;
        }
        gait.step(kDt, gaitAt(x, y, yaw), ground);
        const LegFrame& body = gait.frame();
        const LegVec moved = body.at - bodyWas;
        bodyJump = std::max(bodyJump, std::sqrt(moved.x * moved.x + moved.y * moved.y + moved.z * moved.z));
        bodyWas = body.at;
        if (x > 9.0f && x < 10.0f) {
            over = std::min(over, body.at.z);
        }
        for (size_t l = 0; l < gait.count(); ++l) {
            const LegFoot& f = gait.foot(l);
            steps[l] += f.landed ? 1 : 0;
            if (stood[l] && f.swing < 0.0f && !f.landed) {
                slid = std::max(slid, gaitGap(f.at, had[l]));
            }
            fastest = std::max(fastest, gaitGap(f.at, had[l]) / kDt);
            LegVec floor;
            ground(f.at, floor);
            CHECK(f.at.z > floor.z - 0.02f);
            const std::vector<LegVec> rest = gaitLongLegs()[l].rest;
            float whole = 0.0f;
            for (size_t j = 0; j + 1 < rest.size(); ++j) {
                whole += gaitGap(rest[j], rest[j + 1]);
            }
            stretched = std::max(stretched, gaitGap(body.toWorld(rest.front()), f.at) / whole);
        }
    }
    CHECK(slid == 0.0f);
    CHECK(fastest < 100.0f);
    CHECK(bodyJump < 0.35f);           // 11 m a second is 0.18 m a frame; the rest is the body settling
    CHECK(stretched < 1.12f);          // no leg far from what it can reach
    CHECK(over > 0.05f);               // the body rises over the crate
    CHECK(*std::min_element(steps.begin(), steps.end()) > 8);
    // It has come to rest: nothing moves any more.
    for (size_t l = 0; l < gait.count(); ++l) {
        CHECK(gait.foot(l).swing < 0.0f);
    }
}

TEST_CASE("Leg gait: a leg turned out of the way of the neck keeps its hip, its hand and its lengths") {
    std::vector<LegVec> leg = {{0.2f, 0.15f, 1.6f}, {0.5f, 0.05f, 1.9f}, {0.9f, 0.1f, 1.2f}, {0.9f, 0.2f, 0.2f}};
    const std::vector<LegVec> was = leg;
    const LegVec a{0.3f, 0.0f, 1.7f}, b{0.6f, 0.0f, 2.1f};
    LegGait::turnClear(leg, a, b, 0.16f);
    CHECK(gaitGap(leg.front(), was.front()) < 1e-4f);
    CHECK(gaitGap(leg.back(), was.back()) < 1e-3f);
    for (size_t j = 0; j + 1 < leg.size(); ++j) {
        CHECK(gaitGap(leg[j], leg[j + 1]) == doctest::Approx(gaitGap(was[j], was[j + 1])).epsilon(0.01));
    }
    CHECK(gaitGap(leg[1], was[1]) > 0.02f);
}

TEST_CASE("Leg gait: a leg that may stretch further holds the ground longer") {
    const auto ground = [](LegVec near, LegVec& out) {
        out = {near.x, near.y, 0.0f};
        return true;
    };
    // The most any standing leg is stretched, and how many steps it took, at a steady run.
    const auto run = [&](float most) {
        LegGaitRules rules = gaitFastRules();
        CHECK(setLegRule(rules, "stretchMost", most));
        LegGait gait;
        gait.init(gaitLongLegs(), rules);
        gait.reset(gaitAt(0.0f, 0.0f, 0.0f), ground);
        std::pair<float, int> out{0.0f, 0};
        for (int i = 0; i < 300; ++i) {
            gait.step(1.0f / 60.0f, gaitAt(static_cast<float>(i) * 9.0f / 60.0f, 0.0f, 0.0f), ground);
            for (size_t l = 0; l < gait.count(); ++l) {
                out.second += gait.foot(l).landed ? 1 : 0;
                if (gait.foot(l).swing >= 0.0f) {
                    continue;
                }
                const std::vector<LegVec> rest = gaitLongLegs()[l].rest;
                float whole = 0.0f;
                for (size_t j = 0; j + 1 < rest.size(); ++j) {
                    whole += gaitGap(rest[j], rest[j + 1]);
                }
                out.first = std::max(out.first, gaitGap(gait.frame().toWorld(rest.front()), gait.foot(l).at) / whole);
            }
        }
        return out;
    };
    const auto near = run(0.62f);
    const auto far = run(0.98f);
    CHECK(near.first < far.first);
    CHECK(near.second > far.second);
}

TEST_CASE("Leg gait: with room kept, feet of one side never land across one another, however hard it sets off, stops or turns") {
    const auto ground = [](LegVec near, LegVec& out) {
        out = {near.x, near.y, 0.0f};
        return true;
    };
    // Three pairs close together under a long trunk. Returns the least a foot was ahead of the next one back, both standing.
    const auto run = [&](float room) {
        LegGaitRules rules = gaitFastRules();
        CHECK(setLegRule(rules, "roomShare", room));
        CHECK(setLegRule(rules, "reachFast", 0.6f));
        std::vector<LegChain> legs;
        for (int l = 0; l < 6; ++l) {
            const float side = l % 2 == 0 ? 0.3f : -0.3f;
            const float x = 0.5f - 0.5f * static_cast<float>(l / 2);
            legs.push_back({{{x, side, 0.8f}, {x + 0.15f, side * 1.4f, 0.45f}, {x, side * 1.3f, 0.0f}}, side > 0.0f, l / 2});
        }
        LegGait gait;
        gait.init(legs, rules);
        gait.reset(gaitAt(0.0f, 0.0f, 0.0f), ground);
        float least = 9.0f, x = 0.0f;
        for (int i = 0; i < 480; ++i) {
            x += (i / 60) % 2 == 0 ? 6.0f / 60.0f : 0.0f;  // a second at full pace, a second still
            gait.step(1.0f / 60.0f, gaitAt(x, 0.0f, 0.0f), ground);
            for (size_t l = 0; l + 2 < gait.count(); ++l) {
                if (gait.foot(l).swing < 0.0f && gait.foot(l + 2).swing < 0.0f) {
                    least = std::min(least, gait.foot(l).at.x - gait.foot(l + 2).at.x);
                }
            }
        }
        return least;
    };
    const float loose = run(0.0f);
    const float kept = run(0.25f);
    CHECK(kept > loose);
    CHECK(kept > 0.0f);
}

TEST_CASE("Leg gait: a body that may not twist far over its feet steps round as it turns on the spot") {
    const auto ground = [](LegVec near, LegVec& out) {
        out = {near.x, near.y, 0.0f};
        return true;
    };
    // Two legs under a gate, turning slowly to its left. Returns the most the body was turned past a planted foot, and the steps it took.
    const auto run = [&](float twist) {
        LegGaitRules rules = gaitFastRules();
        CHECK(setLegRule(rules, "flatFoot", 1.0f));
        CHECK(setLegRule(rules, "stretchMost", 1.0f));
        CHECK(setLegRule(rules, "twistMost", twist));
        std::vector<LegChain> legs;
        for (const float side : {0.2f, -0.2f}) {
            legs.push_back({{{0.0f, side, 0.9f}, {0.1f, side, 0.45f}, {0.0f, side, 0.0f}}, side > 0.0f, 0});
        }
        LegGait gait;
        gait.init(legs, rules);
        gait.reset(gaitAt(0.0f, 0.0f, 0.0f), ground);
        std::pair<float, int> out{0.0f, 0};
        for (int i = 0; i < 600; ++i) {
            const LegFrame body = gaitAt(0.0f, 0.0f, static_cast<float>(i) * 0.3f / 60.0f);
            gait.step(1.0f / 60.0f, body, ground);
            for (size_t l = 0; l < gait.count(); ++l) {
                const LegVec toes = gait.foot(l).ahead;
                out.second += gait.foot(l).landed ? 1 : 0;
                if (gait.foot(l).swing < 0.0f) {
                    out.first = std::max(out.first, std::asin(std::clamp(toes.x * body.forward.y - toes.y * body.forward.x, -1.0f, 1.0f)));
                }
            }
        }
        return out;
    };
    const auto loose = run(0.6f);
    const auto held = run(0.15f);
    CHECK(held.first < loose.first * 0.75f);
    CHECK(held.first < 0.25f);
    CHECK(held.second > loose.second);
}
