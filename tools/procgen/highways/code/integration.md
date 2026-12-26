# Integrating `colony::highways` into `astra_tcr`, `ColonySim`, and Unreal

`colony::highways` ([HighwayGen.h](file:///work/neon3/HW/out/code/HighwayGen.h), [HighwayGen.cpp](file:///work/neon3/HW/out/code/HighwayGen.cpp)) has **zero engine dependencies** beyond C++20, `ColonySim/Random.h`, and `nlohmann/json.hpp`. It extends — and never replaces — Thalassa's existing `CT_20` / `CT_21` / `TC_8` elevated infrastructure and `StreetDress` ground rules.

---

## 1. Plugging into `astra_tcr` (`tools/citygen/astra_tcr/`)

`astra_tcr` already exposes `City::tile()` and `City::dress()` / `dressTile()` in [CityGen.h](file:///work/neon3/_common/citygen_tcr/tools/citygen/astra_tcr/code/CityGen.h) and [CityGen.cpp](file:///work/neon3/_common/citygen_tcr/tools/citygen/astra_tcr/code/CityGen.cpp). Plug `colony::highways` in cleanly right next to `StreetDress`:

1. **Copy source & data files**:
   - Place `HighwayGen.h` and `HighwayGen.cpp` into `tools/citygen/astra_tcr/code/` (and `tests.cpp` as `HighwayGenTests.cpp`).
   - Place `highway_rules.json`, `highway_textures.json`, and `highway_props.json` into `tools/citygen/astra_tcr/data/highways/`.
   - Add `build/HighwayGen.o` to `common` in `tools/citygen/astra_tcr/code/Makefile` (exact same `CXXFLAGS` with `-fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Wshadow -Werror`).

2. **Add one method to `colony::citygen::City` (`CityGen.h` / `CityGen.cpp`)**:
   ```cpp
   // In CityGen.h (inside struct City):
   Json highways(const std::string &name,
                 std::uint64_t seed,
                 const std::string &assetsFolder = "data/highways",
                 int hour = 20) const;

   // Free function matching dressTile():
   COLONY_API Json dressTileHighways(const Json &tile,
                                     std::uint64_t seed,
                                     const std::string &assetsFolder = "data/highways",
                                     int hour = 20);
   ```
   Implementation in `CityGen.cpp`:
   ```cpp
   Json dressTileHighways(const Json &tile,
                          std::uint64_t seed,
                          const std::string &assetsFolder,
                          int hour) {
       colony::highways::HighwayRules rules;
       if (!rules.loadFromFolder(assetsFolder)) {
           return Json::object();
       }
       const auto out = colony::highways::generateHighwaysForAstraTile(tile, rules, seed, hour);
       Json result = colony::highways::highwayOutputToJson(out);
       result["astraFixtures"] = colony::highways::highwayPiecesToAstraFixtures(out);
       return result;
   }
   ```

3. **Coordinate with `StreetDress` (zero conflicts)**:
   - Run `dressTileHighways()` **before** `dressTile()` (or pass the generated pier/abutment/ramp-foot records into `tile["routes"][id]["fixtures"]` via `highwayPiecesToAstraFixtures(out)`).
   - `StreetDress.cpp` already scans `tile["routes"][*]["fixtures"]` for `CT_X_Pier` and `CT_X_Ramp` and enforces `minDistPierM = 2.2 m` and `minDistRampM = 3.0 m` — so street furniture automatically stays clear of every generated pier, portal leg, abutment, and ramp touchdown!
   - Conversely, `HighwayGen.cpp` reads `tile["streets"]` and `tile["plots"]` directly, automatically upgrading piers over street lanes to `PortalFrame` (`HW_PortalStraddle`) and keeping under-deck market/shelter props outside every street carriageway and doorway (`doorKeepoutRadiusM = 3.0 m`).

---

## 2. Plugging into `ColonySim` (Walkable Decks, Pathfinder & Destruction)

`ColonySim` already supports multi-level cells (`level`, 3.0 m per storey) and elevated decks (`Map::hasDeck`, `Map::deckHeight`, `Map::setDeck` in `docs/design/roads-bridges.md` and `Private/MapRoads.cpp`).

1. **Map Generation Hook (`Private/MapRoads.cpp` or `Private/MapGen.cpp`)**:
   - Build a plain `colony::highways::HighwaySceneInput` from the map's `HeightGrid`, `MapRoads` polylines, and settlement plots (or load a Thalassa tile via `sceneFromAstraTile()`).
   - Call `colony::highways::generateHighways(scene, rules, mapSeed, startHour)`.
   - For every `WalkableDeckCell` in `output.walkableCells`:
     - Call `map.setDeck(cell.cellX, cell.cellY, cell.level, static_cast<float>(cell.deckZ))` (for `level > 0`, marking the cell standable/walkable at its elevated level while leaving `level 0` underneath walkable except on pier footprints!).
     - Where `cell.isRampPortal == true`, register a ramp/slope vertical transition link in the map's climb/slope portal table (`ClimbRules` / `Levels`) between `level 0` and the ramp's rising deck cells so pawns and vehicles seamlessly path onto and off elevated highways!
     - Where `cell.isUnderDeckCover == true`, set the cell's roof/cover bit so rain wetness drops to `8%` coastal damp under decks (`astra_design/DESIGN.md`) and pawns shelter from monsoon rain.
   - Register every `HighwayPieceInstance` in the structural destruction table using its `index`, `supportIndex` (`parent < child` invariant already guaranteed!), and `maxHp` (`300` standard ramp/barrier, `600` heavy deck/pier/portal/abutment — matching `BuildingsBridges.json` and `astra_design`). When a pier reaches `0 HP`, `Sim::dropLostDecks()` cascades collapse to every piece whose `supportIndex` points to that pier and clears their deck cells from the pathfinder!

2. **State Hash & Saves**:
   - Generated highways are 100% deterministic from `(tileSeed, rulesHash)`. Store only `(seed, sparseDamageByPieceIndex)` in the save file — identical to `astra_tcr`'s sparse damage model!

---

## 3. Plugging into Unreal Engine 5 (Shared Material & Instancing Loader)

- **Textures (`highway_textures.json`)**: Uses the exact `layers` / `variantGroups` / `variantPools` JSON schema of `assets/terrain_textures.json` and `data/streets/street_textures.json`. Feed it directly into the existing `TerrainMaterials` / `StreetMaterials` commandlet to build the `UTexture2DArray` (diffuse + DirectX normal + roughness) blended by `primaryLayerId`, `secondaryLayerId`, `blendWeight`, `wetness`, `grime`, `rust`, and `overgrowth` per instance!
- **Static Meshes (`highway_props.json`)**:
  - `kit:CT_X_*` / `kit:TC_*` / `kit:UR_*` resolve directly to `/mnt/project-files/thalassa-city/kits/CT_20/pieces/*.glb`, `CT_21/pieces/*.glb`, etc.
  - `megascans:<id>` resolves directly to the local 4K Megascans folder in `megascans_catalogue.json`.
  - `new:HW_*` resolves to `/Game/Rim3D/Generated/Highways/<ID>/SM_<ID>` once modelled from [NEW_PIECES.md](file:///work/neon3/HW/out/NEW_PIECES.md).
- **Instancing**: Group `pieces` and `props` by `(meshId, damageState)` into `UInstancedStaticMeshComponent` (ISM) / `UHierarchicalInstancedStaticMeshComponent` (HISM) per tile, passing `(yawDeg, pitchDeg, rollDeg, scaleY, scaleZ)` in the instance transform and `(primaryLayerIndex, secondaryLayerIndex, blendWeight, grime, rust, wetness)` in `PerInstanceCustomData` — matching `TerrainDress` and `StreetDress`.
