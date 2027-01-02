# Town AI: how townsfolk live (towns plan T0 to T9)

The "second colony brain" from the towns brief, as plain sim code: `Public/ColonySim/Towns.h`,
`Private/Towns.cpp` (people, work, defence, losses, growth), `Private/TownsData.cpp` (trade, save text, layout
reader). Numbers in `data/defs/Rules/TownRules.json`; everything about needs, timetable, skills, healing, prices and
goodwill is read from the defs the colony already uses (NeedRules, JoyRules, RecreationRules, BillRules,
HealthRules, TradeRules, FactionRules), so towns and the colony follow the same RimWorld numbers. Tests:
`Tests/TownTests.cpp`. The trial town's layout is the def `data/defs/TownLayouts/modern_town_a.json` (from the towns plan; `Def::json()` gives it to `stampTown`).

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

## On the map (towns step 2, `SimTowns.cpp`)

`Sim::stampTown(layout, faction, origin, seed, ...)` puts a town on the current map: the brain is made on first use,
plants are cleared, roads are laid as floors (`roadFloors`), the town wall goes round the edge with a gap at the
gate, every plot gets a stand-in building (walls of `wallStuff`, a door on its `facing` side, beds in rows up to
the preset's beds, the furniture in `furnish`), fields are sown in staggered plantings and the square is paved. The
rooms are roofed at once. Every built thing gets `TownOwned` and is claimed by the town; colonists' jobs skip
anything `TownOwned` (`JobSystem::avoiding`). Stand-in buildings give way to the preset blueprints when they land.

The town's people are a trade settlement's visitors (`TradeSystem::startSettlement`, held in place by
`townControl`), one pawn per resident, the trader pawn being the trader resident. This is the plan's fallback: the
brain works out the economy, and the pawns walk its plans. Each hour (`Sim::stepTowns`) a resident whose plan changed
is sent to it (everybody takes real jobs and chores, below; only on the alarm do they walk to posts and shelter). Every `hostileCheckSeconds`
the map reports deaths, attacks by the colony and hostiles near the town to the brain; on the alarm the guards (and
everyone, if the colony attacked) stop being visitors and fight round their post, the rest shelter. Newcomers walk
in at the gate. The trader's goods are the town's stores: what the colony buys or sells comes off or goes into them.

## Real jobs (towns step 3)

Residents whose role is in TownRules `roleWork` (cooks, farmers, crafters, haulers, doctors) get the colony's own job
system (`JobSystem::addWorker`, `TownWorker`): their pawns really sow and harvest the fields (each field is a growing
zone), cook at the stove, haul to the warehouse shelves, eat the town's meals and sleep in their own bed in their home.
The brain still plans their day: each hour the plan sets the pawn's schedule for that hour (Sleep, Joy or Work) and
puts the work type of its planned task (`taskWork`) at priority 1 over the role's usual priorities. A `TownWorker`
only takes jobs, food, beds and storage inside its town's rectangle; the colony's pawns skip everything inside any
town that isn't at war with them (`JobSystem::setTownAreas`, `townBlocks`), and items there are the town's.

The stores are real goods: when a town is stamped its start stock is put in the warehouse, and every hour the
brain's stores are set from what lies in the town, the brain works the hour out (the brain-run residents eat from
the stores, newcomers, rebuilds), the trade with the colony comes off or goes on, and the difference is put on or
taken off the map. Each recipe order becomes a bill on the town's bench (`townBills`: as many as the order is short).
On the alarm the workers leave their jobs and run for shelter; after the all-clear they go back to work.

## On the world and in the town scene (towns step 4)

`Sim::townLayoutOf(settlement)`: 5 to 10 of the world's settlements (TownRules `world`) are towns, picked by the world
seed among factions whose tech level has layouts, on flat or small-hill tiles, at least 4 tiles apart. When a caravan
first walks onto one, its map gets the town (`buildSettlement`, on the most open ground) instead of the old walled
base; a map too small for it gets the old base. The **Town** scene (command line only since 2026-12-29) starts the rainforest colony with the
trial town east of the landing (`-SimTown=modern_town_a`, `SimSettings::town`, faction `debugFaction`).

The clans', raiders' and Concord's settlements are towns too, planned by their style instead of a layout def:
[faction-towns.md](faction-towns.md).

## Saves

`saveText` / `loadText` (format `rim3d-towns`, version 1) hold every town, resident, site, crop planting, order,
store and the ownership list. Loading and running on gives exactly what the original would have. The game save
carries this text in its own `towns` section, written only when the map has a town; `TownOwned` is put back from the
ownership list on load.

## Still to do (later steps)

- A town's
  bills and growing zones are the colony's kinds, so they show in the colony's lists until the UI hides other
  factions' ones; the colony's "until you have" bills count goods in towns too. Unreal shows the stand-in
  buildings until the preset blueprints land. The world map doesn't mark towns yet.
- Storage space (stores have no cap yet, so a big farm town piles up rice to sell), spoilage, animals in the barn,
  power, prisoners, market day stalls, the leader's speeches.
- Rebuild costs in `presets` are stand-ins until the preset blueprints land; then they are each blueprint's totals.

## When the colony attacks a town

