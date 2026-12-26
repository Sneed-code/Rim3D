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
- Smokes worth asking for: `idle breakage carry gore` (the physics' clock), besides those the changed files bring.
