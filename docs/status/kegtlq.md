# Colony bugs found by simulating years (2026-12-22)

Branch `claude/project-thread-kegtlq`, no PR until the coordinator says the line is clear. No Unreal code touched.
New tool: `simrun --scenario year --soak` (`docs/design/colony-scenario.md` "Soak watch"). Helper programs and logs:
project files `soak-kegtlq/`. Seeds below are for `--scenario year` with `--biome`, `--size` and `--seed`.

**Fixed, each with a test that fails on the old code, worst first:**
1. Saves that would not load after a colonist left for good with things in its bag (temperate 384 seed 5 day 29; temperate
   swamp 384 seed 9 day 16). Such saves load now.
   **And saves that would not load once an animal or pawn had left a visited town's map** (caravan to a town, save there or any
   time after): found by a repaired test, `OtherMapTests.cpp`. The home map had the same gap for one second at a time.
2. Diseases came 4 to 10 times too often, malaria in the tundra too (tundra 256 seed 4: 5 of 6 colonists ill by day 12).
   They follow the biome's own table now (`Biomes.json` `diseases`, https://rimworldwiki.com/wiki/Disease).
3. Beds stayed reserved for the dead, so the sick lay on the floor and died (temperate 384 seed 5 day 29 to 34).
4. Raiders and visitors wore clothes made of nothing and froze (tundra 256 seed 4: 16 visitors); they dress for the weather.
5. A kidnapper and a woken captive stuck at the map edge for good (temperate 384 seed 5 day 36).
6. A colonist with frozen hands stood at a wall for good, taking work it could not do (arid 512 seed 7 day 35).
7. An automatic alarm kept a colony at its posts for a day (tropical swamp 384 seed 6 day 13); ends after 2 unseen hours.
8. A hungry medic turned round 600 times an hour and never ate (temperate 384 seed 5 day 11).
9. Doctors chased patients who kept walking, 330 failed tends in 8 runs; the patient holds still now.
10. A colonist kept trying to clean dirt under walls, about 253 000 failed jobs (arid 512 seed 7 day 38 on).
11. A wall built uphill piece by piece never stepped up (found by a repaired test).
12. A dropped load lay as one pile over the stack limit (desert 384 seed 2 day 0).
13. Save and load: hunters held fire differently (boreal 384 seed 3 day 20), room floors were planned anew (arid 512 seed 7 day 18).
14. In a heat wave nobody slept for as long as it lasted: any room hotter than a pawn can stand counted as on fire (arid 512
   seed 7 day 18 on, all five at no rest).
15. Loading in the middle of a solar flare lit the power for a second and drained batteries (tundra 256 seed 4 day 59).
16. Colonists with no rest left stood at their posts through a day-long alarm (tropical swamp 384 seed 6 day 23, nine mad
   cobras 70 m out). They go to sleep now, unless an enemy is near, and come back with 30% rest.
17. A mad animal with a wall or tree between it and its target stood still for a day in sight of the base and kept the alarm
    on (temperate 256 seed 15 day 13, a squirrel). It goes round now, so mad animals are a little more dangerous.
18. A colonist halfway over a turret dropped its job, "no way there" (tropical swamp 384 seed 6 day 7).

123 test files ran their `*_REQUIRE` condition twice, which silently ended some tests: now once. That uncovered number 11,
the visited-town saves and twelve out-of-date tests, all corrected.

**Data only, needs its own fast-lane PR** (commit 9fcbe7f): 36 animals got RimWorld's comfortable temperatures; they had
0 to 40 C, and 105 froze in tundra 256 seed 4.

**Left, not bugs we can prove or not ours to change:**
- Heatstroke and hypothermia grow 0.08 a day per degree and go 0.9 a day; RimWorld's are probably about 0.065 and at least
  1.5, but the wiki gives no numbers. A 58 C heat wave kills a colony without coolers (arid 512 seed 7 day 18).
- Hunters give up on half their hunts after 15 minutes without a hit (boreal 384 seed 3); animals run and hares are small.
- The scripted player: hunts only within 50 m, so tundra 256 seed 4 starved on day 45 with 21 caribou on the map; leaves
  sites without steel; a sick colonist gets up to work; raids wipe it out now and then (desert 384 seed 2 day 46 to 54).
- `diseaseOnsetMtbDays` in the medicine rules is not used. Mechanites, organ decay and animals' diseases are not in the game;
  their share of the outbreaks doesn't come.
- Cold bog seed 10 and extreme desert seed 12 find no start tile.

**PAUSED (usage).** Next: finish the full unit run on the last commit (first 15 of 36 blocks were green) and the other 41 ctest checks
(green one alarm fix earlier, not since the mad animal fix), read the long games still going (rainforest 256 seed 16, 1024 seed 17,
384 seed 18; temperate 256 seed 15), then report the ranked list. The animals' temperatures (9fcbe7f) go as their own fast-lane PR.
