# The steady test clock

Added 2026-12-22 (branch `claude/project-thread-m1ldco`). **Off by default** until a PC run proves it.

A smoke test plays in real time. On a busy PC a frame takes 60 to 200 ms, so the game moves in jumps: a blow lands
several sim steps before the picture shows it, physics loses time, a check that looks once a frame looks five times
instead of sixty. With the steady clock on, no frame counts for more than a set step of game time. A slow PC then plays
the same test slower, frame by frame as a fast PC would. Frames shorter than the step are untouched, so on a fast PC
nothing changes.

It uses Unreal's own limit (`UGameEngine::MaxDeltaTime`). A fully fixed step (`FApp::SetUseFixedTimeStep`) was not used:
it also changes fast PCs, where it would hide a pop that only shows at 80 frames a second.

## The switch

- In `%LOCALAPPDATA%\Rim3D\SmokeSwitches.json` (`smoke-switches.md`): `{ "steadyClock": true }`. Every copy on the PC
  reads it at the start of a smoke run. Missing or `false`: off.
- For one run: `-SteadyClock` after the test's name; `-NoSteadyClock` beats both.

A run with it on says so in its notes and in `steadyClock` in the result file (step, frames held, longest frame, seconds
of play, real seconds, `missedFrames`: must be 0). Frame rates in the results stay real ones.

## Steps and time limits

| Step | Tests |
|---|---|
| 1/60 s | jump, motion, moves, idle, melee, finishers, fights, carry, hurt, feel, gore, mechs, aircraft, freehand, holes, duel with `-DuelWatch` |
| 1/30 s (one sim step) | every other test |
| never | creator, showcase, compare, duel and gunrange by hand, scenes from the Debug page; battle, perf, crowd, bigbase and colonyview (they measure the frame rate); parkour (below) |

A slow PC takes longer: at 15 frames a second a 1/60 test plays at a quarter speed. Every 5 seconds the harness works out
whether the play left fits in 80% of the time limit. If not it loosens the step to 1/30, then to real time, and writes
"Steady clock loosened" in the notes. A result with that note is only as good as one without the clock from there on.
The rule is `SteadyClockPlan.h`, tested in the cloud (`SteadyClockPlanTests.cpp`).

## Real time and game time in code

Timers that count play and are read next to sim or key presses use `GameClock::Seconds()` (`GameClock.h`): the kept
attack press and the heavy-attack hold, blast throws, loose-piece kicks, alerts, letters and their pods, notices, the
overseer's double click. In play it is exactly `FPlatformTime::Seconds()`. On `FPlatformTime` they would run out too
early in a slowed test. Use it for a new timer of that kind.

Still `FPlatformTime`, on purpose: stopwatches (chunk build times), the test's time limit, retries for missing models,
and small HUD texts. The death screen too: no smoke dies on purpose. **A smoke that tests the death screen must move it
to `GameClock` first.**

## What it does not do

- Checks of how long our code takes stay real: fire's ground chunk, horizon's first build, sky's snow chunk.
- It hides no bug that shows on a PC at 30 or 60 frames a second or more. It does hide bugs that need a frame longer than
  the step, such as a pop after a hitch. This is not theory: the climber stuck on a wall top (12-22) came from one slow
  frame. So parkour stays in real time (its checks already allow for a frame's length), and an odd run with
  `-NoSteadyClock` is worth it for any test of movement.
- With it on, the slow-frame allowances in `smoke-switches.md` for jump, melee and gunrange never apply, so those checks
  are at their strictest. (After a loosening to real time they apply again.)
