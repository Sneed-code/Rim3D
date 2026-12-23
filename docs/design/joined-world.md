# One connected world (trial)

sneed, 2026-12-23: "the world is all connected, the tile is just the rule-box for my colony". A game made with
`world.joined` has every tile in one frame. You walk over a tile's edge and carry on; there is no loading. Off by default: all
other games are as before. Code: `JoinedWorld.{h,cpp}`, `JoinedGround.cpp`; numbers: `Rules/JoinedWorldRules.json`.
**The sim half works and is measured. The Unreal half is not written.**

## How it works

- **One land.** The colony's `OuterLand` (what the horizon draws, to 3 km) is the land rule. A neighbour's map is cut out of it:
  same ground, rock, water and trees. So what you saw from afar is what you stand on.
- **A tile is a place, not a level.** `Sim::tilePlace` gives a tile's corner in metres from the colony's. Pitch = `tileMetres`
  (`WorldTravelRules`, 1000 until that file is merged), or the home map's width if that is more. The detailed map in it is `mapSize`
  a side; if that is smaller than the tile, plain walkable land lies between.
- **Made ahead.** When somebody of the player's comes within `prepareM` (250 m, or 8 s of their own speed if more), the map is made on
  another core. It joins at `joinM` (100 m) whatever happens, so a replay gives the same game on any PC; if it isn't ready
  the game waits for it.
- **Crossing.** 2 m inside the next map the pawn goes over to it, keeping place, speed, stance, orders and the player's hand.
  Event `TileCrossed` carries the old and new entity. The colony keeps the pawn's slot (`AwayPawn`), so coming back is the same person.
- **Sleep.** With nobody within 300 m a tile is packed into its save on another core and leaves the step. It wakes as it
  was, plus up to 15 days of growing. Towns do not reset.
- **The colony never slows down.** It runs every step at full rate wherever the player is. See "Lower rate" below.
- **Raids and events** stay on the home tile. Never two events at once is the quest thread's rule.

## What it costs (cloud machine, 4 cores; 30 colonists, 300 animals, 1 km tiles)

The budget is 33 ms a step at normal speed, 11 ms at 3x.

| | step avg | p99 | memory | save |
|---|---|---|---|---|
| colony alone | 1.6 to 2.1 ms | 5.3 | 200 MB | 11.7 MB in 70 ms |
| + 1 live tile | 2.2 to 2.5 | 4.1 | 360 MB | 34 MB in 200 ms |
| + 2 | 2.3 to 3.4 | 5.9 | 510 MB | 45 MB in 290 ms |
| + 4 | 4.3 | 7.0 | 805 MB | 52 MB in 330 ms |
| + 7 | 5.6 | 9.6 | 1240 MB | 74 MB in 540 ms |
| + 4, and a battle of 100 a side in a town, one after the other | 7.8 | 14.7 | | |
| the same, the battle on its own core | 5.1 | 9.0 | | |

Timings swing by about 30 % from run to run. A few single steps were longer: 27 ms with two tiles, 86 ms with six, not traced yet.

In play one to three tiles are live (three at a corner). Each costs about 0.6 ms, 150 MB and up to 11 MB of save.
Crossing took 1 to 2 ms and the pawn's largest move between two steps was 0.28 m. Making a 1 km map takes 3 to 5 s on another core; at
250 m ahead a walker needs over a minute to get there. (The trial runs about 15 times faster than play, so there it waited
once for 1.1 s. A vehicle over 30 m/s or a train needs `prepareSeconds` raised to match.)
A 500 m map is about a quarter of that: made in 1.0 to 1.6 s, 60 to 70 MB, 3 MB of save. Its step costs hardly less, since the cost is people and animals.

Ground against the far view: mean 4 cm, 3.4 % of cells off by more than 5 cm (rock faces, where the grid is square), trees 99 % the same.

## Lower rate for what you don't see

sneed's idea was numbers at a lower rate. For **the colony** that is not needed: at full rate it is 1 to 2 ms of 33, and it gives the
same food, work and health because it is the same calculation (test: six hours beside a live tile, every colonist the same to the last digit).
A rougher colony would need every system written twice and would drift. For **everything else** it holds: a tile nobody
is near costs nothing and catches up on waking; far towns are numbers in the world (`Trade`, `World`).

## The cheaper way

Most tiles are jungle with nothing in them, and people can already walk on the land the horizon draws. So make a full map only
where there is a place (town, ruin, quest, camp, cleared land) and leave the rest as walkable land: same ground, same trees, no map
to make, keep or save. What is lost there: wild animals, felling, digging and building, until a map is made on the spot.
**Recommended for the first Unreal version**, since it also means far fewer picture swaps. The full version is affordable
in the sim, so this is a choice and not a must. In between: `mapSize` 500 in 1 km tiles, a quarter of the memory and save.

## Saves

A tile you have visited costs up to 11 MB, nearly all of it plants (five numbers a plant). "Seed plus changes" is not there yet. Next step:
save only plants that differ from the seed's own, and drop a tile where nobody built, killed or left anything.
The land rule's version must be stored in the save before the rule is next changed, or an old save's far land shifts.

## What Unreal still needs

1. `USimSubsystem::SimToWorld` is the one place where a tile's offset goes in (273 callers use it). Give each viewed map its `tilePlace`.
2. Today changing the viewed map bumps `SimGeneration` and about 60 subsystems rebuild: a hitch. Build the next tile's picture in the
   background, keep the old one up, then swap; the ground is the same, so the swap doesn't show.
3. On `TileCrossed` keep the same actor and camera and only change its entity.
4. Keep the colony's picture in memory: going home is then a short fade, and its buildings show from the neighbour.
5. Far fast travel: a fade as long as making or waking that tile takes.

This is where the risk is. Frame rate and hitches can only be measured on the PC.

## Limits of the trial

- Fights and chasers stop at the line: nobody shoots or follows across it. Next in the sim.
- Riders, vehicles, trains and people carrying someone don't cross yet.
- Someone *sent* past the edge walks straight and feels round small things; behind a cliff they can end up stuck. Under the
  player's own hand this doesn't matter. Orders across tiles need a route by tile, then a path in each.
- Thalassa is left out: its flat ground needs a blended rim to meet the land. It also needs about 7 tiles at 1 km.
- `outlook.tileSpanM` (3500, the distance the horizon gives a tile) must equal `tileMetres`, or far mountains sit elsewhere than
  their tile. `OuterLand` reaches 3 tiles and must follow the player for longer walks.
- The world map draws rows as hexes, half a tile offset; neighbours are a square grid. The picture must become square.
- In the trial a colonist sent home on another seed (7) got stuck this way on a rock at the line.
- 500 m tiles need a 500 m home map, or a home that covers four tiles.

## Try it

`./build/simrun --joined-walk --png joined.png` (the walk, about 30 s), `--joined` (all the costs, about 2 minutes), tests in `JoinedWorldTests.cpp`.
