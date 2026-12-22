# Colony bugs found by simulating years (2026-12-22)

PAUSED part way (usage limit). Branch `claude/project-thread-kegtlq`, no PR until the coordinator says the line is clear.
New tool: `simrun --scenario year --soak` (`docs/design/colony-scenario.md` "Soak watch"). Helper programs, logs and two saves:
project files `soak-kegtlq/`.

**Fixed, each with a test** (the tests fail on the old code except where noted):
1. Saves that would not load after a colonist left for good with things in its bag (temperate 384 seed 5, day 29); such saves load now.
2. Beds stayed reserved for the dead, so the sick lay on the floor and died (same run, day 29 to 34).
3. A kidnapper and a colonist who woke up stuck at the map edge for good (same run, day 36).
4. An automatic alarm kept a colony at its posts for a day (tropical swamp 384 seed 6, day 13); it ends after 2 unseen hours.
5. A hungry medic turned round 600 times an hour and never ate (temperate 384 seed 5, day 11).
6. A colonist kept trying to clean dirt under walls, 226 000 failed jobs (arid 512 seed 7, day 38 on).
7. A dropped load lay as one pile over the stack limit (desert 384 seed 2, day 0).
8. Hunters held fire differently after a load (boreal 384 seed 3, day 20).
9. Room floors were planned anew on loading (arid 512 seed 7, day 18). Its new test is not yet proven to fail on the old code
   (it stopped early, see "Unfinished").

**Unfinished, last commit, NOT BUILT OR TESTED:**
- Raiders and visitors dressed for the cold (`Sim::dressForCold`, test in `ColdAndArmsTests.cpp`): 16 visitors froze in tundra 256 seed 4.
- 75 test files: the `*_REQUIRE` macros ran their condition twice, so some tests stopped silently; now once. Run them all for
  failures this uncovers.
- 36 animals got RimWorld's comfortable temperatures (data only; `check_defs.py` passes). Number tweaks need their own PR: split it off.

**Next:** build at -j4, full ctest, `check_defs.py`; then a second wave of runs on the fixed build. Still to look at: arid 512
seed 7 differs from its loaded copy at day 57 02:00; a colonist stuck on BuildFrame there, day 35; doctors giving up on walking
patients (70 times in temperate seed 5); hunts given up (61 in boreal seed 3). Not run: cold bog and extreme desert (no start tile
with those seeds), ice sheet, 1024 m, 120 days.
