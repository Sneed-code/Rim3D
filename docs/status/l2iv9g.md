# Status: captives in chains and ropes (branch claude/project-thread-l2iv9g)

2 January 2027. On pack story (mks6fz-story) with the town life branch fnxux8 merged in: take it after, or together with, fnxux8. No PR of its own.

What it does: people who are held are drawn in cuffs, leg irons, collars and ropes and move like it, slave caravans walk chained neck to
neck, prisoners hang in wall shackles and frames. `docs/design/captives.md`.

- Sim: `Bound.h` (new, the rule for hands and feet), `Captives.h` (new, who is held), job `Shackled`, `SimMotions`, pace of a chained walk.
  Data: `CaptiveRules`, 13 `Motions`, 15 takes, `WallShackles`, `ShackleFrame`, `MarketSlave` without clothes (sneed 2027-01-02).
- Unreal side: `URestraintSubsystem` (new), `ASimPawnActor::UpdateBound`. **Never compiled in Unreal, never run in the game.** simcheck and
  uecheck are clean.
- PC files: project files `l2iv9g/captives-codex.tar`, unpacked in `{codex}` (folder `_captives`, 21 MB, in `assets/pc_files.txt`), and the 15 clips
  `Mocap/clean/Captive*/` to `game\Saved\Mocap\<Name>\`.
- Art steps: `captives-models`, `captives-art` (new), then the animation import, `solid-shapes` and `breakables` again for the two buildings.
- Smokes: `captives` (new, records only), `motion`, `carry`, `townlife`.
- To look at in the game: cuffs over very wide sleeves, a limp body whose wrists are tied behind it, the two rings of a frame against a very tall person.
- No painted build menu icon for the two buildings yet (the icons are on another branch).

Rough film: project files `l2iv9g/captives_rough.mp4`, by `tools/captives/film.py` with the game's own rule.

Checks, 2 January 2027, in the cloud: all unit tests, all 50 other ctest runs, `check_defs`, tools tests, `uecheck` clean; `simcheck` clean on the changed files.

fnxux8 29d9ccdd6 (hands that hold, flute, slow dance) merged in, 2 January 2027. On the merged code only the 18 test files it touches were run (243 cases, all pass), with `check_defs`, `uecheck`, `simcheck` on 5 files and the tools tests; the full ctest run was before this merge.

**Adults only.** No pawn is ever younger than 18: `kAdultAge` in `Colonist.h`, held to by the maker (`Colonist.cpp`) and the loader (`Save.cpp`). On top of that `CaptiveSystem::find` leaves out anybody younger, for every way to be held (prisoner, for sale and so in a slave line, taken, carried tied). Test: `CaptivesTests.cpp`, "nobody under adult age is ever chained, roped, carried tied or put on a line, whoever holds them"; "people for sale are grown, have nothing on, ..." checks the ages a slave market brings.

**Files.** All 15 clips and all 24 model and picture files stand in `assets/pc_files.txt` with their sizes. After this change the captive, prisoner, slave, slave market, trade and save tests were run again (all pass), not the full suite.
