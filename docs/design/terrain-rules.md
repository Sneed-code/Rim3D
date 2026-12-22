# Weathered terrain

Sim loads `data/defs/Rules/TerrainRules.json` before constructing the map. It holds terrain tuning, plant affinities and kit names. For standalone comparisons pass `MapSettings::terrainRules` or leave it null for the original land. Maps smaller than 192 m keep their old heights and plants and have no dressing.

## Shape and cover

* After rivers, mountains and falls, rain droplets carry sediment downhill. Thermal creep relaxes steep soil. A seeded variation in drainage divides concentrates flow into rills. Where grades ease, fans collect sediment. Alternating sweeps limit both the single steps and the central difference grade. Displacement fades at the hill foot and over the outer 40 m. Plains keep their original samples.
* Water follows the steepest descent to one of eight neighbours. A queue counts upstream cells. `Map::runoff(c)` gives the resulting moisture signal from 0 to 255, independent of live floods and river currents.
* On ranges, concentrated flow cuts channels and fills lower aprons. Folds, convex spurs and seeded height variation break up the cliff line. The crest follows a weighted mean along exposed edges, excluding large drops. Pool and stream buffers preserve the original spill and path.
* Cover uses slope, elevation, runoff, water distance, water table depth and four local horizons. Assume southern tropics with north (+Y) sunny. Steep rock loses vegetation, gentler shelves retain it. The six weights use a separable 5 m tent filter. Interpolate at shared ground and summit vertices.
* Existing wild plants receive a commonality multiplier of one plus affinity times cover. Bush and bamboo use fern habitat. Palms favour low bare-rock and scree weights. Density, fertility and growth rules stay unchanged.

## Drawing

Include `ColonySim/TerrainDress.h`. Concurrent reads of `sim.terrainDress()` leave the cache untouched. Finish reads before the next sim mutation or copy changed chunks. Construction, load, pregame commands and each step refresh the cache on the sim thread. Call `sim.refreshTerrainDress()` after direct tool edits outside these paths.

* Use `chunksX/Y()` and compare `chunkVersion(cx,cy)` within this map. A changed 16 m block invalidates nearby 32 m chunks. Each rebuild includes the surrounding cover samples and starts with its own seed.
* Index `pieceNames()` by kind. Scale locally, mirror local X for flag bit 0 (reverse winding), rotate by `leanDeg` about local X, then by `yawDeg` about +Z from a −Y front. Translate to XYZ metres. Divide moss, wet, weather and tint by 255. Low tint means limestone, high means basalt.
* Recess the backing wall behind the relief. Keep the smooth top. Foot, staggered courses, turns and optional lip share one vertical interval per open edge. The local 5 m rock mask sets turn angles. Neighbours overlap within solid cells. A whole stack shares its lean and mirror. Interior slopes expose short strips above the sheer threshold and scattered boulders elsewhere.
* Wet courses and a sill mark the spill. The sill narrows to the available rock. Pool pieces and loose stones respect the 15 cm walkable limit. The waterfall system supplies water and spray.

## In the game (Unreal)

- `UTerrainDressSubsystem` (cosmetic, no collision): one instanced component per kit mesh per 128 m region (4 x 4 chunks),
  rebuilt when a chunk's version changes; moss and wet go to the material as per-instance custom data 0 and 1. Meshes are
  `/Game/Rim3D/Generated/Buildings/<Name>/SM_<Name>`; a missing one is skipped. Console: `TerrainDress.Enable`,
  `TerrainDress.FlipY` (the FBX import flips Blender's Y; 1 mirrors it back), `TerrainDress.CullM`.
- `TerrainSubsystem`: on a dressed map a rock face with open ground in front is drawn `Terrain.RockFaceRecessCm` (85) back
  into the rock with a strip of top over the gap, so the kit's relief stands in front; the ground's rock/gravel layers,
  tint and ground-cover tuft density follow `CellCover`.
- Art steps: `rock-kit-install`, `rock-kit-models` (`tools/rockkit/rock_prep.py`, `assets/rock_kit.json` prep),
  `rock-kit-art` (GunArt, Nanite), `rock-kit-look` (`RockKitArt` commandlet: `M_RockPBR`, maps on UV 0, or UV 1 for the
  waterfall rocks; vertex colour staining; moss; wet).

## Preview

`simrun --seed 7 --size 1024 --days 0 --dress-json fall.json --region 848,146,168,160` exports row-major cells and world-space pieces. The last piece value is lean in degrees. Run both comparisons from the checkout root with Blender, NumPy and Pillow.

```
blender -b --python tools/terrain_preview/preview.py -- /opt/tr/out/v2 /opt/rockkit --simrun build/simrun --modes after before
```

The reference uses a temporary copy of the defs without TerrainRules. The preview links each kit mesh, reduces texture resolution and draws proxy water. The tests count non-overlapping 16 m plots without deep water, shallows or marsh, measuring the share with ground range at most 1 m.

The cliff mesh still shows some vertical joints on long diagonals. At convex turns recess the backing further than at concave turns. Crown stones anchor to the unchanged vertex shared by four rock cells. Narrow tips without such a vertex omit the stone. The water proxy retains square banks and the 15 cm cap hides much of the small scree on steep ground.

Natural walls are dressed by scanned cliffs since 2026-12-22 (`natural-cliffs.md`); the kit is no longer drawn there, on dug walls or at waterfalls.
