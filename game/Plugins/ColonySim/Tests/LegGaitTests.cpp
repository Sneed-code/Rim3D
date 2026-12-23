#include "ColonySim/LegGait.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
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
