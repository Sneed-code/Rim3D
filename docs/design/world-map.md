# World map

New games start on one fixed world, the home world (generator 3): `docs/design/start-location.md`. What follows is how random worlds are made.

The planet the colony sits on: a grid of tiles with biome, climate, hills, rivers, roads and faction settlements, and the choice of a start tile. Sim only (`World.h`, `World.cpp`, defs in `data/defs/WorldGen/`, tests `WorldTests`). Caravans, other maps, quests and the Unreal screen come later.

## Shape

- **A wrapping grid, not RimWorld's icosphere.** `width` by `height` tiles (default 120 by 60 = 7,200); east wraps to west, the top and bottom rows are the poles, a tile has 8 neighbours (`World::neighbour`, directions N, NE, E, SE, S, SW, W, NW). A grid is simple to save, draw, path over and test; the cost is that tiles near the poles are really smaller, which does not matter for a game that walks caravans abstractly.
- **Made, not stored.** `World::generate(defs, seed, width, height)` is a pure function of the seed, the size and the defs. The generator uses only floats `+ - * /` and `sqrt` (no pow, exp or trig), so the world is identical on Linux and Windows. A save needs only the seed, size and start tile; `World::hash()` fingerprints all of it for tests.
- **Owned by `Sim` when the settings ask for it (W2).** `SimSettings::world` (`enabled`, `seed`, `width`, `height`, `startTile`) is off by default, and then nothing changes: the map comes from the sim's seed in the temperate forest. On, the sim makes the world before its map (see "The game on a world" below). It never changes in play, so it is made again when a save loads.

## What a tile has (`WorldTile`)

Elevation (m, negative under water), yearly mean temperature (°C), rainfall (mm a year), biome (index into `World::biomeNames()`, which is every `Biomes` def; `kNoBiome` for open water), hilliness (Flat, SmallHills, LargeHills, Mountainous, Impassable), river size and the direction it flows to, best road on its edges, water flag, settlement index.

## How it is made (all numbers in `WorldGen/Planet`, all ours; code in `Planet.cpp`)

Since 2026-12-22 (sneed: a planet that makes physical sense). Everything works on the hexagons the player sees: six neighbours, noise as wide as it is high. About 30 ms.

1. **Plates.** `plates.count` plates of like size drift in random directions; half carry a continent, the ones near the equator a little sooner. Their edges are bent by noise. Where two continents meet: a wide high range with a plateau. Where sea floor dives under a continent: a chain just in from the coast and a trench off it. Two sea floors: an arc of volcanic islands. Continents parting: a rift valley with raised shoulders. Noise along each chain makes peaks, saddles and passes. Low worn-down ranges lie inside the continents.
2. **Islands.** Besides the arcs: `islands.hotSpots` chains of volcanic islands (each older one lower), and warm shallow seas broken into archipelagos.
3. **Sea level** leaves `landFraction` (40%) as land. `tropicLift` puts a little more of it in the tropics.
4. **Erosion.** `erosion.rounds` times: water finds its way down from every tile (hollows are filled up to their lowest way out, so all water reaches the sea) and cuts deeper where more of it runs. The deepest hollows become lakes, each with an outlet.
5. **Temperature.** `equator - poleDrop * |lat|^1.5`, minus 6.5 °C per km of height, plus some noise. `tropicsExtraTiles` (4) widens the hot belt that many tiles each way.
6. **Wind and rain.** Trade winds blow from the east in the tropics, westerlies beyond them, polar winds from the east. Air takes up water over the sea (warm air more), drops it over land, most where the ground rises, and has little left behind a range: rain shadows. Warm forest gives most of its rain back to the air, so jungle reaches inland. The equator and the mid latitudes rain more, the belt between them less. The edges of these belts wander north and south round the planet (`wind.beltWander`), the winds blow at a slant (`wind.slant`) and mix with the next row (`wind.stir`), so no climate ends along a straight line.
7. **Rivers.** What the sun does not dry up runs off; a tile's river is how much passes through it. Rivers never shrink downstream and all end in the sea.
8. **Hills** from the chains, how steep the ground is, height and a little noise, cut at the `quantiles`. A river of size River or more keeps its valley passable.
9. **Biome:** `biomeRules` as before. Swamps lie on flat low ground, along big rivers and at the coast: for each swampy rule the wettest `swampiness.minRuleShare` of the land that fits it.
10. **Settlements:** 3 per 100 land tiles, 3 apart, but the best places go first, with chance: by rivers and coasts, on level ground, neither frozen nor parched (`settlements.sites`). Factions and names as before.
11. **Roads** as before, but only across hexagon sides, as the map draws them.

