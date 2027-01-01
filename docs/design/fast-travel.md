# Fast travel and real-time caravans

sneed, 2026-12-23: world tiles are 1 km for now (500 m or 1 km is decided after playing). Fast travel works out of combat; the
base is the first point (the character's bed, else the middle of the home area that isn't blocked); a town or other place
unlocks when you visit it and stays unlocked even if you destroy it. Caravans you send go in real time. Later: riding a train
or driving a road all the way.

sneed, 2027-01-01: "to get fast travel to Thalassa you gotta get there manually first. or any other place"; "fast travel is the train
station at Thalassa and other landmarks"; towns and special locations too; first is your base.

## Fast travel

- **Who goes:** the player's main character, and their party ([party.md](party.md)).
- **How long:** at once, no time passes (the coordinator's reading; sneed may change it).
- **Points** (`TravelPoint`, `Sim::fastTravel()`): 0 is the colony, always there. Every other one is a named place, and opens when the
  character itself gets there, on foot, mounted, driving or by train. Never removed; the name is kept with it.

| Kind | What | Opens | One arrives |
|---|---|---|---|
| `Landmark` | the city's station, squares and great buildings: `data/defs/Rules/CityLandmarks.json`, 16 in the ten districts | within `reachMetres` (20 m) of its ground | on clear ground before its front, off the road, clear of the trains |
| `Town` | every other settlement | among its houses, not at the edge of its land | its square; an enemy's or a razed one: where you first came in |
| `Site` | a place to explore, once you have been inside; the insect lair's hole | | outside its way in |
| `Place` | only in old saves: bare land is no point any more, so that walking over the joined world doesn't fill the list | never | where you first stood |

- The city as a whole is no point, each district has its own landmarks. Flying over a place (15 m up or more) opens nothing. A ship's inside is no point: the
  ship moves. A caravan that goes without the character opens nothing.
- **Landmarks** (`CityLandmarks.cpp`, `CityGround::landmarks`): a row names a scene and a `venue` or `plot` of its file, or `square`. A new one is one row. Never
  rename an `id`, saves hold it. `FastTravelTests` stamps all ten districts and checks every one of them.
- **The colony:** beside the character's own bed, in the same room, on the bed's floor; without a bed the free cell nearest the middle of the Home area.
- **The party** arrives round the character on clear cells one can walk to from it (`freeSpotsRound`): on one map at once (`gatherParty`), on another a step later, as through a door (`SimParty.cpp`).
- **A warning first:** `Sim::fastTravelWarning(point)` may return a text; the Travel panel shows it with "Go anyway" and "Stay". Main quest
  chapter seven uses it: going to Thalassa with somebody of the party ([story.md](story.md) "In the city"). The command itself doesn't ask: the panel does.
- **Refused**, with the reason in words: an alert enemy within 60 m or aiming at you; within 10 real seconds of your last blow,
  shot or wound; downed, burning, in a mental break; on the road in a caravan; carrying somebody; in a machine in the air.
  An enemy far off on the same map doesn't stop you, so you can go home to a colony that is under attack, and leave one.
- A mount or parked vehicle is left where it stands.
- A map fast travel goes to is kept from then on, also one that developer travel made and would have dropped.

Command `TravelToPointCommand{point}` (the colony sim's, whichever map is viewed). Event `TravelPointFound`. Save section
`fastTravel` (2: landmarks, 3: the way home); older saves start with only the colony. In the state hash once a place has been found. Code:
`FastTravel.h/.cpp`; moving between maps is dev travel's `walkAcross` ([dev-travel.md](dev-travel.md)), which finds the
character and gets it off its mount with the same code. The old `FastTravelCommand` ([skip-travel.md](skip-travel.md)) is
something else: a walk on one map with the time it takes; nothing on screen uses it.

On screen: the world map's Travel part starts with **Fast travel**: Home base, In the city, Towns, Special places; those of the picked tile are lit.
Unlocked tiles have a small jade dot. Finding a place gives a notice. Smoke test: `devtravel` (phases `fasthome`, `fastback`, `cityhome`, `landmark`).

## The way home

A quest with a step `Return` ends with it (sneed 2027-01-01: "it fades cutscene and you fast travel back to base (it takes back dead or injured
pawns)"). Five seconds to hear Tamsin out, then the picture goes black; in the dark everybody of the colony on the main character's map and at the
quest's places is moved: on their feet, down or dead, with own animals and prisoners. The main character arrives where fast travel would put them, the
others around, the hurt laid down beside. A line says who walked, who was carried and who is dead; then it is light again and the quest is done.
That is more than the player's party ([party.md](party.md)): those told to wait, and those who
never joined, come too, so it keeps its own list. Riders get off first. Own animals come along, machines stay where they are.

`FastTravelState::way` (saved), `Sim::homeReturn()`, `FastTravelRules::darkAt(step)`, event `QuestReturn` ("begins", "home", "over"); lengths in
`WorldTravelRules` (`return...Seconds`). Drawn by `UHomeReturnSubsystem`. Smoke `temple`, phase `temple_home` (dev order `come_home`).

## Real time

A caravan's times are RimWorld's per tile (4412 ticks at full load on easy ground). With 1 km tiles that is 212 real seconds,
4.7 m/s, which is a person's own pace in our game (4.6 m/s), so RimWorld's number is already the real walk; up to twice as
fast unloaded or on a road, slower in jungle and hills. Two things now hold it to that:

- **The day's length doesn't change it.** Caravans run on the calendar, so a 2 hour day used to make them 2.5 times slower in real
  time. `CaravanSystem::realTimeRate` makes up for it. They still camp from 22:00 to 6:00.
- **The tile's width sets it.** `tileMetres` in `data/defs/Rules/WorldTravelRules.json` (1000). Set 500 and every caravan, pod and
  shuttle trip takes half as long. It doesn't change how big the maps are.

The trip window says how long the way is on the game's clock and in minutes of play.

## Room for later: trains and driving

- The stations of other towns can be landmarks of their own the same way: today a town has one point, its square.
- A ride takes a caravan-like trip over `World` routes at the vehicle's speed: use `worldTileScale` and `stepSeconds`' road lookup
  for its time, so it stays true to the tile's width.
- Driving off the map's edge onto the next tile's: [outland.md](outland.md) step 3 has the trip for flying machines.

Tests: `Tests/FastTravelTests.cpp`.
