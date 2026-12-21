# Integrating `colony::caves` into Rim3D

This document lists the exact existing Rim3D files, functions, and data hooks needed to plug `colony::caves` (`CaveGen.h` / `CaveGen.cpp`, `CaveRules.json`, `cave_textures.json`, `cave_props.json`) into the live ColonySim + Unreal pipeline without breaking any existing saves, tests, rivers, waterfalls, or rock kits.

## 1. Data files to copy/merge

1. Copy `out/data/CaveRules.json` to `data/defs/Rules/CaveRules.json` (loaded alongside `data/defs/Rules/TerrainRules.json` by `DefDatabase`).
2. Merge `out/data/cave_textures.json` into `assets/terrain_textures.json` (add the 48 new `layers` entries, 8 `variantGroups`, and 3 `variantPools` — keep all existing layers untouched; 10 existing layers are already reused by name). Run the existing `TerrainMaterials` commandlet to bake them into the shared colour + normal texture array.
3. Add `out/data/cave_props.json` as `assets/cave_props.json` (same schema as `assets/terrain_props.json`), and append the 15 Megascans 3D models + 23 new bespoke pieces (once modelled from `NEW_PIECES.md`) to `tools/art_steps.json` using the existing `GunArt` / `RockKitArt` Nanite pipeline. All 50 reused meshes (`rock_kit.json` 19, `terrain_props.json` 11, `Hives.json` 9, `codex_art.json` 11) resolve immediately at their existing `/Game/Rim3D/...` and `/Game/Megascans/...` paths.

## 2. Sim integration (`game/Plugins/ColonySim/`)

### A. Source files
Place `CaveGen.h` in `Source/ColonySim/Public/ColonySim/CaveGen.h` and `CaveGen.cpp` in `Source/ColonySim/Private/CaveGen.cpp`.
- Unity-build safe: every anonymous-namespace helper is prefixed with `caveGen`.
- No exceptions, no RTTI, compiles under GCC/Clang `-Wall -Wextra -Wpedantic -Werror -Wshadow` and MSVC `/W4`.
- Include `ColonySim/CaveGen.h` from `Map.cpp`, `Sim.cpp`, and `Mineables.cpp`.

### B. Hook into map generation (`Private/Map.cpp` and `Private/Sim.cpp`)
In `Map::generate(const TerrainRules* rules)` (`Private/Map.cpp:1791`):
1. Existing order: `generateFlatLand()` -> `carveRivers()` -> `raiseMountains()` -> `addWaterfalls()` -> `shapeTerrain()` -> `addWetlands()`.
2. Note: maps under `192 m` (all legacy test maps and saves) MUST skip cave generation, matching `MapGen2` and `TerrainDress` rules.
3. In `Sim::Sim(...)` (`Private/Sim.cpp:335-340`), **immediately after** `mineables_` is constructed (so `Mineables::defAt(c)` provides rock types and `Ore_*` vein positions for mine targeting and exposed ore glints!), build a `colony::caves::CaveMapInput` from `map_` and `mineables_`:
   - Copy `width`, `height`, `waterTable()`, `terrain`, `roof`, `groundHeight`, `rockHeight`, `waterfalls()`.
   - Populate `riverMask_` from `map_.flowing(c)` + adjacent river banks (`Terrain::ShallowWater` / `Sand` bordering flowing water).
   - Populate `coastalMask_` from map-edge water/shore cells (when coastal tile).
   - Populate `oreKind_` and `rockKind_` from `mineables_->defAt(c)`.
4. Call `caveOutput_ = colony::caves::generate(caveInput, *caveRules_)`.
5. Apply real map mutations back to `map_` and `mineables_`:
   - For every cell where `caveOutput_.cellZone_[i] != CaveZone::None`:
     - Clear rock in `mineables_` (so it doesn't count as unmined rock and won't leave stale records).
     - Call `map_.setTerrain(c, static_cast<Terrain>(caveOutput_.terrain_[i]))`.
     - Call `map_.setGroundHeight(c, caveOutput_.groundHeight_[i])`.
     - Call `map_.setThickRoof(c, caveOutput_.roof_[i] == CellRoof::Thick)` (clears thick roof over cenotes, skylights, and quarries; preserves `Roof::Thick` over tunnels, chambers, river/sea caves, and mine adits!).
     - Note: because `caveGenEnforceRoofSupport` guarantees every `Roof::Thick` carved cell lies within `6.9 m` of solid rock or a `Cave_Flowstone_Column` / `Mine_TimberSet_Intact`, register placed `Cave_Flowstone_Column` and `Mine_TimberSet_Intact` cells as roof-holding structural entities (or lightweight `Column` buildings with `holdsRoof: true`) so `RoofCollapse::step` (`Private/RoofCollapse.cpp`) never collapses wide natural chambers!
