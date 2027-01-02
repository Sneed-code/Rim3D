#include "doctest.h"

#include "ColonySim/Random.h"
#include "ColonySim/ShoulderHang.h"

#include <cmath>

using namespace colony::arm;

namespace {

constexpr double kRest = -9.6;

// A left arm (cm), its collarbone so many degrees above rest and its upper arm so many degrees from hanging.
HangInput hangArm(double raised, double armRaise) {
    const double c = (kRest + raised) / 57.29577951308232;
    const double a = (armRaise - 90.0) / 57.29577951308232;
    HangInput in;
    in.up = {0.0, 0.0, 1.0};
    in.rest = kRest;
    in.clavicle = {2.4, 0.0, 147.0};
    in.shoulder = add(in.clavicle, {18.0 * std::cos(c), 0.0, 18.0 * std::sin(c)});
    in.elbow = add(in.shoulder, {27.0 * std::cos(a), 0.0, 27.0 * std::sin(a)});
    in.hand = add(in.elbow, {-6.0, 22.0, 8.0});
    return in;
}

}  // namespace

TEST_CASE("a hunched shoulder comes down, the hand and the arm's lengths stay") {
    const HangInput in = hangArm(29.0, 41.0);  // the two-handed sword's stance, right arm
    const HangResult out = letShoulderHang(in);
    CHECK(out.raised == doctest::Approx(29.0).epsilon(0.01));
    CHECK(out.lowered > 15.0);
    CHECK(out.shoulder.z < in.shoulder.z - 4.0);
    CHECK(length(sub(out.shoulder, in.clavicle)) == doctest::Approx(18.0));
    CHECK(length(sub(out.elbow, out.shoulder)) == doctest::Approx(27.0));
    CHECK(length(sub(in.hand, out.elbow)) == doctest::Approx(length(sub(in.hand, in.elbow))));
    HangInput again = in;
    again.shoulder = out.shoulder;
    again.elbow = out.elbow;
    CHECK(letShoulderHang(again).raised < 13.0);
}

TEST_CASE("a shoulder at rest is left alone, and one under a raised arm may rise") {
    const HangResult rest = letShoulderHang(hangArm(0.0, 40.0));
    CHECK(std::abs(rest.lowered) < 1.0);
    CHECK(std::abs(letShoulderHang(hangArm(1.6, 40.0)).lowered) < 0.1);  // halfway between the two limits
    CHECK(letShoulderHang(hangArm(28.0, 165.0)).lowered < 1.0);
    CHECK(letShoulderHang(hangArm(28.0, 40.0)).lowered > 12.0);
    HangInput off = hangArm(29.0, 41.0);
    off.weight = 0.0;
    CHECK(letShoulderHang(off).lowered == 0.0);
}

TEST_CASE("a sunk shoulder is lifted, and a hand comes along only on an arm that just hangs") {
    const HangInput in = hangArm(-23.4, 22.0);  // a recording on a Mixamo skeleton, standing
    const HangResult out = letShoulderHang(in);
    CHECK(out.lowered < -10.0);
    CHECK(out.raised == doctest::Approx(-23.4).epsilon(0.01));
    CHECK(length(sub(out.hand, in.hand)) < 1.0e-9);  // the elbow is bent: it reaches
    HangInput straight = in;
    straight.hand = add(in.elbow, mul(normal(sub(in.elbow, in.shoulder)), 24.0));
    const HangResult up = letShoulderHang(straight);
    CHECK(up.lowered == doctest::Approx(out.lowered).epsilon(0.001));
    CHECK(length(sub(up.hand, straight.hand)) < 7.0);
    CHECK(length(sub(up.hand, straight.hand)) > 1.0);
    CHECK(length(sub(out.elbow, out.shoulder)) == doctest::Approx(27.0));
    CHECK(length(sub(up.elbow, up.shoulder)) == doctest::Approx(27.0));
    CHECK(length(sub(up.hand, up.elbow)) == doctest::Approx(24.0).epsilon(0.001));
}

TEST_CASE("a stretched arm keeps its hand where it is") {
    HangInput in = hangArm(40.0, 60.0);
    const V3 way = normal(sub(in.elbow, in.shoulder));
    in.hand = add(in.elbow, mul(way, 24.0));
    const HangResult out = letShoulderHang(in);
    CHECK(length(sub(in.hand, out.elbow)) == doctest::Approx(24.0).epsilon(0.001));
    CHECK(length(sub(in.hand, out.shoulder)) <= 51.0 + 1.0e-6);
}

TEST_CASE("shoulders never jump: a small move of the arm moves them a little") {
    colony::Rng rng(11);
    for (int i = 0; i < 4000; ++i) {
        const double raised = rng.range(-30.0f, 60.0f);
        const double arm = rng.range(5.0f, 170.0f);
        const HangResult a = letShoulderHang(hangArm(raised, arm));
        const HangResult b = letShoulderHang(hangArm(raised + 0.05, arm + 0.05));
        CHECK(length(sub(a.shoulder, b.shoulder)) < 0.2);
        CHECK(length(sub(a.elbow, b.elbow)) < 0.6);
        CHECK(length(sub(a.hand, b.hand)) < 0.3);
        CHECK(std::isfinite(a.elbow.x + a.elbow.y + a.elbow.z));
    }
}
