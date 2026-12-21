# Integrating `colony::forest` into Rim3D / ColonySim

`colony::forest` compiles standalone in plain C++20 (no Unreal headers, no exceptions, no RTTI, unity-build safe with `forestGen` prefix) and drops cleanly onto the existing `Map` + `TerrainDress` + `Plants` pipeline without changing any existing plant def or terrain schema.

---

## 1. Files to Copy into the Game Repo

| From `/work/neon3/FJ/out/` | Destination in `/home/user/rim3d/` |
|---|---|
| `code/ForestGen.h` | `game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/ForestGen.h` |
| `code/ForestGen.cpp` | `game/Plugins/ColonySim/Source/ColonySim/Private/ForestGen.cpp` |
| `code/tests.cpp` (adapted to `DefDatabase`) | `game/Plugins/ColonySim/Tests/ForestGenTests.cpp` |
| `data/ForestRules.json` | `data/defs/Rules/ForestRules.json` |
| `data/forest_props.json` | `assets/forest_props.json` (or append entries onto `assets/terrain_props.json`) |
| `data/forest_textures.json` | Merge new `layers` + 6 `variantGroups` into `assets/terrain_textures.json` (`variantPools.forest_floor_groups`) |
| `data/forest_plants.json` (`newPlantDefs`) | Append the 8 new defs onto `data/defs/Things/Plants.json` and merge `biomeAdditions` into `data/defs/Biomes/Biomes.json` |

---

## 2. Sim-Side Hooks (`game/Plugins/ColonySim/`)

### A. `Sim.h` & `Sim.cpp`
In `Sim::Sim(const MapSettings&, ...)` (`Private/Sim.cpp`, lines ~335–342), right after `terrainDress_` is built and **before** `plants_` is constructed:

1. Load `ForestRules` once alongside `TerrainRules`:
   ```cpp
   colony::forest::ForestRules forestRules_;
   colony::forest::loadForestRules(defsRoot + "/Rules/ForestRules.json",
                                   assetsRoot + "/forest_props.json",
                                   forestRules_, err);
   ```
2. Build `ForestMapInput` from the live `Map` + `TerrainDress` + roads + settlement footprints:
   - `width = map_.width()`, `height = map_.height()`, `seed = splitMix64(settings.seed ^ 0x464F52455354ULL)`
   - `terrain[i]` mapped 1:1 from `map_.terrain(c)` (`Water, Sand, Soil, Rock, RoughStone, ShallowWater, Marsh, Mud`)
   - `elevation[i] = map_.groundHeight(c)`
   - `runoff[i] = map_.runoff(c)`
   - `fertility[i]` computed from `Plants` terrain fertility noise (or passed from `Plants::fertility(c)`)
   - `cover[i]` copied from `terrainDress_->cover(c)` (`bareRock, scree, moss, fern, grass, wet`)
   - `brackishMask[i]` = 1 on coastal ocean/estuary water cells (from map coast flag / world tile coastline)
   - `pathMask[i]` = 1 on road/path cells (`map_.road(c)` or road layer)
   - `footprintMask[i]` = 1 on pre-generated ruins/village/settlement footprints
3. Run `forestResult_ = colony::forest::generateForest(forestInput, forestRules_);` (only on maps >= 192 m, matching `TerrainDress::dressed()`, and on tropical/temperate forest biomes).
4. Expose read-only accessors on `Sim` (identical threading contract to `Sim::terrainDress()`):
   ```cpp
   const colony::forest::ForestResult& forest() const { return forestResult_; }
   const colony::forest::ForestRules& forestRules() const { return forestRules_; }
   ```

### B. `Plants.h` & `Plants.cpp`
Keep `Plants::generate()` intact for non-forest biomes and small (< 192 m) test maps. Add an overload or seed-path in `Plants::Plants(...)`:
```cpp
void Plants::populateFromForest(const colony::forest::ForestResult& forest,
                                const colony::forest::ForestRules& rules,
                                const DefDatabase& defs);
```
For each `SimPlantInstance` in `forest.simPlants`:
- Resolve `DefId` via `defs.find("Things", rules.plantSpecs[inst.plantId].defName)`.
- Call `set(indexOf({inst.cellX, inst.cellY, 0}), kindId, uint32_t(lround(inst.growth * kPlantFullGrowth)), inst.ageHours)`.
- Call `attachTrunks(&map_)` once at the end (bulk update — identical to `Plants::restore`), so every tree's solid trunk radius enters the movement/pathfinding layer with zero extra overhead.

### C. Invalidation When Trees Are Felled / Built Over
When `Plants::remove(c)` fells a tree (colonist harvest, fire, or building construction):
- Find the tree's `32 × 32 m` `ForestChunk` at `(c.x / 32, c.y / 32)`.
- Remove any `ForestPiece` in that chunk (and immediate neighbor chunks for wide hanging lianas) whose `parentTree` matches the felled tree's cell index, and increment `chunk.version`.
- Optionally spawn a `Tree_Stump_A/B` piece at `(c.x, c.y)` and bump `chunk.version`!
- When a building is constructed on cell `c`, prune ground cosmetic `ForestPiece`s inside the footprint and bump `chunk.version`.

---

## 3. Unreal-Side Hooks (`game/Source/Rim3D/`)

### A. `UTerrainDressSubsystem` (`game/Source/Rim3D/TerrainDressSubsystem.cpp`)
`ForestPiece` uses the exact same transform & per-instance custom data convention as `TerrainPiece`:
- `32 × 32 m` chunks (`chunksX`, `chunksY`, `chunk(cx, cy).version`), grouped into `128 × 128 m` (`4 × 4` chunk) `UHierarchicalInstancedStaticMeshComponent` regions.
- Local scale `(sx, sy, sz)`, mirror local X if `flags & 1` (reverse winding), rotate `leanDeg` about local X, then `yawDeg` about `+Z` from `-Y` front, translate to `(x, y, z) * 100 cm`.
- Per-instance custom data: `0 = moss / 255.f`, `1 = wet / 255.f`, `2 = weather / 255.f`, `3 = tint / 255.f`.
- Look up mesh path from `assets/forest_props.json` (`meshPath`); skip gracefully if a new mesh from `NEW_PIECES.md` is not imported yet.
- Cosmetic only (no collision), so paths and navigation stay 100% controlled by the sim.

### B. `UTerrainSubsystem` & `TerrainMaterials` Commandlet
- `UTerrainSubsystem::TerrBuildChunkMeshes` reads `Sim.forest().floorGrid` and `Sim.forest().floorSurfaceBlend(rules, x, y)` on dressed forest chunks to blend the 6 forest floor `variantGroups` (`forest_litter_dry`, `forest_litter_wet`, `forest_mud_swamp`, `forest_moss_floor`, `forest_roots_floor`, `forest_pine_needles`) via the existing `variantPools` 18 m texture array shader.
- Existing `UTerrainSubsystem` plant instancing already reads `Sim.plants()` per 32 m chunk and renders each def's `visual.meshes` + `fitHeight`; adding the 8 new defs to `Plants.json` makes them draw automatically.

---

## 4. Verification Checklist Before Merging into Game Repo
1. `cmake --build build --parallel && ctest --test-dir build --output-on-failure`
2. `python3 tools/check_defs.py` (validates the 8 new plant defs + `ForestRules.json`)
3. `python3 tools/uecheck.py` (after touching `TerrainDressSubsystem.cpp` / `TerrainSubsystem.cpp`)
4. `./build/simrun --seed 42 --size 1024 --days 0` (confirm 1 km generation stays < 400 ms and replay hash matches Linux/Windows).
