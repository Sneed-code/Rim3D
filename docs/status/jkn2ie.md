# Checks that fail by chance (2026-12-26)

On top of `mks6fz-playtest` a58a275e. Never compiled in Unreal, never run on the PC. No check was loosened, no sim code changed.

- **Physics in slow motion below 30 frames a second.** Unreal moves falling things on by at most `MaxPhysicsDeltaTime` a frame; ours was
  not set, so it was 1/30 s. At 10 frames a second everything limp or broken fell at a third of its speed while our clocks ran on: a dead
  machine was helped down again before its last push had moved it and put to sleep standing, pieces of a broken building were frozen in the
  air. Epic's documents describe the limit; that it caused the "still stands" fails is my conclusion, not measured on the PC. Now 0.1 s
  (`DefaultEngine.ini`, `PhysicsClock.h`). It shows in play too: ragdolls fall at their right speed on a slow frame.
- The clocks of dead machines, carcasses and broken buildings (`AnimalActor`, `WreckSubsystem`) count the physics' own time, also at
  double and triple speed. The pull that keeps a downed body over its spot (`PawnActor`) is held to what one frame can take.
- **A frame uses up at most 0.1 s of any smoke's phase** (was 0.5 s, which held nothing back: Unreal gives a frame at most 0.4 s). So a
  phase can't run ahead of what falls in it. Only `riding` keeps its own setting. Below 10 frames a second a test takes longer: at 8, a
  quarter longer.
- Smoke `idle`, phase `swings`: a first frame over 0.1 s skipped the order to walk home.
- **The crash in `levels`** (PR 730's fifth test) matches a fault in Unreal 5.8 that somebody else reported with the same call stack, only in
  games run through the editor program, as ours is: https://forums.unrealengine.com/t/2877148. Its workaround is in
  `DefaultEngine.ini`: `r.Nanite.Editor.DrawLists.AsyncUpdates=0`. Epic hasn't answered there; the match is by the stack, not proven.
  If it comes again, next try `r.RDG.ParallelDestruction=0` with `r.RDG.ParallelExecute=1` (a sister fault, forum topic 2857163).
- New automatic check `slow-physics` in `tools/check_lessons.py`: the number in the ini and the one in the code stay the same.

Looked at and left alone: `jump` and `gunrange` haven't failed by chance since PR 716 (23 December); `gunrange`'s one fail after it was a
wrong start (no `-GunRangeScript`). `mechs`' blow timing was fixed in 5a493790.

**On the PC:** all smokes run anyway in the pack this joins. Look at `mechs`, `gore`, `breakage`, `holes`, `animals`, `carry`, `glasshouse`.
