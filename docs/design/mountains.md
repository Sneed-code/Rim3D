# Mountains, cliffs and waterfalls

sneed 2026-12-16 (plan agreed earlier, then "just do it"): mountain ranges over 5-15% of the world, mountains about
1 km high on the horizon, a few sheer cliffs, waterfalls building on the flood/water work (#633). Tropical focus.

## Ranges on the map (sim, `Map.cpp`)

- `MapSettings::mountains`: the share of a map of 400 m or more under ranges (smaller maps, such as the 256 m one,
  have no room for a range and a colony; they still see the distant ranges). The Sim sets it from the world tile's
  hilliness with `mapMountainShare`: flat 5%, small hills 8%, large hills 11%, mountainous and impassable 15%.
  0 in plain `MapSettings` (tests), so maps made without it are unchanged.
- The field (`mapGenMountainField`): ridged value noise stretched along a seeded angle (long ranges), a broad cluster
  noise, a lean towards the map's edges (ranges go on past them), and a clear middle (none within about 180 m of
  the middle, fading out by 270 m, its edge wandering so no range ends on a circle). The cells over the share's
  threshold are Rock with the thick roof, like any mountain (mined for stone and ore). Lakes keep out of them;
  rivers still cut through them (a gorge with rock walls).
- `Map::rockHeight(cell)`: how far the rock stands over its ground. A lone rock cell or a hilltop's is a 4 m block
  (`Map::kRockBlockM`, as before). A range's rock (`raiseMountains`, after the rivers): from the nearest open ground
  it climbs at 0.7-1.4 m per metre (35-55 degrees) to the range's peak there (up to 120 m deep in a range), with
  rough noise and a light blur inside so it reads as one mountain, not stairs.
- **Cliffs**: a few stretches of each range's foot (cliff noise over 0.7, about 5-10% of the foot) start with a
  36 m sheer face before the slope; every rock cell nearest to that stretch of foot stands on it, so a cliff is a
  wall with clean ends, not a terrace inside the range.
- A mined-out cell keeps its rockHeight: the mountain still stands over the tunnel (whose ceiling is 4 m up).
- `Parkour` climbs onto rock only up to its real top (a range is never climbed: over 6.6 m).

## Waterfalls (sim + Unreal)

- `Map::waterfalls()` (`addWaterfalls`): 1 per 5% of mountain share, up to 3, none in a dry biome (river < 0.05),
  90 m apart, off straight faces at least 14 m tall with open ground in front, clear of the middle and the edges.
- Each digs a **plunge pool** (5 m radius, deep in the middle, shallows, a 6 m bank) below the water table, so it is
  real water like a lake's (`waterSurface` = the table; the flood sim's reservoirs see it). The pool's water flows
  out from the fall (`setFlow`), so the water material foams there. Rock in the pool's reach keeps its top but its
  foot drops with the pool, so the face meets the water.
- A 1 m notch in the lip, and a stream path up the range from the lip (up to 14 cells, uphill each step).
- Unreal `UWaterfallSubsystem` (cosmetic): the stream as an M_Water ribbon along the path; the falling sheet as two
  translucent layers of `M_Waterfall` along the free-fall curve (1.3 m/s off the lip, widening 35%); spray as crossed
  soft quads of `M_WaterfallMist`; the `Amb_Waterfall` loop (Freesound, InspectorJ, CC-BY 4.0) at the foot while the
  camera is within 160 m. Materials made by the WaterArt commandlet (art step `water-art`). `Waterfalls.Enable 0` hides.

## Drawing the rock (Unreal `TerrainSubsystem`)

- A rock cell's top is one smooth surface: each corner is the mean of the tops of the rock (and mined-out mountain)
  cells round it, with smooth normals. Its faces drop to the ground where the neighbour is open (a cliff where the
  rock is tall); toward a mined-out cell only the 4 m tunnel wall is drawn. Over a mined-out cell the mountain's top
  and the walls above a tunnel mouth are part of the roof section; the tunnel's ceiling stays 4 m up.
- Picking (`SurfaceBonusCm`), the overseer camera's floor (`MountainTopCm`), mining by hand and rain cover use
  `rockHeight`.

## Past the edge (`MapGenField`, `OuterLand`)

- `MapGenLand::mountainM`: the ranges go on past the edge with the same field (a far threshold for the land round),
  the rock height judged from how far the field stands over the threshold. OuterLand's region adds it.
- **Distant ranges** (`OuterLand::farAt`, `OuterLandSettings::distantRange*`): ridged ranges on every kind of land,
  crests about 1-1.4 km up, growing in from 5 km to 14 km past the edge and in some directions only (a 30 km cluster
  noise); bare rock on their crests.

## Art (Astra, `tools/astra_backlog/briefs/`)

`MountainCliffKit` (face pieces 1/4/8 m, corners), `MountainCliffEdges` (foot, lip, boulders) and `WaterfallRocks`
(lip notch, wet face, pool rim and bed), queued 2026-12-16 at HIGH. Each needs a wiring PR when it lands: lay the
face pieces along every rock face (instanced, a piece per cell face and 4 m of height; corners where two faces meet),
lips at the top of faces, the waterfall pieces at each fall. All pieces stay behind the face plane (no clipping into
walkable cells).

## Not done yet

- Creeks from the pools to the rivers; rapids; rain-fed flow changes.
- Aircraft flying into tall mountains (they keep their altitude); line of fire over a range from high ground.

Tests: `Tests/MountainTests.cpp`. Smoke test `mountains` (`SmokeTestMountains.cpp`): range, cliff, waterfall (drawn
and heard), horizon both ways.
