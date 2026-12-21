# Steady clock for the PC smoke tests (2026-12-22)

Asked for by sneed 2026-12-22 (coordinator's list, item 1: tests that a busy PC can't fail). Built on
`claude/project-thread-lzz56h` (which carries PR 706) and main. **Off by default, not run on the PC yet, no PR.**
Detail: `docs/setup/steady-clock.md`.

- **Harness** (`SmokeTest.cpp/.h`): `StartSteadyClock`, `WatchSteadyClock`, `SteadyClockReport`; the phase's busy factor
  and frame samples use real frame lengths when it is on. No test's own checks changed.
- **`GameClock.h/.cpp`**: the clock for play timers, equal to `FPlatformTime` in play; 7 game files' timers (and two smoke timers) moved to it.
- **`SteadyClockPlan.h`** plus `SteadyClockPlanTests.cpp`: loosens the step rather than run into the time limit.

**What saved PC results of 12-10 to 12-21 say.** Failures it should end (slow frames): levels "morning only got to
08:00", mechs "a strike's blow came 0.10 / 0.19 s off", probably feel's camera shake and falling debris at 11 to 26 fps, melee's
late blows, newgame's merged touch-downs. Failures it will not end, because they happened at 60 to 88 fps: jump,
638's melee and motion pops. Parkour stays in real time: a slow frame there showed a real bug.
Gunrange's arm-in-gun is mostly real, and at 14 fps gunrange has no time left for the steady
clock. Mechs left standing, missing models and loading failures are not about time.

**PC proof** (no load needed: `-ini:Engine:[SystemSettings]:t.MaxFPS=15` makes a slow PC on demand), each with that
argument: `mechs -SteadyClock`, `feel -SteadyClock`, `levels -SteadyClock` pass with `missedFrames` 0;
`newgame -SteadyClock -TimeoutSeconds 480` passes inside its limit; `jump -SteadyClock` **must still fail** on a build
without the jump landing fix (proof that it hides no real snap). About 25 minutes after the build. Then set `"steadyClock": true` in the switches file.
