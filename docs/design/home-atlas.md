# The home world, set by hand

sneed 2026-12-25: one believable world whose towns, roads, highways and railways each have a set place, with the preset start in the tropics.
The land is still `WorldGen/Homeworld` ([start-location.md](start-location.md)); everything people built on it is `WorldGen/HomeAtlas.json`.

## The atlas (`data/defs/WorldGen/HomeAtlas.json`, `World::kHomeGenerator` = 5)

| Key | Holds |
| --- | --- |
| `places` | 123 places: name, faction, `kind` (Camp, Village, Town, City), column `x`, row `y`; `city` marks Thalassa, `hidden` one no road goes to |
| `routes` | the named roads, best first: `kind` and the places or `x,y` tiles they go `through`; between those the cheapest way over land |
| `rail` | the stops in order from the city, the port, and `sides`: where the line goes over the side between two tiles when the rule won't do (0 its west or north end); 0.68 leaves Crown Centre its corner tower |
| `start`, `plan` | the start tile (78,28) and its map plan (`MapPlans/Homeshore`) |
| `sea`, `land` | what the atlas changes of the planet: tiles put under water (78,27 and 78,26, so the start has open sea to the north), and tiles with a height or river of their own |
| `reserved` | tiles kept empty for later: `World::reservedTile("lizard village")` is 76,30. No place, road or railway comes there |
| `joinBy` | the road everybody else gets to the nearest road: City Asphalt, Town Stone, Village and Camp Dirt |
| `landmarks` | names of seas, ranges, countries, lakes and passes with their size; looks only |

- **Rules it follows**: big towns on coasts, rivers and crossings; highways join the big towns, paved roads the regions, tracks the camps; each people lives in one stretch of
  land; ranges part them. The start (78,28), 77,28 beside it and 76,30 stay wild: the Coast Highway and the railway pass one row south of the start (76,29 77,29 78,29).
- A race's FIRST place in the list is its one full town. How big a visited town is follows `kind` (`townPlanFor`, `townLayoutOf`).
- **FROZEN once a save exists on it.** To change a place later: copy both the def and the generator number. That is why the first home world (generator 3, towns by rule)
  is still there for games saved on it, as `kFirstHomeGenerator`. "Random world" (generator 4) is unchanged.
- A new faction goes in here by hand (and last in `Factions.json`, for the worlds by rule).

## Highways (`Highway.h`, `Rules/HighwayRules.json`)

- The best kind of road, `RoadKind::Highway`. On a tile's map it is planned as the railway is (`railLineAcross` in `Railway.cpp`): curves of 110 m, 5 % steep, 6 % where hills ask for it (`railway.md` "Slopes"), banks 1 in 2.5, bridges
  1.5 m over the water, rock cut away. It is laid as a road of the kind `Highway` (`Roads.json`): 14 m, four lanes, lines, no kerbs, so Unreal draws it and lanes are data.
- Two sides: right through. A third side ends on it as a junction. One side: it ends at the town. A town (map at least 512 m) stands beside it with a paved road in; on open land the map's
  small roads meet at it. It crosses the railway on the level.
- `Map::onHighway` marks its ground, so ruins, hives and towns keep off it. `Sim::highway()` is the line itself, for traffic.
- **Thalassa stands at 75,27**, three tiles from the start 78,28 (sneed 2026-12-25: the capital nearish). Its districts take the tiles round it (`districts` in `Rules/CityRules.json`): 76,27 74,28 75,28
  76,28 75,29 73,28 74,29 73,29. No place goes there. The city's own streets carry the Coast Highway through 74,28 75,28 76,28; it ends at their outer edge, at `WorldSite::roadCross`.
  77,28 between the city and the start is the volcano, Mount Pyrrha (`reserved` "volcano", [volcano.md](volcano.md)). Sestos has the old harbour at 84,27.

- Where a highway meets the railway its paving lies level with the rails, however steep the way to them; between, it may cross water higher than the bridge needs.
- A bridge's deck lies at its line's own height, level with both banks (`Map::setDeck`; before, it stood 0.75 m proud).
- Over a side between two tiles the railway leaves at the end that gives both the wider bend (`railBend`), so it no longer loops round a small map to turn.

## On the map (`WorldMapMarks.h`, `Rules/WorldMapRules.json`)

`worldMapMarks` lays out what is drawn over the painted planet: whose land each tile is (each town spreads over the land by its size, ranges stop it), borders, roads as smooth
lines by kind, a marker by size in the faction's colour, plates with road names. `WorldMapRoom` finds room for names, big places first. The world screen and
`simrun --world map.png` use the same data. Names over a simrun picture: `python3 tools/world_map_picture.py map.png out.png --crop 47 6 103 46 --legend`.

## Not done

Traffic of its own on the highways (only goods wagons and trucks of the economy), crash barriers, road signs and petrol stops as models, driving on from tile to tile outside the connected world
([joined-world.md](joined-world.md)).
