# Smoke checks that failed on slow frames (n4u998, 2026-12-19)

Read-only review found smoke checks that can fail a correct PR on a busy PC (memory: flaky-smokes-nnjj9l). This branch
fixes the six worst in smoke code only (no game, line or time-limit changes) and adds a report-only battle fps compare.
Every fix has an on/off switch in `%LOCALAPPDATA%\Rim3D\SmokeSwitches.json`: docs/setup/smoke-switches.md.

- jump, melee, mechs: per-frame limits get a slow-frame allowance only on frames slower than 30 fps.
- fire chunk build and horizon first build: limits scale by how slow the phase's frames were (1x on an idle PC).
- levels morning: the clock runs to 10:00 in one frame.
- battle: fps against main's newest clean run, report only.

Not changed (checked, not frame-rate bound): mech wreck checks (game time clamps at 0.4 s a frame, wrecks sleep by 10 s
of game time), jump's foot-at-touchdown and foot-in-ground checks (no evidence they depend on frame rate).
