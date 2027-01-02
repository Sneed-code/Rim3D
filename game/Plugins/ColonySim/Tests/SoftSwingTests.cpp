// How the breasts move with the body (docs/design/soft-body.md).

#include "doctest.h"

#include <algorithm>
#include <cmath>

#include "ColonySim/SoftSwing.h"

using namespace colony;
using arm::V3;

namespace {

constexpr V3 kSoftTestAhead{0, 1, 0};
constexpr V3 kSoftTestUp{0, 0, 1};

// Moves the chest along `path(time)` and returns the widest swing up and down from `from` seconds on.
template <typename Path>
double softTestWidest(const soft::Spring& spring, double seconds, double from, double fps, Path path, double* last = nullptr) {
    soft::Swing s;
    double low = 0.0;
    double high = 0.0;
    const int frames = static_cast<int>(seconds * fps);
    for (int i = 0; i <= frames; ++i) {
        const V3 d = soft::swing(s, spring, path(i / fps), kSoftTestAhead, kSoftTestUp, 1.0 / fps);
        CHECK(std::isfinite(d.z));
        CHECK(arm::length(d) <= spring.room + 1e-9);
        if (i / fps >= from) {
            low = std::min(low, d.z);
            high = std::max(high, d.z);
        }
        if (last) {
            *last = arm::length(d);
        }
    }
    return high - low;
}

}  // namespace

TEST_CASE("breasts: the slider's weights, heavier is slower and goes further") {
    CHECK(soft::breastMass(0.0, 0.0) == doctest::Approx(1.0));
    CHECK(soft::breastMass(1.0, 0.0) == doctest::Approx(2.297).epsilon(0.01));
    CHECK(soft::breastMass(1.0, 1.0) == doctest::Approx(2.6));
    CHECK(soft::breastMass(-1.0, 0.0) == doctest::Approx(0.435).epsilon(0.01));
    CHECK(soft::breastMass(5.0, 0.0) == soft::breastMass(1.0, 0.0));
    double mass = 0.0;
    double stiff = 1e9;
    double room = 0.0;
    for (double size = -1.0; size <= 1.001; size += 0.05) {  // heavier, slower and further all the way, no step anywhere
        const double m = soft::breastMass(size, 0.0);
        const soft::Spring s = soft::breastSpring(0.0, m);
        CHECK(m > mass);
        CHECK(s.stiffness < stiff);
        CHECK(s.room > room);
        if (room > 0.0) {
            CHECK(s.room < room * 1.05);
        }
        mass = m;
        stiff = s.stiffness;
        room = s.room;
    }
}

TEST_CASE("breasts: steady movement doesn't hold them back, a stop swings them on and they settle") {
    const soft::Spring spring = soft::breastSpring(0.0, 1.0);
    double steady = 9.0;
    softTestWidest(spring, 4.0, 0.0, 60, [](double t) { return V3{0, 300.0 * t, 0}; }, &steady);
    CHECK(steady < 0.01);

    soft::Swing s;
    double furthest = 0.0;
    double end = 0.0;
    for (int i = 0; i < 300; ++i) {
        const double y = 300.0 * std::min(i / 60.0, 1.0);  // stops after a second
        const V3 d = soft::swing(s, spring, {0, y, 0}, kSoftTestAhead, kSoftTestUp, 1.0 / 60);
        if (i > 60) {
            furthest = std::max(furthest, d.y);
        }
        end = arm::length(d);
    }
    CHECK(furthest > 2.0);  // on, ahead
    CHECK(end < 0.05);      // and settled
}

TEST_CASE("breasts: a landing swings them, the larger the further, the same at any frame rate") {
    const auto drop = [](double t) { return V3{0, 0, t < 0.4 ? -490.5 * t * t : -490.5 * 0.16}; };
    double before = 0.0;
    for (const double size : {-1.0, 0.0, 1.0}) {
        const soft::Spring spring = soft::breastSpring(0.0, soft::breastMass(size, 0.0));
        const double wide = softTestWidest(spring, 2.0, 0.0, 60, drop);
        CHECK(wide > before);
        before = wide;
        CHECK(softTestWidest(spring, 2.0, 0.0, 120, drop) == doctest::Approx(wide).epsilon(0.1));
        CHECK(softTestWidest(spring, 2.0, 0.0, 15, drop) == doctest::Approx(wide).epsilon(0.35));
    }
}

TEST_CASE("breasts: nothing wild after a teleport, a long frame or no time at all") {
    const soft::Spring spring = soft::breastSpring(1.0, 2.6);
    soft::Swing s;
    soft::swing(s, spring, {0, 0, 0}, kSoftTestAhead, kSoftTestUp, 0.016);
    CHECK(arm::length(soft::swing(s, spring, {0, 5000, 0}, kSoftTestAhead, kSoftTestUp, 0.016)) == 0.0);
    CHECK(arm::length(soft::swing(s, spring, {0, 5040, 0}, kSoftTestAhead, kSoftTestUp, 3.0)) <= spring.room);
    CHECK(arm::length(soft::swing(s, spring, {0, 5040, 0}, kSoftTestAhead, kSoftTestUp, 0.0)) <= spring.room);
    for (int i = 0; i < 400; ++i) {  // shaken hard
        const V3 d = soft::swing(s, spring, {0, 5040.0 + (i % 2) * 30.0, 0}, kSoftTestAhead, kSoftTestUp, 0.033);
        CHECK(arm::length(d) <= spring.room + 1e-9);
    }
    // Facing y, as the game's bodies do (a mirrored space: the left is at +x). Average: one ball in the middle; large: one a side, lower.
    const V3 left{15, 0, 0};
    const V3 right{-15, 0, 0};
    CHECK(soft::breastBall(left, right, kSoftTestAhead, 1.0, true).middle.x == doctest::Approx(0.0));
    for (const bool mine : {false, true}) {
        const V3 middle = soft::breastBall(left, right, kSoftTestAhead, 2.3, mine).middle;
        CHECK((mine ? -middle.x : middle.x) > 8.0);
        CHECK(middle.y > 11.0);
        CHECK(middle.z < -7.0);
    }
}
