# gonx4a: town and city pawn AI, phases T0 to T9 (2026-12-21)

sneed asked on 2026-12-20 for the town AI phases from the towns plan (ownership, needs, work, town orders, roles and
shifts, trade, defence, away mode, losses, rebuild and growth) as sim code with tests, cloud only, branch only until
the PR line is clear. Sim and data only: `Towns.h`, `Towns.cpp`, `TownsData.cpp`, `data/defs/Rules/TownRules.json`,
`data/towns/modern_town_a.json` (the trial layout), `Tests/TownTests.cpp` (19 cases). Design: `docs/design/town-ai.md`.

The town brain plans every resident's hour and, for towns the player is not on (and the city's background crowd),
works out what the hour did with the colony's own RimWorld numbers. The trial town (31 people) feeds itself
indefinitely, keeps its meals and components up, trades its surplus, raises the alarm, refills its roles, takes
newcomers, rebuilds and grows. 600 people for 5 days run in about 0.15 s.

**Towns step 2 (same day): wired in.** `Sim::stampTown` builds a town on the map from its layout (stand-in walled
buildings with doors, beds and furniture, roads, wall, sown fields, paved square, roofs), makes a pawn for every
resident and claims every thing it built (`TownOwned`; colonists leave those alone). Each hour the pawns walk to what
the brain planned (bed, mess, field, post); raiders near the town raise the alarm and the guards fight; deaths and
colony attacks are reported back; newcomers walk in at the gate; the trader sells from the town's real stores. Towns
save and load in their own section (`Save.cpp`), only when a town exists. New `SimTowns.cpp`, `Tests/SimTownTests.cpp`
(5 cases). (Real jobs, world placement and the Debug scene came next, below.)
Rebuild costs in TownRules `presets` are stand-ins until the preset blueprints land.

**Towns steps 3 and 4 (same day).** Real jobs: the town's cooks, farmers, crafters, haulers and doctors are workers of
the colony's own job system (`TownWorker`), kept to their town; the brain sets each hour's schedule and work priority.
The stores are real goods in the warehouse, synced with the brain every hour; orders become bills on the town's
benches; fields are growing zones. Colonists skip everything inside a friendly town. World: 5 to 10 settlements are
towns (`Sim::townLayoutOf`), built when a caravan first arrives. Debug page: new **Town** scene (`-SimTown=`). Layouts
are defs now (`data/defs/TownLayouts/`). 10 `SimTownTests` cases; both test files' REQUIRE macros evaluated their
condition twice (stamping two towns), fixed. Unreal side: `SimSubsystem` reads `-SimTown=`, `DebugScenes.cpp` has the
scene (uecheck clean; needs the PC build to try it).
