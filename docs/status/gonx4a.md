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
(5 cases). Still to come: real jobs for faction pawns (they go where the work is; the stores move by the brain's
numbers), placing towns by world seed, a Debug scene, Unreal showing it. Nothing calls `stampTown` in the game yet.
Rebuild costs in TownRules `presets` are stand-ins until the preset blueprints land.
