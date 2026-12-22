# Worker mechs: models, motions, sounds (branch nndwmp, on top of bv1513)

2026-12-22, paused to save usage. NO PR until the line is clear.

- Done: hauler, builder, farmhand, sweeper (tools/worker_mechs: models, paint, motions, tear-off plates, collapse), the breacher's
  "Mine" clip, 112 sound files, game data (wire.py), measured hitboxes, art step `worker-mechs`, AnimalActorWork.cpp (work clips,
  load on the forks, weld sparks, dust). check_defs and uecheck pass.
- Not done or checked: the C++ build and tests (stopped part way; new Tests/WorkerMechTests.cpp has never run). The hauler and
  builder were repainted and not looked at since. Nobody has listened to the sounds; they were only checked as spectrograms.
- Finished files: project files nndwmp/models and nndwmp/Sounds. For the PC, the Machine_* folders and Sounds go to
  Rim3D_Codex\_claude_workers (not copied yet).
- NEXT: build with -j4 and run ctest, look at hauler and builder once, family preview picture, docs/design/worker-mechs.md, time and
  token log against Astra, art playbook lessons, copy to the PC, project memory note.
- Only the PC can prove: Unreal compile, import, look in game, clips on the right jobs, sound balance, wreck physics, fps.
