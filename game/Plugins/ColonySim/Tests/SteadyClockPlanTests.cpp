// The smoke tests' steady clock (game/Source/Rim3D/SteadyClockPlan.h, docs/setup/steady-clock.md): the step only loosens,
// and a slow PC never plans past the time limit when real time would have fitted.
#include <algorithm>

#include "../../../Source/Rim3D/SteadyClockPlan.h"

#include "doctest.h"

namespace {

struct SteadyRun {
    double real = 0.0;
    double stepAtEnd = 0.0;
};

/** A test of `play` game seconds and `loading` seconds of start-up on a PC whose frames take `frame` seconds. */
SteadyRun runSteady(double step, double play, double loading, double frame, double limit, bool watch = true) {
    double used = loading;
    double nextLook = 0.0;
    while (play > 0.0 && used < 100000.0) {
        if (watch && used >= nextLook) {
            nextLook = used + 5.0;
            if (step > 0.0) step = SteadyClockPlan::nextStep(step, play, frame, used, limit);
        }
        play -= step > 0.0 ? std::min(frame, step) : frame;
        used += frame;
    }
    return {used, step};
}

}  // namespace

TEST_CASE("steady clock: a fast PC runs in real time") {
    CHECK(SteadyClockPlan::realSeconds(60.0, 0.010, SteadyClockPlan::kFine) == doctest::Approx(60.0));
    const SteadyRun run = runSteady(SteadyClockPlan::kFine, 60.0, 20.0, 0.010, 300.0);
    CHECK(run.real == doctest::Approx(80.0).epsilon(0.01));
    CHECK(run.stepAtEnd == SteadyClockPlan::kFine);
}

TEST_CASE("steady clock: a slow PC plays slower") {
    CHECK(SteadyClockPlan::realSeconds(60.0, 0.1, SteadyClockPlan::kFine) == doctest::Approx(360.0));
    // jump: 40 s of play at 10 frames a second, limit 600 s.
    const SteadyRun run = runSteady(SteadyClockPlan::kFine, 40.0, 20.0, 0.1, 600.0);
    CHECK(run.real == doctest::Approx(260.0).epsilon(0.02));
    CHECK(run.stepAtEnd == SteadyClockPlan::kFine);
}

TEST_CASE("steady clock: loosens one step, then to real time, to end within the limit") {
    // 130 s at 10 frames a second: 780 s with the fine step, 390 s with the coarse one.
    const SteadyRun coarse = runSteady(SteadyClockPlan::kFine, 130.0, 20.0, 0.1, 600.0);
    CHECK(coarse.stepAtEnd == SteadyClockPlan::kCoarse);
    CHECK(coarse.real < 600.0);
    // The gun range at 14 frames a second (PR 644): 216 s of play after 184 s of loading.
    const SteadyRun real = runSteady(SteadyClockPlan::kCoarse, 216.0, 184.0, 0.071, 600.0);
    CHECK(real.stepAtEnd == 0.0);
    CHECK(real.real < 600.0);
}

TEST_CASE("steady clock: the step never gets finer and never costs the time limit") {
    for (const double step : {SteadyClockPlan::kFine, SteadyClockPlan::kCoarse}) {
        for (double frame = 0.005; frame < 0.4; frame *= 1.3) {
            for (double play = 5.0; play < 400.0; play *= 1.7) {
                for (double loading = 10.0; loading < 300.0; loading *= 2.0) {
                    const double next = SteadyClockPlan::nextStep(step, play, frame, loading, 600.0);
                    CHECK((next == 0.0 || next >= step));
                    const double plain = runSteady(0.0, play, loading, frame, 600.0, false).real;
                    const double steady = runSteady(step, play, loading, frame, 600.0).real;
                    if (plain < 590.0) CHECK(steady < 600.0);
                }
            }
        }
    }
}
