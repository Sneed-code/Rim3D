# Worker mechs: models, motions, sounds (branch nndwmp, on top of bv1513)

2026-12-22. Finished in the cloud. NO PR until the line is clear; merge after `bv1513`, which this branch contains (with `2v93nl`).
How it all works: [worker-mechs.md](../design/worker-mechs.md).

- Hauler, builder, farmhand and sweeper: models, 18 to 23 motions each, tear-off plates, collapse, measured hitboxes. The breacher has a mining motion.
- 112 sound files (52 cues) from CC0 recordings. Checked only as spectrograms; nobody has listened to them.
- `AnimalActorWork.cpp`: the right clip for each job, the load on the forks, weld sparks and light, dust.
- Cloud checks: full build, all 2,182 unit tests, the 41 other test programs, `check_defs.py`, `uecheck.py`, `test_update.py`.
  **Never compiled or run in Unreal.**
- Finished files: project files `nndwmp/` (models, Sounds, preview). Before the PC test copy `models/Machine_*` and `Sounds` to
  `Rim3D_Codex\_claude_workers` (not done yet); the art step `worker-mechs` does the rest, and adds the breacher's clip.

## Only the PC can prove

Unreal compile; import of the four models; how they look in the game's light; the right motion on the right job; the load sitting on the forks;
sparks and dust in the right place; sound balance; plates coming off; wreck physics; frame rate with many (61,000 to 98,000 triangles each).
Smokes: `load`, `mechs`, `binders`, `sound`.

## Time, against Astra 6.3

| | Time | Tokens |
|---|---|---|
| Claude, hauler with the shared parts and tools | 22 min | not known |
| Claude, builder, farmhand, sweeper | about 24 min for the three | not known |
| Claude, everything up to the pause (4 models, mining, sounds, wiring) | 53 min | not known |
| Astra, one war mech at medium (11 made) | 13 to 108 min | 78,942 to 140,067 |
| Astra, the trooper's high polish on top | 39.7 min | 194,002 |

Token counts for Claude are missing: the session's log was gone after the pause, before they were added up. Times are from file times.