6. Spawn Chitinid brood mound spots (`caveOutput_.hiveSpots_`) inside `placeMapFeatures` (`Private/MapFeatures.cpp:95`) or right after it in `Sim::Sim`:
   - For each `HiveSpot`, call `things_->spawn(defs_->idOf("Things", "Hive"), CellPos{spot.cellX_, spot.cellY_, 0})` (or defer to world-tile cave-insect toggle, matching RimWorld's `GenStep_Caves` insect hive option).
7. Refresh `terrainDress_` (`sim.refreshTerrainDress()`) so `TerrainDress` picks up the newly carved entrances, cliff portals, cenote rims, and quarry walls.

### C. Player mining reuse (`Private/Mineables.cpp` / `Private/Sim.cpp`)
When `Mineables::hit(c, damage)` returns `true` (a rock cell is mined out into `Terrain::RoughStone`):
- Call `colony::caves::dressMinedCell(caveInitialInput_, caveOutput_, *caveRules_, c.x, c.y, settings_.seed)` so newly exposed ore veins automatically receive `Cave_Ore_Glint` wall props, damp walls get `MS_Leakage_Decal_A`, floor toes get `Scree_Stone_A`, and the affected 32 m chunk's `chunkVersion` increments for Unreal to rebuild that chunk!

### D. Save / Load & Replay Determinism
- Because cave carving modifies `Map` deterministically from `settings_.seed` before step 0, and `Mineables::restore` already marks missing rock records as `Terrain::RoughStone`, only the per-cell `Roof::None` openings (cenotes, skylights, quarries) and `CaveOutput` seed need to replay identically during `Map::generate` + `Sim` init (no extra save bloat!).
- Store `caveRulesVersion` in the map header check (matching `MapGen2` save guard).

## 3. Unreal Engine integration (`game/Source/Rim3D/`)

1. **Instanced Props (`UTerrainDressSubsystem`)**:
   - `CavePiece` has the exact same layout as `TerrainPiece` (`kind`, `moss`, `wet`, `weather`, `tint`, `x/y/z`, `yawDeg`, `leanDeg`, `sx/sy/sz`) and identical 32 m chunking (`kCaveChunkM = 32`, `chunkVersion(cx, cy)`).
   - Extend `UTerrainDressSubsystem` (or add sibling `UCaveDressSubsystem`) to iterate `sim.caves().chunk(cx, cy)` per 128 m region (4 × 4 chunks) and populate `UInstancedStaticMeshComponent`s keyed by `cave_props.json` `meshPath`, passing `moss / 255`, `wet / 255`, `weather / 255`, `tint / 255` via Per-Instance Custom Data 0..3.
2. **Cave Floors, Walls & Ceiling Mesh (`TerrainSubsystem`)**:
   - `TerrainSubsystem` already renders mined-out mountain cells with a 4 m tunnel ceiling (`Map::kRockBlockM`) and overhanging mountain roof section (see `docs/design/mountains.md`).
   - Feed `CaveOutput::surfaceGroup_` and `CaveOutput::surfaceBlend_` into the cave floor/wall material's texture-array blend weights (using the same 18 m patch blend array as `TerrainDress::surfaceBlend`).
   - Where `Roof == None` inside a mountain (`Cenote`, `Skylight`, `MineVentShaft`, `QuarryBench`, `QuarryRamp`), omit the overhead roof cap so sunlight enters naturally; `PropAnchor::RockTop` pieces (`Mine_VentShaft_Collar`) seat directly onto the mountain top mesh at `groundHeight + rockHeight`.
   - Offline testing against real `simrun` maps is supported directly via `colony::caves::loadDressJson(...)` (`cavegen_cli <seed> <out.json> --dress-json <simrun_export.json>`).
3. **Lighting, Darkness & Fog (`UCaveLightingSubsystem`)**:
   - **Darkness mask**: upload `CaveOutput::darkness_` (R8 texture, 1 texel = 1 m) to the cave/terrain post-process & skylight occlusion shader. `0` = full exterior sky/sun light; `255` = `0.0` sky ambient (true pitch-black deep cave, `deepAmbientIntensity = 0.0`), transitioning smoothly across `entranceDarknessFalloffM = 8.0 m`.
   - **Light emitters**: spawn pooled `UPointLightComponent`s (or Lumen emissive cards + local point lights) for every entry in `CaveOutput::lights_`:
     - `MineLamp` (2400 K warm amber, radius 8.5 m, casts shadows)
     - `Torch` (2000 K flickering orange, radius 7.0 m, casts shadows)
     - `HiveGlow` (5200 K eerie bio-green, radius 5.5 m, no shadow)
     - `CrystalGlint` (7500 K subtle cool cyan specular bounce, radius 2.2 m, no shadow)
     - `SkylightShaft` (6200 K directional spot + volumetric light-shaft cone from ceiling opening, radius 5.5 m, casts shadows)
   - **Fog volumes**: spawn `ULocalVolumetricFogComponent` (UE5 volumetric fog) for each `CaveFogVolume` box (`DeepCave` dark cool air `0.032`, `WetMist` damp turquoise mist `0.048`, `MineDust` warm ochre dust `0.026`, `CenoteMist` humid tropical mist `0.038`).
