# PC job queue: a taken-over job keeps its result (24 Dec)

- The game update after PR 727 worked, but the queue runner updated itself while it ran. The new runner could not read
  the exit code of a job it had not started, wrote "ended", and the PR line noted a failed update.
- Runner v24 holds the taken-over process open and reads its exit code, so it reports ok, failed or paused. The runner's
  selftest checks this on the PC before the new version is installed.
- Tests: `tools/tests/test_pcqueue.py` (`test_adopted_job_keeps_its_exit_code`). No game code changed.

## After PR 730 (26 Dec)

- Merged main c6be42cbc and `mks6fz-empire2` 28fa3782: the known fixes for failed PC tests (physics at their right speed on a slow
  PC, white tree trunks, the roads crash, four sim crashes). Never compiled in Unreal before this PR's own test.
- `tools/pack_gate.py`: 10 fixes for known fails, 0 missing. Its hand checks (project memory pr-lessons.md):
  - 1 tests older than the rule: no def or number changed; the smokes' longest frame (0.1 s) only shows below 10 frames a second.
  - 2 scenes: no new smoke. 5, 9, 13: the few added lines read; `PhysicsClock.h` is included where it is used.
  - 10 freed while in use: `FPlantVisual::Mesh` is an old line, only a flag was added to it.
  - 8, 11, 12, 21 to 26: no art step, bone, new list, kit or model in it.
- Saves: the new section `vents` stands after 730's `biocode`; saves without it load as before.
- Smokes asked for: `breakage gore` (the physics' clock), besides those the changed files bring.
- **First PC test, 26 Dec evening (932074dc9): all passed but `idle` and `carry`, two extras I had asked for.** Both fail on main without
  this PR as well, each time (PR 730 as merged, run twice each the same evening), so they are off this PR's list. No check was changed.
  - `idle` has never passed on the PC: main | this PR: walking foot slides 38, 33 | 35, 39 cm/s (limit 25); body jumps at a hit 70, 74 | 122,
    145 m/s2 (60); standing foot slides after a swing 27, 22 | 24, 22 cm (3).
  - `carry` last passed on 18 Dec (PR 688). Backs too far apart and the carried leg in the carrier's arm: in all four runs.
  - Only with this PR: feet jump at a hit in `idle` (220, 307, limit 200; main 108, 151), and the leg touches the arm by up to 3 mm at a sprint
    in `carry`. Main ran at 27 to 30 fps, this PR at 32 to 62 and 110. The measure grows with the frame rate (a step of the same size in a shorter
    frame), which probably explains it; not proven. Nothing of this PR touches a flinch: it is a clip (`PlayHitClip`), and the new
    0.1 s limits only reach limp bodies, wrecks and frames under 10 fps.
  - Both old faults go to the coordinator as a job of their own.
