# Floating rocks and mountains (7hxvjo, 2026-12-23)

sneed asked for floating rocks and mountains over the tropics. Design: `docs/design/sky-rocks.md`. On top of
`mks6fz-empire`; no PR until the PC line is clear.

- **Sim:** `SkyRocks` (made with the map), `SkyMesh`, `SkyDress`; new walkable level `Map::kSkyLevel` = 4
  (`kAllLevels` = 5, `kLevels` still 4 for the storeys); cover, shots, craft, parkour, mining, orders and saves know it.
  New ore `Ore_Loftiron` and item `Loftiron`. **A saved jungle map gains its
  rocks when loaded** (maps are made again from their seed), without the ore.
- **Unreal:** `SkyRocksSubsystem`, falls in `WaterfallSubsystem`, picking and cut rules for level 4. uecheck passes, **never
  compiled**. No new art steps; needs cliff-scans-*, plant-art, water-art and terrain-look as they are.
- **Harpies (x9nzvn)** use `Map::skyRocks().nests()`, `topAt`, `solidAt`, `lumps()`: don't rename these.
- **PC test:** smokes `skyrocks mountains`. First look at: local fog banks (density is a guess), root bark standing still,
  scans' front side, frame rate under the main rock.
- **Living up there (second part, 12-23):** one fall rule (`docs/design/falls.md`), running off the edge falls, trees up there are
  felled, buildings and floors on made ground, flyers go up for work by themselves, wind in roots and vines, overseer
  camera free in height (Z, X, Page Up). Contains x9nzvn at `5a2d3afb`. Never compiled in Unreal: first look at felled trees
  toppling, the made ground's edges, the view passing a rock's brow. Rerun art step `foliage-materials` (wind in roots).
- **Not done:** fire and growing zones on tops, upper storeys there, a use for loftiron.
- **Craft for work (third part, 12-23):** colonists take a free skyrider or shuttle up, share it, bring it back; the stranded wait, are
  reported by letter and fetched (`WorkFlights`, save section `workFlights`, `aircraft` version 4). `WayOver` is the shared rule; gliders (rzdgv5) add
  theirs through `JobSystem::addWay`. First look at on the PC: where people sit in the shuttle (its `seats` are a guess, never
  seen inside the model), the tick boxes under the Work tab.
- **When bn7uf0 (fixed start tile, hand-planned map, `494c7749`) is merged with this:** keep the rocks' columns and falls off
  `map.plan()->keepClear(x, y)` (landing 500, 500; insect lair 345, 350; crashed ship 800, 640; metres on the 1000 m map; plan is
  null elsewhere), put the biggest over the south-west jungle or the lake (330, 775), and seed the placement from the site's
  `mapSeed` (`simLandSeed` in `Sim.cpp`), so it is the same in every new game.
