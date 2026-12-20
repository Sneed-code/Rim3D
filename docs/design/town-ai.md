# Town AI: how townsfolk live (towns plan T0 to T9)

The "second colony brain" from the towns brief, as plain sim code: `Public/ColonySim/Towns.h`,
`Private/Towns.cpp` (people, work, defence, losses, growth), `Private/TownsData.cpp` (trade, save text, layout
reader). Numbers in `data/defs/Rules/TownRules.json`; everything about needs, timetable, skills, healing, prices and
goodwill is read from the defs the colony already uses (NeedRules, JoyRules, RecreationRules, BillRules,
HealthRules, TradeRules, FactionRules), so towns and the colony follow the same RimWorld numbers. Tests:
`Tests/TownTests.cpp`. The trial town's layout is in `data/towns/modern_town_a.json` (from the towns plan).

## How it is built

`TownBrain` holds every town as data: its sites (buildings and areas, from the layout), its residents, its stores
and its orders. It does not touch the thing registry. Each game hour it does two things for every town:

1. **Plan** every resident's hour: a `TownAssignment` says what (sleep, eat, relax, work at a task, a guard post,
   shelter, defend, fight a fire) and where (a site).
2. **Work out** what the hour did: food eaten, rest and recreation, crops grown, sown and harvested, harvest
   hauled, meals cooked, bench orders made, injuries tended and healed, buildings repaired and rebuilt.

While the player is on the town's map (`live`), step 2 is the real pawns' job: they carry out the plan with the
normal job system and report back (`addStock`, `takeStock`, `reportDeath`, `reportInjury`, `reportSiteDamage`,
`reportFire`, `reportHostiles`, `reportAttackByColony`). The brain still works out step 2 for **background**
residents (the city crowd), so hundreds of people cost almost nothing. A town the player is not on waits and
catches up hour by hour when the player comes back (T7). 600 people for 5 days take about 0.15 s.

Same seed, same town, same history: each town has its own `Rng` stream, and everything else is ordered.

## The phases

| Phase | What the brain does |
|---|---|
| T0 Ownership | The town owns its sites, beds, stores and fields. `claim(town, thing)` marks real things (Entity bits) as the town's; `colonyMayUse(thing)` is false for them, so the colony's lists can skip them. Residents sleep in the town's own beds (guards and the leader take the barracks and the hall first). |
| T1 Needs | Food falls by NeedRules (1.6 a day, slower when hungry), people eat the best food in the stores (meals before raw food, with NeedRules' meal factors) at the mess when under `seekBelow`, starve into malnutrition (0.48 a day) and die at 1. Rest falls 0.6 a day awake and comes back 1.5 a day in bed (0.8 of that on the ground). Recreation falls by JoyRules and is played at the rec hall or the square (a chess game's 0.36 an hour). Timetable: sleep 22:00 to 5:00, recreation 19:00 to 21:59, work the rest. Nobody queues to eat when the stores are empty: they keep working. |
| T2 Work | Each role has an ordered task list (TownRules `roles`); a resident does the first task with work, then helps anywhere (haul, harvest, repair). Sow and harvest use the plant's `sowWork`, `harvestWork`, `harvestYield` and `growDays` (crops grow 24 x growDays daylight hours, 6:00 to 19:00, as `Plants.cpp`); harvests lie on the field until haulers carry them in (`haulKgPerHour` by mass). Cooking and crafting run the real recipes (`workAmount`, ingredients by item or category and nutrition, products), at BillRules' skill speed, `workShare` of each hour. Doctors patch the injured (one medicine each, industrial first); a tended injury heals by HealthRules (`healPerSecond` of what is missing a real second, double asleep). Fires take the nearest `firefighters` people off their work. A running town starts with its fields sown in 8 plantings, the oldest ripe. |
| T3 Town orders | Per template (`orders`): "keep 40 simple meals" (cooks at the mess), "keep 10 components" (crafters at the workshop), "keep 300 steel" (no recipe: the trader buys it). Workers stop at the keep. An order short of ingredients raises `OrderShort` and its ingredients join the town's wants. |
| T4 Roles and shifts | Roles by `min`, then `share` of the rest, best skill first (the leader is the most social). Existing people keep their roles when they still fit; a dead leader or trader is replaced at once (`RoleChanged`). Guards alternate day shift (6:00 to 18:00) and night shift, sleep the 7 hours 16 hours after their shift starts, and fill posts in order: gatehouse (2), wall towers (1 each), the hall's guard room, then the wall patrol. The bell rings at 6:00, noon and 18:00 (`Bell`, only while live). |
| T5 Trade from real stock | `offers` is what is over the orders' keep and not wanted, at market value x 1.4 (TradeRules); `buyFromTown` moves the goods out of the stores and the silver in; `sellToTown` pays at 0.6 from the town's own silver, so a poor town buys little. `wants` lists order shortfalls, missing ingredients and rebuild materials. A hostile or ruined town does not trade. |
| T6 Defence | `reportHostiles` raises the alarm: every guard (both shifts) defends at a post, the gate first; the doctor goes to the clinic; everyone else shelters in the hall, a house or the barracks. `Town::alarm` is what shuts the gate. The alarm ends after `alarmClearHours` with no hostiles seen (`AllClear`). `reportAttackByColony` also turns the town hostile once (`TurnedHostile`, goodwill to FactionRules' hostile line). |
| T7 Away mode | Away towns wait; `setLive(town, true, now)` runs the missed hours first (two years at most). `catchUp` runs any number of hours. Background residents are always worked out by the brain. |
| T8 Losses | A newcomer every 2 to 3 days while beds are empty, the town is calm and has food (`ResidentArrived`; the map spawns a pawn for it). Everyone dead: `TownRuined`; ruins stay empty. |
| T9 Rebuild and grow | Destroyed buildings are rebuilt in `rebuildOrder` (the town hall first) once the materials are in the stores (`buildCost`, taken at the start) by `buildWork` of construction (`SiteRebuilt`). A town with every bed taken and its meals over their order for `growAfterFullDays` puts a new cottage on a yard plot (`TownGrew`). |

## Saves

`saveText` / `loadText` (format `rim3d-towns`, version 1) hold every town, resident, site, crop planting, order,
store and the ownership list. Loading and running on gives exactly what the original would have. The game save will
carry this text as its own section once the sim owns a `TownBrain` (towns step 2).

## Still to do (later steps)

- **Wiring into the Sim** (towns steps 2 to 4): the planner stamps a town on its map, makes a pawn for each
  resident and calls `claim` for every thing it builds; an adapter turns each `TownAssignment` into the existing
  jobs (the job system today runs only for colonists: it has to run for a faction's pawns too, the brief's
  "second colony brain") and feeds the reports back. Unreal shows nothing new until then.
- Storage space (stores have no cap yet, so a big farm town piles up rice to sell), spoilage, animals in the barn,
  power, prisoners, market day stalls, the leader's speeches.
- Rebuild costs in `presets` are stand-ins until the preset blueprints land; then they are each blueprint's totals.
