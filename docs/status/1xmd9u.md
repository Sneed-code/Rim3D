# Big battles run fast (2026-12-22, PAUSED part way, no PR)

Branch `claude/project-thread-1xmd9u`, on top of `claude/project-thread-ce4ogk` (merged once more 12-22; that branch may get
another Windows fix). Cloud only until the coordinator says the PC line is clear.

**Bench:** `simrun --battle 200 [--commanded] --seeds 2 --steps 1500` (Tools/simrun/BattleScenario.cpp): the Debug battle at
any size, step cost (average, dearest second, p99, worst), outcome, cover, roles, stuck fighters, path waits, state hash.
`--commanded`: side 1 is the player's, under one squad attack-move.

**Done**
1. Cheaper thinking, same decisions (state hashes identical at 30, 100, 200 and 200 commanded over 1000 steps on seed 42):
   `info` by index, friends' sightings merged in place, friend-in-line traces test bodies before ground, crowding by grid.
2. `spreadPlans` (FighterRules `plansAtOnce` 32): an army given one order planned in the same step for ever after (214 plans
   in one step). Now about 41 at most.
3. Path queue: fighters changed their mind before their path came and went to the back of the queue for ever. They now wait
   for it (`awaitsPath`), and a long queue gets up to 5x work (`Pathfinder::crowdBudget`).

200 a side, ms a step (seed 42; before is 1000 steps on a busier machine, after is 1500 steps, so not a clean comparison yet):

| | before avg / p99 / worst | after avg / p99 / worst | stuck before / after |
|---|---|---|---|
| commanded | 15.2 / 58.8 / 67.4 | 7.9 / 14.6 / 19.2 | 51 / 1 |
| not commanded | 15.7 / 30.2 / 37.3 | 6.8 / 16.5 / 20.5 | 2 / 5 |

Items 2 and 3 change how fights play out (timing of plans), so outcomes still need comparing over more seeds.

**Just added, compiled but NOT run:** `chooseRole` lets attack-moving squad members suppress, flank and push
(`!f.moveOrdered || f.advances`, FighterTeam.cpp).

**Next:** measure that change; profile again; clean before/after at 30, 100, 200 (4+ seeds, also `--commanded`; "before" is
commit 1d2a1a2 with the bench files added); compare outcomes; add tests (plan spreading, path waiting, squad roles);
write `docs/design/big-battles.md` (code comments already point to it) and update squads.md "Crowd fight brain".
**No tests have been run on this branch yet**: full ctest, `check_defs.py`, raid soak.
