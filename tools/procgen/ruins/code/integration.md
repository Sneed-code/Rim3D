# Integrating `colony::ruins` into ColonySim & Unreal (Pass 2 Plan)

`RuinGen.h` and `RuinGen.cpp` are plain C++20 (`-fno-exceptions -fno-rtti`, unity-build safe with `ruinGen` prefix on all anonymous-namespace helpers, zero Unreal headers). They take plain structs (`TerrainGrid`, `RuinRules`) and emit buildable multi-level sim entities + `BuildingHoles` seeds + cosmetic `terrain_props.json`-style pieces.

## 1. Where files go in the game repo
- Header: `game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/RuinGen.h`
- Source: `game/Plugins/ColonySim/Source/ColonySim/Private/RuinGen.cpp`
- Tests: `game/Plugins/ColonySim/Tests/RuinGenTests.cpp` (from `out/code/tests.cpp`, pointing at `data/defs/Rules/RuinRules.json`, `assets/ruin_textures.json`, `assets/ruin_props.json`)
- Rules & manifests:
  - `data/defs/Rules/RuinRules.json` (from `out/data/RuinRules.json`, version 2)
  - `assets/ruin_textures.json` (from `out/data/ruin_textures.json`)
  - `assets/ruin_props.json` (from `out/data/ruin_props.json`)

## 2. Sim call order — Roads First (Confirmed Plan)

In `Sim::Sim(...)` (`game/Plugins/ColonySim/Source/ColonySim/Private/Sim.cpp` ~line 297), **`placeMapRoads(...)` runs BEFORE `placeMapFeatures(...)`** so `floors.isRoad(c)` is already populated when `TerrainGrid::roadMask_` is built and ruins/wrecks strictly avoid roads:

```cpp
if (!settings_.flatMap) {
    if (site_) {
        placeMapRoads(map_, *things_, *plants_, *floors_, site_->roadEdges,
                      splitMix64(settings_.seed ^ 0x726F6164ULL));
    }
    placeMapFeatures(map_, *things_, *plants_, *floors_, *upperFloors_, *loot_,
                     splitMix64(settings_.seed ^ 0x66656174ULL));
}
```

### Inside `placeMapFeatures(...)`
1. **Build `colony::ruins::TerrainGrid`** from `map` & `floors`:
   - `width_ = map.width()`, `height_ = map.height()`, `cellSizeM_ = 1.0f`.
   - For every cell `c = {x, y, 0}`:
     - `heights_[i] = map.groundHeight(c)`
     - `moisture_[i] = static_cast<float>(map.runoff(c)) / 255.0f`
     - `waterMask_[i] = (t == Terrain::WaterShallow || t == Terrain::WaterDeep || t == Terrain::Marsh) ? 1 : 0`
     - `roadMask_[i] = floors.isRoad(c) ? 1 : 0` (already carved by `placeMapRoads`)
     - `cliffMask_[i] = (t == Terrain::Rock || map.buildingAt(c) != kNoEntity || map.roof(c) != Roof::None) ? 1 : 0`
2. **Generate `RuinPlan`**:
   ```cpp
   colony::ruins::RuinPlan plan = colony::ruins::generateMapRuins(
       terrainGrid, ruinRules, splitMix64(seed ^ 0x72756E73ULL));
   ```
   - `LegacyRuin` is preserved as site 0 alongside the 10 rich archetypes (including 2-storey `PreWarBunker`/`IndustrialYard` and 3–4 storey Thalassa outskirts `TenementShell`).
   - Keep `SteamGeyser` placement right after, pushing each `RuinSite`'s `(centerX_, centerY_)` into `placed` so geysers keep `kMapFeatApart` (25 m) clearance.
3. **Apply `TrenchCarve` height deltas** (`site.carves_`):
   - Call `map.setGroundHeight(CellPos{tc.cellX_, tc.cellY_, 0}, map.groundHeight(...) + tc.deltaZ_)` for crash gouges (1.55–2.85 m), ploughed berms, zigzag battlefield trenches, foxholes, shell craters, and mech hollows.
   - Where `tc.scorch_ >= 0.35f`, spawn `Ash` filth (`data/defs/Filth/Filth.json`).
