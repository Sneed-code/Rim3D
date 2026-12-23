// How loose wires hang, fall and swing on screen (docs/design/power-wires.md).
#include "ColonySim/WireRope.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace colony;

namespace {

float ropeTestDist(const WirePoint& a, const WirePoint& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

float ropeTestLength(const WireRope& r) {
    float sum = 0.0f;
    for (size_t i = 1; i < r.points().size(); ++i) {
        sum += ropeTestDist(r.points()[i - 1], r.points()[i]);
    }
    return sum;
}

const WireRope::Ground kFlat = [](float, float) { return 0.0f; };

}  // namespace

TEST_CASE("Wire rope: a torn half swings down, keeps its length, stays over the ground and lies still") {
    const WirePoint top{0.0f, 0.0f, 4.4f};
    WireRope r;
    r.lay({top, WirePoint{7.0f, 0.0f, 4.0f}}, 20);
    const float length = r.length();
    CHECK(length == doctest::Approx(7.011f).epsilon(0.01));
    const WireRopeRules rules;
    for (int i = 0; i < 60 * 25; ++i) {
        r.step(rules, 1.0f / 60.0f, top, top, WirePoint{}, kFlat);
        for (const WirePoint& p : r.points()) {
            CHECK(p.z >= 0.0f);
            CHECK(ropeTestDist(p, top) < length * 1.05f);
        }
        CHECK(ropeTestLength(r) < length * 1.06f);
    }
    CHECK(r.still());
    CHECK(r.points().back().z < 0.02f);      // 7 m of wire from 4.4 m up: the rest lies on the ground
    CHECK(r.points().front().z == top.z);
    CHECK(r.points()[4].z < 3.4f);           // and it hangs straight down from the insulator
}

TEST_CASE("Wire rope: a short tail hangs free, and wind holds it out by drag over weight") {
    const WirePoint top{3.0f, 3.0f, 8.0f};
    const WireRopeRules rules;
    WireRope r;
    r.lay({top, WirePoint{3.0f, 3.0f, 5.0f}}, 12);
    for (int i = 0; i < 60 * 30; ++i) {
        r.step(rules, 1.0f / 60.0f, top, top, WirePoint{20.0f, 0.0f, 0.0f}, kFlat);
    }
    const WirePoint tip = r.points().back();
    const float angle = std::atan2(tip.x - top.x, top.z - tip.z);
    CHECK(tip.z > 4.0f);
    CHECK(tip.y == doctest::Approx(3.0f).epsilon(0.01));
    CHECK(angle == doctest::Approx(wireBlowAngle(rules, 20.0f)).epsilon(0.25));
}

TEST_CASE("Wire rope: a carried end follows the hands, over rising ground") {
    const WirePoint top{0.0f, 0.0f, 4.4f};
    const WireRope::Ground slope = [](float x, float) { return 0.1f * x; };
    WireRope r;
    WirePoint hands{1.0f, 0.0f, 1.2f};
    r.lay({top, hands}, 16, 4.5f);
    r.holdEnd(true);
    for (int i = 0; i < 60 * 8; ++i) {
        hands.x += 1.2f / 60.0f;
        hands.z = 0.1f * hands.x + 1.1f;
        r.setLength(ropeTestDist(top, hands) * 1.06f + 0.3f);
        r.step(WireRopeRules{}, 1.0f / 60.0f, top, hands, WirePoint{}, slope);
        CHECK(ropeTestDist(r.points().back(), hands) < 0.01f);
        for (const WirePoint& p : r.points()) {
            CHECK(p.z >= 0.1f * p.x - 0.001f);
        }
    }
    CHECK(ropeTestLength(r) < r.length() * 1.05f);
}

TEST_CASE("Wire rope: how far wind pushes a whole wire, and how slowly it swings") {
    const WireRopeRules rules;
    CHECK(wireBlowAngle(rules, 0.0f) == 0.0f);
    CHECK(wireBlowAngle(rules, 6.0f) < 0.07f);   // a fresh breeze: hardly
    CHECK(wireBlowAngle(rules, 24.0f) > 0.4f);   // a storm: well out
    CHECK(wireSwingSeconds(0.4f) == doctest::Approx(1.135f).epsilon(0.02));
    CHECK(wireSwingSeconds(3.8f) > 3.0f * wireSwingSeconds(0.4f));
}
