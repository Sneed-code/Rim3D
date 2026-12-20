# gonx4a: town and city pawn AI, phases T0 to T9 (2026-12-21)

sneed asked on 2026-12-20 for the town AI phases from the towns plan (ownership, needs, work, town orders, roles and
shifts, trade, defence, away mode, losses, rebuild and growth) as sim code with tests, cloud only, branch only until
the PR line is clear. Sim and data only: `Towns.h`, `Towns.cpp`, `TownsData.cpp`, `data/defs/Rules/TownRules.json`,
`data/towns/modern_town_a.json` (the trial layout), `Tests/TownTests.cpp` (19 cases). Design: `docs/design/town-ai.md`.

The town brain plans every resident's hour and, for towns the player is not on (and the city's background crowd),
works out what the hour did with the colony's own RimWorld numbers. The trial town (31 people) feeds itself
indefinitely, keeps its meals and components up, trades its surplus, raises the alarm, refills its roles, takes
newcomers, rebuilds and grows. 600 people for 5 days run in about 0.15 s.

**Not wired into the Sim yet: nothing changes in the game.** Towns step 2 (the planner stamps a town and makes its
pawns) and the adapter that turns `TownAssignment` into real jobs for a faction's pawns come next; the job system
still runs only for colonists. Rebuild costs in TownRules `presets` are stand-ins until the preset blueprints land.