4. **Spawn real multi-level sim walls, `BuildingHoles` seeds, floors/`UpperFloor`, roofs & things**:
   - **Walls** (`site.walls_`):
     - Spawn at `CellPos{w.cellX_, w.cellY_, w.storey_}` with `defs.idOf("Things", w.defName_)` and `stuffId`.
     - Set `Health::hp = w.hp_`, `emplace_or_replace<Unowned>(e)`.
     - **Window openings** (`w.opening_ == WallOpeningKind::Window`): tag the wall entity with the existing window-kit opening flag (`sill = w.openingSillM_`, `lintel = w.openingLintelM_`).
     - **Seed `BuildingHoles` hits at map-gen (Confirmed Plan)**: for every `WallHoleSeed hs` in `w.holeSeeds_` (emitted on all truncated walls where `heightM_ < 2.80 m`), log directly via `ColonySim/Holes.h`:
       ```cpp
       for (const auto& hs : w.holeSeeds_) {
           colony::Holes::note(reg, e, hs.x_, hs.y_, hs.z_, hs.hpBefore_, hs.damage_,
                               static_cast<colony::HoleKind>(hs.kind_));
       }
       ```
       `UWallHoleSubsystem` immediately renders jagged masonry breaks and exposed rebar on load, and colonist repairs close holes in reverse automatically.
   - **Floors & Upper Floors** (`site.floors_`):
     - If `f.storey_ == 0`: `floors.set(CellPos{f.cellX_, f.cellY_, 0}, defs.idOf("Terrain", f.floorDef_))`; add `Rubble` filth where `!f.intact_`.
     - If `f.storey_ > 0` (`f.floorDef_ == "UpperFloor"`): call `upperFloors.lay(CellPos{f.cellX_, f.cellY_, f.storey_}, stuffId)` (or `map.setUpperFloor(c, true)`).
   - **Roofs** (`site.roofs_`): `map.setRoof(CellPos{r.cellX_, r.cellY_, r.storey_}, Roof::Constructed)`.
   - **Things** (`site.things_`):
     - Plants (`Plant_TreePalm`, `Plant_TreeCecropia`, `Plant_TreeOak`): spawn via `plants.spawn(...)`.
     - Multi-level `Stairs`: spawn at `CellPos{t.cellX_, t.cellY_, t.storey_}` with `t.yawDeg_` facing so colonists can climb ruined storeys.
     - Buildings/cover/chunks (`Column`, `Barricade`, `Sandbags`, `Bed`, `Table1x2`, `Battery`, `ChemfuelGenerator`, `Turret_Mini`, `Turret_Autocannon`, `CryptosleepCasket`, `ShipChunk`): `things.spawn(...)`, set `hp = t.hp_`, `emplace_or_replace<Unowned>(e)`.
5. **Trigger existing `LootSystem` & Ancient Danger hooks**:
   - For each `LootHook lh` (`RuinStash`, `SupplyCache`, `CargoPod`, `AncientDanger`): roll and drop via `loot.rngFor(site.seed_ ^ 0x4C4F4F54ULL, 0)`.
   - For each `DangerRoomHook dh`: register sealed vault bounds + `breachCellX/Y` with the ancient-danger tracker.
6. **Publish cosmetic `PlacedProp` instances** to `RuinDress` / `UTerrainDressSubsystem` (`32 m` chunks) and call `refreshTerrainDress()`.

## 3. Unreal Drawing (`UTerrainDressSubsystem` / `URuinDressSubsystem`)
- Shares the `InstancedStaticMeshComponent` 128 m chunking loader with `UTerrainDressSubsystem`, reading mesh paths from `assets/ruin_props.json` (92 entries).
- **Per-instance custom data packing**:
  - `CustomData[0]`: `moss` (`0..1`; walls also pass `northMoss` for north-shaded face bias)
  - `CustomData[1]`: `wet` (`0..1`)
  - `CustomData[2]`: `soot` (`0..1`)
  - `CustomData[3]`: `rust` (`0..1`)
  - `CustomData[4]`: `damagedMaterial` (`0.0 = none`, `0.5 = damaged`, `1.0 = burnt` — reuses existing vehicles, aircraft, shuttle, ship parts, and Remnant mechs with zero mesh duplication)
- **Texture arrays (`assets/ruin_textures.json`)**: packs 7 `variantGroups` (`weathered_concrete`, `broken_plaster`, `rusted_metal`, `scorched_paint`, `mossy_stone`, `cracked_tiles`, `rubble_ground`) blended across 18 m world patches.
