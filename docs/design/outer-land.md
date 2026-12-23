# The land past the map's edge (horizon)

On the fixed start tile the settings come from the world def (`outlook`, `outerLandSettingsFor`): `docs/design/start-location.md`.

sneed (2026-12-04): "what if I wanted the whole procedurally generated planet visible so it's not grey abyss on the
edges?" Building, events and the colony stay on the map; the planet goes on to the horizon round it, and later work
(walking, driving and flying out, shuttles, caravans) uses the same land.

Code: sim `OuterLand.h` / `Private/OuterLand.cpp` (tests `Tests/OuterLandTests.cpp`); Unreal `HorizonSubsystem.*`,
`TerrainSubsystem::GetEdgeKinds`. Smoke test `horizon`.

**The sim decides, Unreal shows.** `colony::OuterLand` is plain C++ with no state the sim saves: it is made again from
the map, the world and the seed whenever it is needed, and nothing in the colony's sim uses it yet. The travel work
(thread "Let pawns leave the tile and travel") makes the sim own one and uses `at()` and `treeAt()` for walking outside.

## What the land is

`OuterLand::setup(map, plants, world, tile, seed, settings)` copies what it needs, so the object can be sampled from
any thread afterwards. `at(x, y)` (map metres, the map's corner is 0, 0) gives the ground height, the water level (or
NaN), sand, rock, gravel and snow weights, fertility, tree share and the distance outside the map.

