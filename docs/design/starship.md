# The starship: the colony's own ship

sneed, 2026-12-23: one pre-made ship, not RimWorld's bit-by-bit one; very expensive, a whole industry's work; the colony
flies it and fights with it; reaching orbit and then running the drive to another star can be the end of the game, but
it doesn't just end the game. Every number here is **ours** unless it says RimWorld.

Code: `ColonySim/Starship.h`, `Private/Starship.cpp` (building, warm-up, fuel), `Private/StarshipFlight.cpp` (landing
room, guns, orbit, jump). It is an aircraft (`Aircraft.h`) with a gun battery (`ShipGuns.h`, from the imperial cruiser)
and travels by `ShuttleTrips.cpp`. Tests: `Tests/StarshipTests.cpp`. Art: `tools/starship/` (README there).

## Size and look

70 x 28 x 16 m, three decks, one bridge window band at the front, six landing legs, a ramp at the back the vehicles drive
up. Patched plate over a dark frame, the colony's own work: no smooth yacht and nothing of the Concord's.

## Building it

A dock (`StarshipDockSlab`, together at least 72 x 30 m of floor, either way round) and a crane (`StarshipCrane`) beside it.
The ready-made blueprint `data/blueprints/StarshipDock.json` places both. The ship is built by bills at the crane, one
section after another; each section shows on the dock when it is done.

| Section | Loads | One load | Whose work | After |
|---|---|---|---|---|
| keel and frame | 20 | 225 steel, 20 plasteel, 2 component | smiths | |
| reactor | 4 | 4 fuel rods, 150 steel, 75 plasteel, 3 advanced component | uranium | frame |
| engines | 6 | 1 turbopump, 150 steel, 50 plasteel, 10 heat tiles | machinists | frame |
| hull plating and guns | 30 | 6 hull plates, 8 heat tiles, 2 component | smelters, stone | reactor, engines |
| decks and cryo bay | 10 | 10 cryo fluid, 150 steel, 10 synthread, 4 component, 1 advanced | chemists, tailors | plating |
| bridge and ship's mind | 1 | 1 Sleeper shard, 3 old star charts, 70 gold, 6 advanced | explorers | plating |
| Threshold drive | 3 | 3 Threshold coils, 75 plasteel, 3 advanced | voidstone | plating |

Altogether about 17,000 steel and over 4,000 plasteel. The shard is the AI core. Star charts lie in ancient places and
now and then with exotic traders; a coil is voidstone wound with gold. Research: the six old ship projects and
`ThresholdDrive` (6000). Every finished section draws a raid bigger by its `attack` in `StarshipRules.json`.

RimWorld's six ship parts are out of the build menu. Their defs, `Ship.h` and the way it ended stay for old saves.

## Warming up

The seventh section makes it a ship, but the reactor is cold. "Start the reactor" begins RimWorld's 15 days and its raids
(`ShipRules.json`); 12 hours before the end comes the last siege, twice a wave's size. Then it flies.

## Flying

- Get on at the ramp and fly by hand as with the other machines. It is slow and heavy. In the air it burns 1 chemfuel a
  second of play, 5 a tile across the world; the tank holds 3000 and is filled at the dock (300 a bill).
- It lands only where 70 x 28 m is free of buildings, trees, water and steep ground.
- Seven guns. Four take on whoever attacks the colony by themselves (`FireAtWill`, `HoldFire`); roof, chin and missiles
  follow the pilot's aim and trigger. Range 220 m.
- It can't be lost: at nothing left it limps down, and won't take off under a quarter of its hull until it is mended.
  It mends slowly by itself to that quarter, or a tenth a bill at the dock.

## Orbit and another star

"To orbit" costs 900 fuel and takes the crew and whoever stands near, up to 20. From orbit it can land on any tile
(200 fuel) or run the Threshold drive: whoever is aboard is gone to another star and the ending is shown. Those left behind play on.

## Not done

- Raiders don't shoot at it yet, and its guns can't be shot off.
- Unreal side: the dock's stages, the ship's guns and flames, the ship window and keys, the ending screen for the jump.
- The inside, to walk. How the story reaches it (who comes, what is said) is the story's.