Over 40 seeds: 24% of the land is rainforest or tropical swamp (13 to 36%; the old worlds had 8%), 20% desert, 28% shrubland, 17% temperate, 11% cold.

**Old games keep their planet.** `World::generate` takes a generator: `kNoiseGenerator` (1, the worlds before this, `WorldGen/Default`, frozen: never change those numbers) or `kPlanetGenerator` (2). `SimSettings::world.generator` is saved (section `world` 3) and written in replays; a save or replay without it is 1. `PlanetTests` loads a real save from the day before. **Any change to `Planet.cpp` or to the Planet numbers changes every planet, so saves made with it stop loading**: once players' saves on it matter, add generator 3 instead.

## What a tile gives its map

`siteFor(tile)` (`WorldSite`) hands the local map the tile's biome, hilliness, temperature, rainfall, height, roads by side, and since 2026-12-22:

- `riverEdges`, `riverCross`, `riverFlowsTo`: which rivers cross which sides, how big, and where along the side. Both tiles beside an edge get the same river at the same place. `Map::carveWorldRiver` lays it: in over its sides, tributaries joining the main stream, out over the side it leaves by, bowed off the middle where a colony lands, with fords; a river that starts on the tile rises from a spring. A creek is about 5 m wide, a huge river about 50 m, on a 1 km map. **A tile without a river has none on its map** (old worlds: every map got one or two).
- `waterEdges`: which neighbours are sea or lake, for the coast.

Directions: north on the world map is y 0 on the local map, as for roads and the land past the edge (`OuterLand`).

## Choosing a start tile

`canStartAt(tile)`: land, a biome, not impassable (`startTile.maxHilliness`), no settlement, and no settlement on any of the six hexagon neighbours (`hexNeighbour`: the sides the map draws, pointy-top, odd rows half a unit right; 2026-11-25, sneed: 2 tiles away is fine, `nearSettlement` names the one that is too close). `chooseStartTile(tile)` sets it; `suggestStartTile(StartCriteria)` picks one (by seed) that is a given biome, in a temperature range, beside a river or a road (-1 when none). `siteFor(tile)` gives the map generator (S8) what it needs: biome name, hilliness, river size, road, temperature, rainfall, elevation and a `mapSeed` made from the world seed and the tile, so a tile always makes the same 1 km map.

## The game on a world (W2)

