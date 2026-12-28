// Feet that hold and step under a fight's clips (docs/design/melee-feet.md).
#include "ColonySim/FootPlant.h"
#include "ColonySim/FootSlide.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

using namespace colony;

namespace {

constexpr float kPlantTestDt = 1.0f / 60.0f;

// A 1.80 m body standing with its feet apart, carried `x` metres along +x; `lift` raises both feet.
FootPlantIn plantTestStand(float x, float lift = 0.0f) {
    FootPlantIn in;
    for (int s = 0; s < 2; ++s) {
        const float y = s == 0 ? 0.12f : -0.12f;
        in.ankle[s] = {x, y, 0.09f + lift};
        in.ball[s] = {x + 0.13f, y, 0.02f + lift};
        in.hip[s] = {x, y, 0.93f + lift};
        in.knee[s] = {x + 0.12f, y, 0.52f + lift};
        in.leg[s] = 0.88f;
        in.flatAnkle[s] = 0.09f;
        in.flatBall[s] = 0.02f;
    }
    in.size = 0.88f;
    return in;
}

struct PlantTestRun {
    float slide = 0.0f;    // metres a held foot went over the ground
    float jump = 0.0f;     // the furthest an ankle went in one frame
    float apart = 0.0f;    // the furthest an ankle was from its hip, as a share of the leg
    int bothUp = 0;        // frames with neither foot held
};

// The body carried `metres` along in `seconds`, then standing for half a second more.
PlantTestRun plantTestCarry(FootPlant& plant, float metres, float seconds, float dt = kPlantTestDt) {
    PlantTestRun run;
    plant.begin(plantTestStand(0.0f), nullptr);
    LegVec last[2] = {plant.ankle(0), plant.ankle(1)};
    bool heldLast[2] = {true, true};
    for (float t = dt; t < seconds + 0.5f; t += dt) {
        const FootPlantIn in = plantTestStand(metres * std::min(1.0f, t / seconds));
        plant.step(in, dt, true);
        for (int s = 0; s < 2; ++s) {
            const LegVec& at = plant.ankle(s);
            const float went = std::hypot(at.x - last[s].x, at.y - last[s].y);
            run.jump = std::max(run.jump, went);
            if (plant.held(s) && heldLast[s]) {
                run.slide += went;
            }
            const float down = in.hip[s].z - plant.drop() - at.z;
            run.apart = std::max(run.apart, std::hypot(at.x - in.hip[s].x, down) / in.leg[s]);
            last[s] = at;
            heldLast[s] = plant.held(s);
        }
        run.bothUp += !plant.held(0) && !plant.held(1) ? 1 : 0;
    }
    return run;
}

}  // namespace

TEST_CASE("Planted feet: a body carried on steps after itself and never slides") {
    // The step into a sword blow (0.9 m in 0.7 s) and a body driven back by a heavy one (1.2 m in 0.4 s).
    for (const auto& [metres, seconds] : {std::pair{0.9f, 0.7f}, std::pair{1.2f, 0.4f}, std::pair{-0.6f, 0.3f}}) {
        CAPTURE(metres);
        FootPlant plant;
        const PlantTestRun run = plantTestCarry(plant, metres, seconds);
        // Thrown at three metres a second the feet can't quite keep up: a tenth of the way at most.
        CHECK(run.slide < (std::fabs(metres) > 1.0f ? 0.12f : 0.03f));
        CHECK(run.jump < 0.20f);  // a quick step, never a snap
        CHECK(run.apart < 1.06f);  // for a frame or two, before the hips have sunk: the heel comes up instead
        CHECK(run.bothUp == 0);  // one foot at a time
        CHECK(plant.steps() >= 2);
        for (int s = 0; s < 2; ++s) {
            CHECK(std::fabs(plant.ankle(s).x - metres) < 0.2f);  // under the body again
        }
    }
}

