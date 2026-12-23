# Developer travel

sneed, 2026-12-22: "theres a dev mode for instant travel to any tile so i can inspect towns, cities and have invincibility,
no flag for hostiles etc". A testing tool, ours. It sits next to god mode ([god-mode.md](god-mode.md)) and doesn't need it on.

## For the player

F10, Developer options:

- **Can't be hurt: on / off.** The main character takes no wound, sickness, blood loss or hunger damage and can't be
  downed or killed, on every map. Turning it on heals it. Everybody else is hurt as ever. Blows still push and stagger.
- **Nobody turns hostile: on / off.** No raids or attacks, raiders already here stop and leave, turrets and angry animals
  let go of people, and enemy towns receive you as neutral ones do. Goodwill isn't changed: off, everybody is what they were.
- **Travel anywhere**: Go home, pick a tile on the world map, or a list of all towns (nearest first, whose they are).

- **Fly anywhere** (F4): the camera flies free, through everything ([fly-mode.md](fly-mode.md)). Travelling while flying flies on
  over the new place.

The world map has **Go there now (developer)** for the picked tile and **Go home now (developer)**. The console has
`Sim.GoTo TILE` (-1 home). You arrive in third person in the middle of the town, or of the map where there is none, and at
home where you left.

## In the sim

- `GodModeCommand`, actions `SafeOn`, `SafeOff`, `PeaceOn`, `PeaceOff`, `Travel`. Travel's tile is text in `recipe`, so the
  saved form of commands didn't change. They are the colony sim's, whichever map is viewed. State: `Sim::devOptions()`.
- `Private/DevTravel.cpp`: `devTravel` makes the tile's map as a caravan's visit does (`makeOtherMap`), moves the protagonist
  over (the colony keeps its `AwayPawn` place) and gives the player control of it. Only the main character goes. Refused, with
  the reason in words: no world, no such tile, water or ground nobody can visit, there already, dead, on the road, carrying
  somebody, in a machine that is in the air.
- **Maps made only by this travel are dropped** `DevOptions::kDropSteps` (300) steps after leaving, so that looking at twenty
  towns doesn't leave twenty towns running and saved. Kept if a colonist, a caravan, a pod, a shuttle trip or a machine of
  the colony is there or on its way. The same tile gives the same map again, but changes made there are gone. **Anything
  new that needs another map to stay (a quest's place) must be added to `Sim::dropDevMaps`.**
- Weapons god mode gave go along and are still taken back when it goes off.
- "Can't be hurt" is `Health::setSafe` (a test of the pawn, asked where wounds, sickness and death come in). "Nobody turns
  hostile" is `setPeace` on Fighters, Defense, Raids, Animals, Trade and Narrator. New ways to hurt or attack must ask them.
- Saved in the `godMode` section, version 2; older saves load with everything off. In the state hash only while in use.

## In Unreal

`ColonyHudDevTravel.cpp` (menu page and world map button), `USimSubsystem::DevTravel` (submits, runs one step, the view follows
the protagonist). If the viewed map is dropped, the view goes home. Smoke test `devtravel`.

## What there is to see

The bases that settlement maps make: about 35 m across, 8 to 12 people. Bigger towns come with the town AI branch
(ce4ogk). One coastal town is **Thalassa**: its map is the city district of `city-district-rules.md` ("On a tile's map"), 384 m of
streets with 60 people, and the travel lands on the square.

Tests: `Tests/DevTravelTests.cpp`.