- **Start tile.** `world.startTile` names the colony's tile. Left at -1, the sim picks one when it is made: `suggestStartTile` (on land with a settlement to walk to, where there is any) with the scenario's `biome` (Crashlanded: temperate forest; no scenario: temperate forest), else any tile a colony can start on, by the world seed. The picked tile is written back into `settings().world` (and a world seed of 0 becomes the sim's seed), so saves and replays always name it. A tile a colony can't start on (sea, impassable, a settlement) is a setup error and the sim runs without a site. W3's world screen will set `startTile` from the player's pick.
- **What the tile gives the map.** `Sim::site()` is `world()->siteFor(startTile)`. Its `mapSeed` seeds the map (so the same world and tile give the same map, whatever the sim's own seed), its biome is `Sim::biome()` for the plants, wild animals and weather, and its yearly mean temperature moves the biome's four season temperatures together so they average to it (the seasons' shape and the daily swing stay the biome's). Hills, rivers, roads and the biome's `terrain` mix are for the map generator (S8) to read from `site()`; the S1 generator does not use them yet.
- **Saves.** Section `world` 3: the settings and the world's hash. Loading makes the world again from the settings and refuses the save if the hash differs ("the world generator gives a different world...") or the start tile no longer works. Saves without the section have no world. The state hash takes in the world's hash and the start tile.
- **Replays.** `settings.world` = `{"seed", "width", "height", "startTile", "generator"}` when the game is on a world.
- **Factions.** Settlements name their faction by `Factions` defName, the same names the narrator's goodwill and raids use, so trading (C23), caravans (W4) and other maps (W5) can tie a settlement to its faction. Settlements, goodwill per settlement and destroyed bases are not saved yet: nothing changes them. When something does, it goes in the `world` section (version 2), next to the settings.
- `simrun --on-world [--world-tile N] [--world-size WxH] --start Crashlanded` plays on a world and prints the tile (CTest `simrun_on_world`).

## Check it

`simrun --seed 42 --world world.png --check` (CTest `simrun_world`, `simrun_world_seed7` at 180 by 90) prints the numbers and draws it with the game's own painter, plus roads, settlements (red) and the suggested start (yellow). `--world-size WxH` sets the size, `--world-scale N` the pixels a tile (the game has 40).

## The world screen (W3)

`UWorldScreenSubsystem` (Unreal, ImGui, `WorldScreenSubsystem.cpp`) draws the world as a map of **hexagons** (sneed 2026-11-25: "more detailed, it's crude pixels, use hexagons"): the sim keeps its square grid with eight neighbours, the picture puts every other row half a tile to the right so the tiles read as pointy-top hexagons (`TileAt`, `TileCentre`, `MapSizeInTiles` do the maths). The map is painted once per world (and new-game biome list) by `WorldPicture` (in the sim folder, plain C++, so `simrun --world` draws the very same picture) into a picture about 4800 pixels wide, on all cores, with halves for zoomed-out views. It looks like the planet from orbit: natural coastlines that fray round the tiles (a tile's middle always shows what the tile is), biomes whose colours run into each other, shaded ranges with gullies and thrown shadows, snow on cold crests, winding rivers in valleys that widen downstream, turquoise shallows and reefs in warm seas, pack ice in cold ones, and a faint hexagon grid. Over it, every frame: roads as smooth curves, brown to black, settlements as red markers (named when zoomed in), the colony's tile a yellow hexagon, the hovered hexagon lit and the picked one a bright jade outline with a soft breathing glow. The mouse wheel zooms at the pointer (up to 8x), dragging with any button moves the map, a click (without a drag) picks; past the picture's own detail a sharp grid is drawn over it. M, the `World map (M)` button (bottom right, overseer view) or `World.Screen 0|1` opens it; M, Esc or Close shuts it. A click picks a tile and the side panel lists its biome, hills, height, temperature, rainfall, river, road and settlement. `Start colony here` restarts the sim with `FSimStartOptions` world options (`bWorld`, `WorldSeed`, size, `WorldStartTile`; command line `-SimWorld -SimWorldSeed=N -SimWorldTile=N`) on the shown world with the picked tile, with the running game's scenario (Crashlanded when it has none). Water, impassable mountains and settlements say why and have no button. With no world in the running sim, the screen shows a preview made from a seed (`Make world` changes it). Smoke test `worldmap` checks the hexagon maths (a middle and a point off it give their tile, off the map none), the drawing (every hexagon on screen at zoom 1), the facts, the refusals and a colony started on the picked tile.

## Next

The S8 map generator reading `Sim::site()` for hills, rivers, roads and terrain; tile-by-tile faction goodwill and events; caravans travelling the roads (W4, [caravans.md](caravans.md)); other maps made when visited (W5, [other-maps.md](other-maps.md): a visited tile's map is a sim made with `world.visit`, whose start tile may hold a settlement). Faction relations to tiles (who owns what) are static for now.

Railway, its stops, the port and the roads that join every town (2026-12-23): [railway.md](railway.md).
