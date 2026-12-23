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
  follow the pilot's aim and trigger. While the pilot isn't shooting, the chin gun guards the ground under the ship by itself: it is
  the only one that can fire straight down. Range 220 m.
- It can't be lost: at nothing left it limps down, and won't take off under a quarter of its hull until it is mended.
  It mends slowly by itself to that quarter, or a tenth a bill at the dock.

## Orbit and another star

"To orbit" costs 900 fuel and takes the pilot, whoever is inside, and, if it still stands on the ground, whoever stands near, up to 20. From orbit it can land on any tile
(200 fuel) or run the Threshold drive: whoever is aboard is gone to another star and the ending is shown. Those left behind play on.
Nothing hurts whoever sits at the controls: the hull is round them.

## Drawn

- `UStarshipSubsystem` reads `data/ships/starship.json` (written by `tools/starship/export_models.py --join`): which model stands where,
  and which section it belongs to. While it is built only the finished sections stand, on the keel and frames; the frames go when the plating is on.
- The guns turn as the sim says, the engines burn by how it flies, the legs fold. From far off one light model stands for the whole ship.
- Piloting: the camera stands well behind it, the crosshair's point in the world is what the guns aim at, holding U goes to orbit.
- The Ship window shows the sections and what is missing, the tanks, the hull, the reactor's warm-up, and the buttons.
- Bent bridge panes are real glass (`ImperialArtGlassMaster`), marks are thin masked faces (`ImperialArtMarkMaster`). How fine the sheets are: `tools/starship/README.md`.
- Meshes: art step `starship-art`, from the kit folder `Rim3D_Codex\Starship` (`models/`, `tex/`).

## Inside

Ten rooms on three heights, 61 m from the ramp to the bridge, modelled by `tools/starship/rooms.py` in the ship's own frame: hold (a car fits),
reactor with the Threshold drive's three hoops round it, stairs up to the crew deck (cryo bay with 20 caskets, quarters for 12, galley,
medbay), steps up to the bridge with the ship's mind in its cage.

- It is ground to walk on, the way the cruiser's is (`ShipDeck.h`, `docs/design/imperial-ship.md` "Aboard"): a 96 m map of its own on a water
  tile nobody can visit, made the first time somebody goes in and kept from then on. `tools/starship/deck_plan.py` writes
  `data/ships/starship_deck.json` from the rooms: walls, furniture as measured, doors, lamps, and new `heights` (how high the deck lies along the ship).
- "Go aboard" in the Ship window: a colonist beside the standing ship goes up the ramp; "Down the ramp" puts them at its foot, wherever the
  ship then is. In the air and in orbit nobody gets out. Whoever is inside at the jump goes with it.
- `UImperialDeckSubsystem` draws it. The caskets, berths, galley and medbay are scenery so far: nobody sleeps, eats or is treated there.
- The windows don't show where the ship really is.

## Not done

- Nothing of the Unreal side has been compiled or seen in the game.
- Raiders don't shoot at it yet, its guns can't be shot off, and its landing legs aren't solid.
- How the story reaches it (who comes, what is said) is the story's.