A town stamped on a settlement's own map gives the defenders' commander ([assault.md](assault.md)) its posts: both sides
of the gatehouse and every wall tower as the outer line, the town hall as the keep (`Sim::townHoldPoints`); the inner ring
is the commander's own. Its people are already the settlement's defenders. While the assault is on the commander places
everyone who has a post and `stepTowns` leaves them there; when it ends, the brain's plan takes over again. Deaths reach
the brain through its own check of the map.
An enemy's town goes about its day until it finds out: somebody of the colony within `sightMetres` (35) of its edge, a shot of
the colony's within twice that, one of its people hurt or a piece of it broken. Then everyone in it, workers too, is one of its
defenders, and only then does the assault begin (`Sim::townUnaware`). It doesn't stand down while the assault lasts. When the faction makes
peace the town downs arms at once (`TownBrain::reportPeace`), its workers go back to work and a styled town's guns fall silent.
Fighters know whose side a gun is on (`Rigged::side`): they shoot at the other side's working guns, never their own, and leave silent ones.

## A town you can watch (`TownLife.h`, `TownLife.cpp`)

sneed, 2026-12-24: "it just has to have the real-feel while im there and they act rationally". A full town has 60 people, its
smaller sizes 42, 26 and 14 (`people` in TownStyles, one number a size). Everybody has a job in the job system, the guards, the
trader and the leader too. Real work (sowing, cooking, benches, hauling, building) comes from the colony's own work givers;
the hours it leaves are filled with **chores** from `data/defs/Rules/TownLife.json`: 143 things somebody can be seen doing, each
a line with who, where (at one of these things, on a seat, before their own door, in a field, at a beast, at a guard post, with
another person), in which buildings, the motion, how long, which hours, how often and how many at once. A new thing to see is a
new line; its motion is a `Motions` def with `jobs: ["TownChore"]` and `acts`, all from recorded clips.

- A chore makes and uses up nothing. `tradeFirst` says how often somebody's own trade goes before the carrying and cleaning
  there always is; with something broken the builders look for that first (`buildersFirst`).
- Two who talk use the colony's pair talk: the other keeps at their chore until it is over.
- A town that dislikes the colony (goodwill below `wary.below`) without being at war sends a guard along with a visitor.
- Two at something together (`place: With`, `with`, `across`, `rounds`, sneed 2027-01-02): somebody of the town who is at one of the named
  chores is joined in it. Both first stand in their places face to face for `kTownTogetherSeconds`, then the motion for two begins for
  both at once. One of them gone or hit: both break off. Most of these chores carry five times the weight, for they need two to meet.
- A shot, a blast or a blow within `startledMetres` of the town (`Town::startledUntil`) ends every chore at once; until it has passed people
  only do what has `when: startled` (they hide, look out). Motion and things in the hand break off by the rule in `body-motion.md`.
- What is served over (`building.counter`: soup stand, bar, chest) keeps the cells on both its long sides free, in the streets (`TownGen.cpp`,
  `Kept`) and in rooms (`TownRooms.cpp`), so that one can stand behind it and one before it.
- `then`: the chore that follows at once by the same person (lift the basket, carry it, set it down); `load`: what is carried on the way.
- Nobody is in step with a neighbour: start and pace of a motion go by who it is (`MotionTrack::step`, `who`).
- The things: `tools/townlife/props.py` makes them from our own finished pieces, `pack.py` writes the folder `_townlife` and
  `assets/town_life_art.json`, `tools/townlife/film.py` shows motions on men and women with the game's own rules. Smoke: `townlife`.
- `hoursLater`: a people that lives by night (the Third Shift, 8 hours): its whole timetable, shifts and chores move.
- With nobody of the colony within `farMetres` a chore lasts four times as long, so fewer people think.
- Nothing of it is saved but the job: every pick is a pure function of the town, the person and the second.

## Repairs (`SimTownLife.cpp`)

Damage is mended by the town's builders with the colony's own repair job. What is gone (shot, burnt, taken down) is written
into `Town::lost` as it goes. Once a minute, when all is calm, `townRebuild` plans the lost pieces again, house by house and
walls first, as many at a time as there are builders (`sitesPerBuilder`, at most `sitesMost`), and only what the stores can pay
for. They are ordinary construction sites, so the goods are carried there and the build stages show. A piece only that people
can make (a palisade, a totem) costs by how much it stands (`hitPointsPerUnit` of the stuff it is made of, `workPerHitPoint`).
A town opens with the goods for a few walls of each kind it has standing (`spareWalls`, `townWallGoods`).
What the stores lack becomes the town's `needs`: the trader wants it, and once a day it is bought with `buyShare` of the silver.
A poor or half-empty town therefore mends slowly or not at all.

## While you are away

On a settlement's own map, an hour after the last of the colony has left and with nothing going on (no alarm, fire, raid, convoy,
shuttle), the town falls asleep: that map takes no steps, only its clock and weather go on, and it costs next to nothing. When
somebody is about to come (`Sim::makeOtherMap`) it wakes: the brain lives the missed hours (food, work, newcomers, deaths), the
builders' hours mend damage and put lost pieces back with goods from the stores or bought ones, the stores on the map are set to
the brain's, the wounded are healed, the dead buried, the fields at another age, and everybody stands where the hour has them.
Tests: `Tests/TownLifeTests.cpp`.