TEST_CASE("Planted feet: the same steps at any frame rate") {
    FootPlant fast;
    FootPlant slow;
    const PlantTestRun a = plantTestCarry(fast, 0.9f, 0.7f, 1.0f / 120.0f);
    const PlantTestRun b = plantTestCarry(slow, 0.9f, 0.7f, 1.0f / 15.0f);
    CHECK(a.slide < 0.03f);
    CHECK(b.slide < 0.05f);
    CHECK(std::abs(fast.steps() - slow.steps()) <= 1);
    CHECK(std::fabs(fast.ankle(0).x - slow.ankle(0).x) < 0.2f);
}

TEST_CASE("Planted feet: a standing body is left as it stands, a small sway moves no foot") {
    FootPlant plant;
    plant.begin(plantTestStand(0.0f), nullptr);
    for (int i = 0; i < 120; ++i) {
        plant.step(plantTestStand(0.03f * std::sin(static_cast<float>(i) * 0.1f)), kPlantTestDt, true);
    }
    CHECK(plant.steps() == 0);
    CHECK(plant.ankle(0).x == doctest::Approx(0.0f));
    CHECK(plant.drop() < 0.01f);
}

TEST_CASE("Planted feet: in a leap both feet are the clip's") {
    FootPlant plant;
    plant.begin(plantTestStand(0.0f), nullptr);
    float x = 0.0f;
    for (int i = 0; i < 30; ++i) {
        x += 0.05f;
        plant.step(plantTestStand(x, 0.25f), kPlantTestDt, true);
    }
    CHECK_FALSE(plant.held(0));
    CHECK_FALSE(plant.held(1));
    CHECK(plant.ankle(0).x == doctest::Approx(x));
    CHECK(plant.steps() == 0);
}

TEST_CASE("Planted feet: it takes hold where the feet were drawn and lets go without a jump") {
    FootPlant plant;
    const LegVec shown[2] = {{0.1f, 0.12f, 0.09f}, {-0.1f, -0.12f, 0.09f}};
    plant.begin(plantTestStand(0.0f), shown);
    plant.step(plantTestStand(0.0f), kPlantTestDt, true);
    CHECK(plant.ankle(0).x == doctest::Approx(0.1f).epsilon(0.05));
    LegVec last = plant.ankle(0);
    int frames = 0;
    while (plant.active() && frames < 120) {
        plant.step(plantTestStand(0.0f), kPlantTestDt, false);
        CHECK(std::fabs(plant.ankle(0).x - last.x) < 0.03f);
        last = plant.ankle(0);
        ++frames;
    }
    CHECK(frames < 60);
    CHECK(last.x == doctest::Approx(0.0f).epsilon(0.01));
}

TEST_CASE("Planted feet: a knee bends toward the toes wherever the foot is held, never back") {
    for (const float off : {-0.45f, -0.2f, 0.2f, 0.45f}) {
        CAPTURE(off);
        FootPlant plant;
        FootPlantIn in = plantTestStand(0.0f);
        in.knee[0].x = in.hip[0].x - 0.002f;  // the clip's leg all but straight: its own bend says nothing
        const LegVec shown[2] = {{off, 0.12f, 0.09f}, {0.0f, -0.12f, 0.09f}};
        plant.begin(in, shown);
        plant.step(in, kPlantTestDt, true);
        CHECK(plant.knee(0).x > 0.3f);
    }
}

namespace {

FootSlide plantTestJudge() {
    FootSlide judge;  // in cm
    judge.ankleStands = 9.0f;
    judge.ballStands = 2.0f;
    return judge;
}

}  // namespace

