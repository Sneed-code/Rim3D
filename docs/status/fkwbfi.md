# fkwbfi: the great temple, chapter six of the main story (2026-12-27)

Branch `claude/project-thread-fkwbfi`, on `mks6fz-people`. Asked for by sneed 2026-12-27: a huge ancient temple inside, Pantheon-like, drawn anew
each game, raided like a dungeon, for a main quest, with a spacer room at the end. Design: `docs/design/great-temple.md`.

- **Sim:** `TempleGen.cpp` draws the plan from the world's seed (the same JSON a ship's plan is); it is a map of its own like the cruiser. New in
  `Sites`: gates with keys or a guardian, guards who only exist once the gate before them is open (`sites` save section 5), event `SiteGateOpened`.
- **Story:** `Story_OpenEye`, chapter 6, after the ship's rear half. Five records written with Neon, lines for Tamsin.
- **Unreal:** `UGreatTempleSubsystem` (pieces, lamps, gates that go up or swing); `UImperialDeckSubsystem` leaves temple maps alone; the bowls burn
  through `UFireSubsystem::GatherEmitters`. The live fire kit
  (nki6e7) is merged in: every bowl is a flame of the kit under a number of its own (`FTempleFlame::Bowl`). Developer travel has the row "Go into the great temple". New smoke `temple`, with its rule in `smoke_map.json`.
- **Art:** 92 pieces by rule, art steps `temple-kit-models` and `temple-kit-art`. **Before the PC: unzip project file `fkwbfi/temple_raw.zip` into
  `assets/raw`** (158 MB, makes `assets/raw/temple`; every file is in `assets/pc_files.txt`).

Tested in the cloud: see the end of this note. **Never compiled in Unreal, never seen in the game.** `simcheck` on every changed file and `uecheck` pass.

On the PC: smoke `temple`, plus `aboard` and `fire` (both touched), `devtravel`. Look at: how bright bowls and white joints are, the sun through
the dome's eye, frame rate in the round hall, whether pieces meet (they go out mirrored, see "Mirror" in the design doc), the great gate from the round
hall's side (its eye must face you). Not measured: `Solids` for the new things; all but the doors block their whole cells, so none are needed.

Gate ticks (pr-lessons): 1 no number an older smoke expects was changed. 2 the smoke's journey is `TempleTests.cpp` (developer travel in,
hero there, place entered). 3, 4 waits by `Ready`, `MaxPhaseStep` 0.1. 5, 13 gates move by the frame's own time, nothing is measured in cm.
6 doesn't apply. 7 `pc_files.txt`. 8 the art steps ran in the cloud up to the FBX files, 90 of 90. 9 every engine header used is included.
10 all components in UPROPERTY. 14 no new material. 27 compares map tile and sim generation. 37 `solid-shapes` and `breakables` come after `temple-kit-art`.

Tests in the cloud (2026-12-27): unit suite 3777 of 3777 (`LooseJointTests.cpp:494`, a time limit, failed once while four suites ran at the same
time and passed in the quieter one); all 50 other ctest runs; `templeplan` 1500 plans finishable; `check_defs`, `uecheck`, `simcheck` on the changed
files; `check_surfaces` 0 too plain. After the unit suite only the gates' facing and the lamps' brightness changed; the temple and ship tests ran again.
Not run: the online check (Windows), because two other runs were going: `python3 tools/online_run.py start claude/project-thread-fkwbfi`.

**Second pass on the white room (2026-12-27), and the live fire kit merged in.** New: sharp white stone and its own dust (`sheets.py worn`), one
lamp in the well over a nearly shut eye, a low lamp in each niche, `WhiteCradle` with its lid, `GT_WhiteWall_B`, `GT_WhiteWay2` (the stone's broken
passage no longer sticks into the room). `temple_raw.zip` was replaced: unzip it again. To look at on the PC: whether the shaft of light has a hard edge
(that lamp always throws a shadow, on every quality) and how bright its pool is.
Checks: 0 doubled faces, 0 too plain on the ten pieces; 50 of 50 longer ctest runs; `uecheck`, `simcheck`, `check_defs`, tools tests.

Unit suite after the second pass and the merge: 3777 of 3777. Still no online (Windows) run: two others were going.

## The ending, checkpoints, who should come (2027-01-01)

On `mks6fz-next` (27caec79a). sneed's words of that evening; what was built is in `great-temple.md` "How it ends", `fast-travel.md` "The way home", `saves.md`
"Checkpoints", `quests.md` "Who should come", `story.md` (goals `Fight`, `Return`; `checkpoint`, `party`, `advice`, `bare`; `use.again`).
- New: `QuestStages.cpp`, `HomeReturnSubsystem`, rift `HiveBreach` with a light of its own, quest item `MouldTelemetry`. No loot in the temple. The cold
  deck is one tile away.
- **PC:** art step `spell-art` must run again (the vapour's material has a new input `Glow`; without it the insects' holes are violet). Smokes: `temple`
  (its last phase is new), `spells` (rift), `saves`, `protagonist`, `quests`.
- Look at: the fade over the HUD, the amber holes on the white floor, the two lines under YOU DIED, a hitch when a checkpoint is saved in a big colony.
- No new PC files. Never compiled in Unreal.
- Tests in the cloud (2027-01-01, on that commit): all 4,195 unit tests, 50 of 50 other ctest runs, 558 tool tests (`test_voices` not run: no scipy here), `uecheck`, `simcheck`,
  `check_lessons`, `check_defs`, the look shaders compile. Not run: the online check (Windows). It merges with `mks6fz-next` bbaf45282 without a clash; not built together.
- **Joined with the party (gd0lpy 0b4912a83) and through it `mks6fz-next` bbaf45282.** Both had made save section `fastTravel` version 2 with different contents, and Git
  merged that without a word: landmarks are 2, the way home is 3. The way home keeps its own list (everybody there, also who was told to wait or never joined) and uses the
  party's `partyFree` and `partyArrived`. Cloud, on the joined code: all 4,226 unit tests (`LooseJointTests.cpp:494`, a time limit, failed once while four suites ran together and passed
  in the second run), 50 of 50 other ctest runs, `uecheck`, `check_lessons`, `check_defs`, `simcheck` on five files. No Windows run, never compiled in Unreal.
