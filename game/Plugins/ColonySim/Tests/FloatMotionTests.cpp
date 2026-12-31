// What the flight spell and chain lightning look like (docs/design/abilities.md): how a body hangs in the air, what comes up off the
// ground with it, and lightning that leaps from one body to the next. Cosmetic, but shared with the game's own drawing.

#include "ColonySim/FloatMotion.h"
#include "ColonySim/Lightning.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace colony;
using namespace colony::cast;

namespace {

// Up, along, sideways, a stop, down, over: what a player does to it.
FloatInput floatCourse(double t) {
    FloatInput in;
    in.on = t < 9.0;
    in.room = static_cast<float>(std::min(6.0, 1.5 * t));
    in.left = static_cast<float>(std::max(0.0, 9.0 - t));
    if (t > 1.0 && t < 3.0) {
        in.ahead = 14.0f;
    } else if (t >= 3.0 && t < 4.5) {
        in.ahead = -8.0f;
        in.right = 8.0f;
    } else if (t > 6.0) {
        in.sinking = true;
        in.up = -4.0f;
        in.room = static_cast<float>(std::max(0.0, 6.0 - 2.0 * (t - 6.0)));
    }
    return in;
}

// As it shows: all of it by its weight.
std::vector<double> floatNumbers(const FloatPose& p) {
    std::vector<double> all{p.tilt * 0.01, p.roll * 0.01, p.bend * 0.01, p.bob, p.nod * 0.01};
    for (int side = 0; side < 2; ++side) {
        all.insert(all.end(), {p.hip[side] * 0.01, p.out[side] * 0.01, p.knee[side] * 0.01, p.toe[side] * 0.01});
        const arm::V3 hand = arm::mul(arm::sub(p.arm[side].hand, {0.0, 0.0, -0.95}), p.arm[side].weight);
        all.insert(all.end(), {hand.x, hand.y, hand.z});
    }
    for (double& one : all) {
        one *= p.weight;
    }
    return all;
}

float leapLongest(const std::vector<BoltStrand>& strands, int depth) {
    float most = 0.0f;
    for (const BoltStrand& s : strands) {
        for (const BoltStrand::Point& p : s.points) {
            most = s.depth == depth ? std::max(most, std::hypot(p.y, p.z)) : most;
        }
    }
    return most;
}

}  // namespace

TEST_CASE("floating: nothing jumps, and it lets the body go when it is over") {
    FloatMotion m;
    std::vector<double> was = floatNumbers(m.pose()), speed(was.size(), 0.0);
    double step = 0.0, jerk = 0.0;
    for (int i = 0; i < 60 * 14; ++i) {
        const std::vector<double> now = floatNumbers(m.step(floatCourse(i / 60.0), 1.0f / 60.0f));
        for (size_t k = 0; k < now.size(); ++k) {
            const double by = now[k] - was[k];
            step = std::max(step, std::abs(by));
            jerk = std::max(jerk, std::abs(by - speed[k]));
            speed[k] = by;
        }
        was = now;
    }
    CHECK(step < 0.065);
    CHECK(jerk < 0.03);
    CHECK(m.over());
}

TEST_CASE("floating: the same at 15 and at 120 frames a second, and still while the game is") {
    FloatMotion slow, fast;
    for (int i = 0; i < 15 * 5; ++i) {
        slow.step(floatCourse(i / 15.0), 1.0f / 15.0f);
        for (int k = 0; k < 8; ++k) {
            fast.step(floatCourse(i / 15.0), 1.0f / 120.0f);
        }
    }
    const std::vector<double> a = floatNumbers(slow.pose()), b = floatNumbers(fast.pose());
    for (size_t k = 0; k < a.size(); ++k) {
        CHECK(std::abs(a[k] - b[k]) < 0.02);
    }
    const float tilt = slow.pose().tilt;
    slow.step(floatCourse(2.0), 0.0f);
    CHECK(slow.pose().tilt == tilt);
}

TEST_CASE("floating: it leans the way it goes and is never quite still") {
    FloatMotion m;
    FloatInput in;
    in.on = true;
    in.room = 3.0f;
    float least = 1.0f, most = -1.0f, tips = 100.0f, tops = -100.0f;
    for (int i = 0; i < 60 * 14; ++i) {
        const FloatPose& p = m.step(in, 1.0f / 60.0f);
        if (i > 120) {
            least = std::min(least, p.bob);
            most = std::max(most, p.bob);
            tips = std::min(tips, p.tilt);
            tops = std::max(tops, p.tilt);
        }
    }
    CHECK(most - least > 0.06f);
    CHECK(most - least < 0.25f);
    CHECK(tops - tips > 1.5f);
    in.ahead = 8.0f;
    for (int i = 0; i < 180; ++i) {
        m.step(in, 1.0f / 60.0f);
    }
    CHECK(m.pose().tilt > 12.0f);
    in.ahead = -8.0f;
    for (int i = 0; i < 180; ++i) {
        m.step(in, 1.0f / 60.0f);
    }
    CHECK(m.pose().tilt < -5.0f);
    in.armed = true;
    for (int i = 0; i < 180; ++i) {
        m.step(in, 1.0f / 60.0f);
    }
    CHECK(m.pose().arm[1].weight < 0.02f);  // the hands are the gun's
}