TEST_CASE("A drawn foot's slide: real steps are no slide, at any frame rate") {
    for (const auto& [metres, seconds] : {std::pair{0.24f, 0.1f}, std::pair{0.4f, 0.4f}, std::pair{0.9f, 0.7f}, std::pair{-0.6f, 0.3f}}) {
        for (const float fps : {20.1f, 30.0f, 60.0f, 120.0f}) {
            CAPTURE(metres);
            CAPTURE(fps);
            FootPlant plant;
            plant.begin(plantTestStand(0.0f), nullptr);
            FootSlide judge[2] = {plantTestJudge(), plantTestJudge()};
            float most = 0.0f;
            for (float t = 1.0f / fps; t < seconds + 0.5f; t += 1.0f / fps) {
                const FootPlantIn in = plantTestStand(metres * std::min(1.0f, t / seconds));
                plant.step(in, 1.0f / fps, true);
                for (int s = 0; s < 2; ++s) {
                    const LegVec ankle = plant.ankle(s);
                    const LegVec ball = ankle + (in.ball[s] - in.ankle[s]);
                    most = std::max(most, judge[s].step(ankle * 100.0f, ball * 100.0f, plant.held(s), 1.0f / fps));
                }
            }
            CHECK(plant.steps() >= 2);
            CHECK(most < 2.0f);
        }
    }
}

TEST_CASE("A drawn foot's slide: along the ground it counts, whatever is reported") {
    for (const bool reported : {false, true}) {
        FootSlide flat = plantTestJudge();
        FootSlide toes = plantTestJudge();  // the heel up, dragged on the ball
        FootSlide air = plantTestJudge();
        float slid[3] = {0.0f, 0.0f, 0.0f};
        for (int i = 0; i <= 20; ++i) {
            const float x = static_cast<float>(i);
            slid[0] = flat.step({x, 0.0f, 9.0f}, {x + 13.0f, 0.0f, 2.0f}, reported, kPlantTestDt);
            slid[1] = toes.step({x, 0.0f, 14.0f}, {x + 11.0f, 0.0f, 2.0f}, reported, kPlantTestDt);
            slid[2] = air.step({x, 0.0f, 14.0f}, {x + 13.0f, 0.0f, 7.0f}, false, kPlantTestDt);
        }
        CHECK(slid[0] == doctest::Approx(20.0f));
        CHECK(slid[1] == doctest::Approx(20.0f));
        CHECK(slid[2] == 0.0f);
    }
}

TEST_CASE("A drawn foot's slide: rolling over the ball and turning on the heel are none") {
    FootSlide roll = plantTestJudge();
    FootSlide turn = plantTestJudge();
    float rolled = 0.0f;
    float turned = 0.0f;
    for (int i = 0; i <= 30; ++i) {
        const float a = static_cast<float>(i) * 0.03f;
        rolled = roll.step({13.0f - 13.0f * std::cos(a), 0.0f, 9.0f + 13.0f * std::sin(a)}, {13.0f, 0.0f, 2.0f}, false, kPlantTestDt);
        turned = turn.step({0.0f, 0.0f, 9.0f}, {13.0f * std::cos(a), 13.0f * std::sin(a), 2.0f}, false, kPlantTestDt);
    }
    CHECK(rolled < 0.1f);
    CHECK(turned < 0.1f);
}

TEST_CASE("A drawn foot's slide: a frame too long to see a step in is counted, not judged, unless the foot is said to be down") {
    FootSlide judge = plantTestJudge();
    judge.step({0.0f, 0.0f, 9.0f}, {13.0f, 0.0f, 2.0f}, false, 0.2f);
    CHECK(judge.step({30.0f, 0.0f, 9.0f}, {43.0f, 0.0f, 2.0f}, false, 0.2f) == 0.0f);
    CHECK(judge.unseen == 1);
    FootSlide held = plantTestJudge();
    held.step({0.0f, 0.0f, 9.0f}, {13.0f, 0.0f, 2.0f}, true, 0.2f);
    CHECK(held.step({30.0f, 0.0f, 9.0f}, {43.0f, 0.0f, 2.0f}, true, 0.2f) == doctest::Approx(30.0f));
}
