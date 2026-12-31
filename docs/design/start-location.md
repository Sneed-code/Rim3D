# The start location (the home world and its start map)

sneed 2026-12-23: for now every new game starts at the same place. One tile from the shore, in the tropics, not a swamp;
Thalassa on the same supercontinent, on the ocean, fixed; big mountains to the south; the middle 500 x 500 m made by hand,
the rest of the kilometre by rules; pawns on foot stay inside a square sneed can resize.

**On the shore since 2026-12-26** (sneed: "maybe we should be by the shore.. adds more variety while still near mountains"). The start is
the coast tile 78,28 with the map plan `Homeshore`: sea and beach along the north, a river mouth, a rocky headland in the east, the ranges
in the south. What changed is in `HomeAtlas.json` alone (generator 5); generator 3 keeps its start 77,29 and `Homeland`.

## The world (`World::kHomeGenerator` = 5, `data/defs/WorldGen/Homeworld.json`)

Since 2026-12-25 every place, road and railway stop is set by hand: [home-atlas.md](home-atlas.md). Generator 3 is the same land with its towns by rule, for older saves.

One world whatever the game's seed: its own seed, size, continent and island ellipses, mountain chains and own towns are in
the def (columns and rows of the 120 x 60 grid). `World::homeTile()` and `World::cityTile()` answer -1 on other worlds.

| Place | Tile | Who |
| --- | --- | --- |
| Start | 78,28 since 2026-12-26 (77,29 in generator 3) | the player; tropical rainforest on the shore, flat, a river, never swamp |
| Thalassa | 75,27 since 2026-12-25 (84,27 in generator 3) | the Concord's city, on the coast |
| Saltreach | 73,26 (74,28) | FreeHold |
| Mossgate | 79,29 | ClanGentle |
| Gallows Cay | 79,22 | Pirate |
| Ashfen | 80,34 | ClanFierce |

The other places are in the atlas. Roads never cross the start tile. New game picks this world
unless "random world" is ticked under *Map size and world*; saves keep the world they were made on (`generator` is in the save).

## The start map (`data/defs/MapPlans/Homeshore.json`, `MapPlan.h`)

`MapPlan` is a map drawn in broad strokes: named ellipses (metres on a map 1000 m across, x east, y south) and the river's
way. The generator still makes the ground from its noise; an area only leans the noise, so its edge wanders like any other.
It is laid on any map size by scale. `map.plan()` is null on every other map.

| Kind | Does |
| --- | --- |
| Open | level meadow, a tree here and there, no marsh |
| Hills | a rocky hill with ore |
| Range | a mountain range |
| Lake | a lake |
| Jungle | no rock, thick jungle |
| Keep | as Open but no tree and nothing of the generator's (ruins, geysers, props). `walled`: hills round it stop as a rock wall |

Areas other work asks for by name (`map.plan()->area("lair")`, scaled to the map): `landing` (500,500), `lair` (345,350, 30 m
round, rock on three sides), `ship` (800,640, across the river), `oil` (560,705, 15 m round), `fields`, `north meadow`,
`south glade` (keeps the view to the mountains open), `beach glade` (the way to the sea).

- `shore`: the sea on one side, drawn for this place: `deg` which way it lies (-90 north), `away` from the map's middle to the mean shoreline, how
  far bays and coves shift it, the beach's width, `rockyShare`. The rest is the rules' coast ([coast-farms.md](coast-farms.md)): dunes, lagoon,
  reef. It goes with the map's size, all but the beach's width. Without it a coast comes from the world tile, as on every other map.
- A `Range` area on the shore stands in the sea as a headland; other rock there is worn down.
- `rollM`, `rollWideM`: soft soil hills to walk over, eased to nothing toward clearings, lakes and the river (`rollAt`).
- `greenTops`: soil, moss and grass on level rock tops (`greenTopAt`; looks only, through `TerrainDress`).
- `skyRocks`, `skyRockAt`: the floating rocks over the map ([sky-rocks.md](sky-rocks.md)): the biggest hangs over the south lake, and none hangs
  over the landing or a Keep area.
- `hillShare`, `mountainShare`, `marsh` stand in for the world tile's.
- `holds` on an area: the key of the place to explore that is built there (`story.long_mercy` on `ship`: the wreck of quest 2). With no room there it
  goes where it would on any map.
- What the land is seeded by comes from the tile, not the game (`simLandSeed`, `SiteSystem::placeOwn`), so ore, ruins, plants
  and the camp or vault on the map are the same in every game. People, animals, weather and events differ.

## The far land (`outlook` in the world def, `outerLandSettingsFor`)

On the home tile the neighbouring world tiles are drawn 3.5 km apart (`tileSpanM`), so the range to the south (peaks 2 to 3 km
high, 10 km off) stands in view and the sea runs to the horizon in the north. The atlas can change any of these numbers for its own start (`outlook` there). `worldReach` tiles are drawn each way; `elevationShare`,
`peakScale`, `ridgeM`, `rangeSolid` make peaks instead of a tableland; `strayTiles` bends coasts. The defaults leave every other
map's far land as it was.

If tiles are ever joined (`docs/design/joined-world.md` on branch qqbk8o), `tileSpanM` must equal the real tile width there. The view
is tuned for 3.5 km: at 1 km the same tiles would put the range 2 km away and three times as steep, so tune the outlook then.

## Frozen

Like the world, the plan is part of every save made on it: change a number and old saves no longer load. Nobody has one until the
first build with it reaches the PC. After that, copy the def under a new name and make a new generator number.

## Work square

`docs/design/areas.md`.

## Look at it

`./build/simrun --seed 42 --home --size 1000 --start Crashlanded --days 0 --png map.png`. Tests: `Tests/HomeWorldTests.cpp`, `Tests/AreasTests.cpp`.