TEST_CASE("floating: grit comes up under them, never sinks into the ground, is pressed away, and lies down again") {
    LiftedGrit g;
    float highest = 0.0f;
    for (int i = 0; i < 60 * 4; ++i) {
        g.step(true, 5.0f, 5.0f, 2.0f, 1.3f, 0.0f, 0.0f, 1.0f / 60.0f);
        CHECK(static_cast<int>(g.bits().size()) <= LiftedGrit::kMost);
        for (const LiftedBit& b : g.bits()) {
            CHECK(b.z >= 2.0f);
            highest = std::max(highest, b.z - 2.0f);
        }
    }
    CHECK(g.bits().size() > 10);
    CHECK(highest > 0.4f);
    CHECK(highest < 2.6f);
    g.gust(5.0f, 5.0f, 2.0f, 1.0f);
    CHECK(static_cast<int>(g.bits().size()) <= LiftedGrit::kMost + LiftedGrit::kGust);
    for (const LiftedBit& b : g.bits()) {
        CHECK((b.x - 5.0f) * b.vx + (b.y - 5.0f) * b.vy > -0.6f);
    }
    for (int i = 0; i < 60 * 12; ++i) {
        g.step(false, 5.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 1.0f / 60.0f);
    }
    CHECK(g.bits().empty());
    // High up it lifts nothing.
    for (int i = 0; i < 120; ++i) {
        g.step(true, 5.0f, 5.0f, 2.0f, 12.0f, 0.0f, 0.0f, 1.0f / 60.0f);
    }
    CHECK(g.bits().empty());
}

TEST_CASE("leaping lightning: from one to the other, never twice the same way, straighter as it weakens") {
    double wide = 0.0, narrow = 0.0;
    size_t many = 0, few = 0;
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        const std::vector<BoltStrand> first = lightningLeap(seed, 0, 0.0f, 0.0f, 0.0f, 8.0f, 0.0f, 0.0f);
        const std::vector<BoltStrand> second = lightningLeap(seed, 1, 0.0f, 0.0f, 0.0f, 8.0f, 0.0f, 0.0f);
        const std::vector<BoltStrand> last = lightningLeap(seed, 0, 0.0f, 0.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.52f);
        CHECK(!first.empty());
        CHECK(!last.empty());
        const auto& way = first.front().points;
        CHECK(std::hypot(way.front().x, way.front().y, way.front().z) < 0.01f);
        CHECK(std::hypot(way.back().x - 8.0f, way.back().y, way.back().z) < 0.01f);
        CHECK(std::hypot(last.front().points.back().x - 8.0f, last.front().points.back().y, last.front().points.back().z) < 0.01f);
        CHECK(std::hypot(way[way.size() / 2].y - second.front().points[second.front().points.size() / 2].y,
                         way[way.size() / 2].z - second.front().points[second.front().points.size() / 2].z) > 0.0001f);
        CHECK(leapLongest(first, 0) < 3.0f);
        wide += leapLongest(first, 0);
        narrow += leapLongest(last, 0);
        many += first.size();
        few += last.size();
    }
    CHECK(narrow < wide * 0.75);
    CHECK(few < many);
}

TEST_CASE("leaping lightning: there at once, several strokes, gone within a second") {
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        CHECK(leapBeat(seed, 0.0f).lit > 0.9f);
        CHECK(leapBeat(seed, -0.01f).stroke == -1);
        CHECK(leapBeat(seed, kLeapSeconds).stroke == -1);
        int most = 0;
        for (int i = 0; i < 200; ++i) {
            const LeapBeat b = leapBeat(seed, static_cast<float>(i) * 0.005f);
            most = std::max(most, b.stroke);
            CHECK(b.lit >= 0.0f);
            CHECK(b.lit <= 1.01f);
        }
        CHECK(most >= 3);
    }
}

TEST_CASE("leaping lightning: what crawls over a body stays on it and dies out") {
    const std::vector<LeapLimb> limbs{{0.0f, 0.0f, 0.9f, 0.0f, 0.0f, 1.5f, 0.15f}, {0.2f, 0.0f, 1.4f, 0.3f, 0.0f, 1.0f, 0.05f}};
    size_t seen = 0;
    for (int i = 0; i < 80; ++i) {
        for (const LeapArc& a : leapArcs(9, static_cast<float>(i) * 0.0167f, 1.0f, limbs)) {
            CHECK(std::hypot(a.ax, a.ay) < 0.8f);
            CHECK(std::hypot(a.bx, a.by) < 0.8f);
            CHECK(a.bright <= 1.0f);
            ++seen;
        }
    }
    CHECK(seen > 40);
    CHECK(leapArcs(9, kLeapArcSeconds, 1.0f, limbs).empty());
    CHECK(leapArcs(9, 0.2f, 1.0f, {}).empty());
}