- **At the edge it is the map.** Right outside, the height is exactly the corner height the terrain mesh draws there
  (a rock cell's: the top of its 4 m block); over the next 24 m it smooths to the edge's average over a band 12 cells
  deep and 32 wide; over `edgeBlendM` (320 m) it fades into the far land. Ground cover (sand, rock, gravel, fertility,
  woods) fades over `coverBlendM` (140 m). Past a corner the two sides' ends are mixed by direction, so there is no seam.
- **Rivers and lakes run on.** Water touching the edge carries on outwards, wandering up to 60 m and widening up to 6 m
  each side; a river (flowing water, or still water under 40 m along the edge) runs 7 km and narrows to nothing, a lake
  reaches out 0.6 times its width. Dry banks are raised to just above the water, so a river never ends in a dry hollow; past 20 m out the water's
  surface follows the land up (rapids) rather than cutting a trench through higher ground at the map's level. The bed is a full
  1.5 m deep from 30 m out and a metre inside the water line, so even a narrow river reads as water; tiles of 4 m or
  coarser give a vertex the water when it is within 0.6 spacings of the water line (`OuterLandPoint::shore`), so a far
  river stays a line of water, not of bank sand.
- **The far land comes from the world.** The start tile and the tiles round it (7 by 7) are laid out `tileSpanM`
  (60 km) apart, the start tile's middle on the map's middle (cosmetic: a real tile is hundreds of km across, so
  nothing of the neighbours would show). Elevation, hilliness, rainfall and temperature are blended between tile
  middles, the grid warped by noise so coasts and ranges don't follow it. Height = the map's plain + the elevation
  difference + hills: rolling ground, ridged ranges in clusters, sized by hilliness (35 m flat, 110 small hills,
  260 large hills, 750 mountainous, 1,400 impassable; ours, by eye), only 12% as high next to the map and full
  height 3 km out, so the land by the colony is as flat as the map's own plain.
- **Sea** where the blended elevation goes below sea level (the start tile's elevation below the plain), with beaches
  in the last 3.5 m above it. **Snow** where the temperature, lowered 6.5 °C per km of height, is under -1 °C; bare
  **rock** on high ridges and over 2,500 m. **Woods** as thick as the map's edge, more or less with the rain, none on
  water, rock, snow or above the tree line, in patches.
- **Trees** stand by one rule (`treeAt`): one candidate per 3 by 3 m block, at its middle cell, kept by a hash of
  the seed and cell against the tree share there. The horizon draws exactly those trees; walkers outside will be blocked
  by exactly those trunks.
- **The planet curves**: `curvatureDrop` lowers a point by d^2 / 2R (d metres outside the map, R 6,371 km, times
  `curvatureScale`): 2 m at 5 km, 79 m at 25 km, 785 m at 100 km. The map itself is flat.

## Regions (base work 1a)

On a generated world map the land past the edge is no longer only generic far land. `Map::genField()`
hands `OuterLand` a `MapGenField`: the same hill, lake, rock and soil noise the home map was made from,
sampled in absolute metres, so the home tile's country carries on in every direction with its own hills,
rock outcrops, lakes, beaches and patchy trees. The thresholds blend from the map's own values to ones
measured over a 8 km block within 300 m of the edge (the cleared middle no longer skews them). The region
is full out to 6 km, fades into far land by 9 km, and blends over 60 m at the map edge. Nothing is
loaded: every point is computed when the horizon or the sim asks. Ancient threats and buildings are not
placed out there. The overseer camera may pan 10 km from the map.

## How it is drawn

`UHorizonSubsystem` builds once the terrain has been built for the running sim. **Ground**: a quadtree of tiles round
the camera, each 32 by 32 quads: level 0 has 1 m between vertices (on the same metre grid as the map, so it meets the
map's mesh exactly), each level up twice that, to level 12 (4 km between vertices, 131 km tiles), out to 220 km. A tile
is split while the camera is closer than `Horizon.Detail` (2.5) tile widths, and tiles crossing the map's edge are split
to 1 m within 400 m. Quads inside the map are left out (the map draws its own). Each tile is lowered for the
curvature and has skirts down its sides so steps between levels never show a crack. The ground uses the terrain's own
material instance (same textures, slope rock and rain wetness), with vertex tints for woods seen from afar (dark green
canopy), snow and beaches; water uses `M_Water` without waves, over a wet bed. Tiles past level 4 cast no shadow and
past level 5 stay out of the ray tracing scene.

**Plants** within `Horizon.PlantRadius` (1.5 km) of the camera, in 256 m blocks: trees by `treeAt` (thinned past 400 m
from the camera by (400/d)^2, cull distance 1.65 km), bushes, ground cover and rocks scattered as thickly as they grow
within 24 m of the map's edge (`GetEdgeKinds` counts them, every mesh variant on its own), where the ground suits them.
Small things (ground cover, anything under 1.5 m) only in blocks within 160 m of the camera; shadows only within 400 m.

**Following the camera**: every 0.2 s, if the camera moved 4 m, the wanted tiles and blocks are worked out again;
missing ones are made on worker threads (up to 96 tiles and 12 blocks at a time, finest first) and put in up to 32 a
frame; ones no longer wanted go only when nothing is still being made, so there is never a hole. The first build is
done at once on all cores, so a game opens with the horizon in place.

**The edge line**: a pale strip 30 cm wide just outside the map, shown in the overseer view (RimWorld's line round
the map).

## Console

`Horizon.Enable` (0 back to the void), `Horizon.Detail`, `Horizon.PlantRadius`, `Horizon.Curvature` (more for a
small-planet look; read at build), `Horizon.TileSpanKm` (read at build), `Horizon.EdgeLine` (-1 overseer only,
0 never, 1 always).

## Smoke test `horizon`

A 500 m Crashlanded map on world 42: the horizon builds (50+ tiles, levels 0 to 9 or more, under 8 s), the land just
outside meets the map's edge; pictures from the edge on foot, over a corner in the overseer view (the edge line shown),
1.5 km up, and 5 km out from the map 12 m up (1 m tiles have followed the camera); the GPU time with and without it.

## Sky

The sky atmosphere, volumetric clouds and height fog were already there ([sky.md](sky.md)); they work from the ground
and from high up as they are.

## Not done

Settlements, roads and ruins on the far land; world rivers past the map's own; far trees as cheap impostors past 1.5 km
(the canopy is a tint); caching tiles to disk (the first build takes about a second, so none is needed yet).
