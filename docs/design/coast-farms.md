# Coasts, reefs and crop fields

Rule-based, like the cliffs and hills (`docs/design/terrain-rules.md`). All numbers are in
`data/defs/Rules/TerrainRules.json` under `coast` and `farms`; a missing section leaves the feature off.

## Sea coasts

- **When:** a map of 400 m or more whose world tile has sea or lake on some of its eight sides (not all round) gets a
  coast toward them (`WorldSite::waterEdges`, `simCoast` in `Sim.cpp`). The more water sides, the more of the map is
  sea (`coast.shareMin`..`shareMax`). The shoreline never comes within `keepMiddleM` of the middle, where colonies start.
  Tools and tests can force one: `SimSettings::coastDeg/coastShare`, `simrun --coast DEG[,SHARE]` (0 east, 90 north).
- **Shape** (`MapCoast` in `Map.h`, `Coast.cpp`): a shoreline moved in and out by bays and coves, then from land to sea:
  back slope (`backM`), dunes on sandy stretches, the beach (`beachMinM`..`beachMaxM`, top `beachTopM` over the water),
  a wrack line where the tide leaves driftwood and shells, a lagoon of wading depth (`lagoonDepthMinM`..`MaxM`), the reef
  crest (`reefDepthM`, broken by passes where `reefPassShare` of the shore has none), then the fore reef down at
  `foreGrade` to `seaDepthM`. A share of the shore (`rockyShare`) is rocky: a narrow, steeper shore of rough stone with
  pebbles and rock shelves. Range rock is left standing, so it becomes headlands and sea stacks; bare hilltop rock is worn down with the land.
- **Terrain:** deep water past the deep line, shallow water (wading) for the lagoon and crest, sand for the beach, rough
  stone for rocky shores. River current stops at the river mouth.
- **Past the edge:** `MapGenField` carries the same `MapCoast`, so the outer land goes on with the same sea and shore.
- Plain maps (no water side) are unchanged; a coastal tile's map is new land, so old saves of such tiles load different land.

## Shore and reef props

`coast.props` groups: kinds (each with its measured mesh size), the coast zones they go in, chance and noise patches,
scale, sink, depth range, `underwater`, `alongShore` (wrack lines) and `rocky` (1 rocky only, -1 sandy only).
`TerrainDress` seats each on the lowest ground under its whole footprint (never floating), at most 15 cm over walkable
ground (`stone.showM`, same rule as the rock kit), and with `underwater` its top under the surface. Kinds 90..97 are new
Poly Haven CC0 scans (coast rocks, shelves, sand rocks, a lambis shell, a washed-up crate), the rest reuse driftwood and
pebbles. Free coral scans were not found on Poly Haven or ambientCG; Fab Megascans may have some (later).

Beaches mix 8 more scanned sand sets (`beach_sand` in `assets/terrain_textures.json`, pooled with `sand`): 13 in all.

## Crop fields round settlements

`planFarmFields` (`Farmland.h`) lays fields of `fieldMinM`..`fieldMaxM` a side in a band `gapM`..`ringM` out from a base,
`pathM` apart, on level good soil (`minFill`, `maxGrade`), nearer bands first, up to `maxFields`. Each gets a crop by
weight among those whose tile temperature range fits (or lies fallow), a growth in `growthMin`..`growthMax`, maybe a
fence with its gate toward the base, maybe a harvested stack (the crop's own yield) by the gate. `Sim::buildSettlement`
sows them with the real plant defs, so they grow and can be harvested like any crop. The town and city generators can
call the same function for their own bases.
