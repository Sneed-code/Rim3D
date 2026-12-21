# Integrating `colony::ruins` into ColonySim & Unreal

`RuinGen.h` and `RuinGen.cpp` are plain C++20 (`-fno-exceptions -fno-rtti`, unity-build safe with `ruinGen` prefix on all anonymous-namespace helpers, zero Unreal headers). They take plain structs (`TerrainGrid`, `RuinRules`) and emit buildable sim entities + cosmetic `terrain_props.json`-style pieces.

## 1. Where files go in the game repo
- Header: `game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/RuinGen.h`
- Source: `game/Plugins/ColonySim/Source/ColonySim/Private/RuinGen.cpp`
- Tests: `game/Plugins/ColonySim/Tests/RuinGenTests.cpp` (copy from `out/code/tests.cpp`, point data paths at `data/defs/Rules/RuinRules.json`, `assets/ruin_textures.json`, `assets/ruin_props.json`)
- Rules & manifests:
  - `data/defs/Rules/RuinRules.json` (from `out/data/RuinRules.json`)
  - `assets/ruin_textures.json` (from `out/data/ruin_textures.json`)
  - `assets/ruin_props.json` (from `out/data/ruin_props.json`)

## 2. Sim call site (`MapFeatures.cpp` & `Sim.cpp`)

Currently `Sim::Sim(...)` in `game/Plugins/ColonySim/Source/ColonySim/Private/Sim.cpp` (~line 297) runs:
```cpp
if (!settings_.flatMap) {
    placeMapFeatures(map_, *things_, splitMix64(settings_.seed ^ 0x66656174ULL));
    if (site_) {
        placeMapRoads(map_, *things_, *plants_, *floors_, site_->roadEdges,
                      splitMix64(settings_.seed ^ 0x726F6164ULL));
    }
}
```

### Recommended order change
Run `placeMapRoads(...)` **before** `placeMapFeatures(...)` (or pass the road mask into `placeMapFeatures`) so `TerrainGrid::roadMask_` is populated and ruins/wrecks never land on roads.

### Inside `placeMapFeatures(Map& map, Things& things, Floors& floors, LootSystem& loot, uint64_t seed)`
1. **Build `colony::ruins::TerrainGrid`** from `map`:
   - `width_ = map.width()`, `height_ = map.height()`, `cellSizeM_ = 1.0f`.
   - For every cell `c = {x, y, 0}`:
     - `heights_[i] = map.groundHeight(c)`
     - `moisture_[i] = static_cast<float>(map.runoff(c)) / 255.0f`
     - `waterMask_[i] = (t == Terrain::WaterShallow || t == Terrain::WaterDeep || t == Terrain::Marsh) ? 1 : 0`
     - `roadMask_[i] = floors.isRoad(c) ? 1 : 0`
     - `cliffMask_[i] = (t == Terrain::Rock || map.buildingAt(c) != kNoEntity || map.roof(c) != Roof::None) ? 1 : 0`
2. **Generate `RuinPlan`**:
   ```cpp
   colony::ruins::RuinPlan plan = colony::ruins::generateMapRuins(
       terrainGrid, ruinRules, splitMix64(seed ^ 0x72756E73ULL));
   ```
   - `LegacyRuin` is automatically included as site 0 (preserving `MapFeatures.cpp`'s 68% standing `AncientWall` outline style) alongside the 9 new ruin & wreck archetypes.
   - Keep `SteamGeyser` placement right after, pushing each `RuinSite`'s `(centerX_, centerY_)` into `placed` so geysers keep `kMapFeatApart` (25 m) clearance from every ruin and wreck.
3. **Apply `TrenchCarve` height deltas** (`site.carves_`):
   - Call `map.setGroundHeight(CellPos{tc.cellX_, tc.cellY_, 0}, map.groundHeight(...) + tc.deltaZ_)`.
   - Where `tc.scorch_ >= 0.4f`, spawn `Ash` filth (`data/defs/Filth/Filth.json`) on that cell.
4. **Spawn real sim walls, floors, roofs & things**:
   - **Walls** (`site.walls_`): `things.spawn(defs.idOf("Things", w.defName_), CellPos{w.cellX_, w.cellY_, 0}, stuffId)`. Set `Health::hp = w.hp_`, `emplace_or_replace<Unowned>(e)`. For truncated walls (`w.heightM_ < 2.8f`), log an initial top-edge `BuildingHoles` hit (`ColonySim/Holes.h`) so `UWallHoleSubsystem` / `WallFracture` draws the jagged broken silhouette and exposed rebar automatically!
   - **Floors** (`site.floors_`): `floors.set(CellPos{f.cellX_, f.cellY_, 0}, defs.idOf("Terrain", f.floorDef_))`. For `!f.intact_`, add 1-2 layers of `Rubble` filth (`data/defs/Filth/Filth.json`).
   - **Roofs** (`site.roofs_`): `map.setRoof(CellPos{r.cellX_, r.cellY_, 0}, Roof::Constructed)`.
   - **Things** (`site.things_`):
     - Plants (`Plant_TreeOak`, `Plant_TreeCecropia`, `Plant_TreePalm`): spawn via `plants.spawn(...)` so they behave as real harvestable trees growing through ruined floors.
     - Buildings/cover/chunks (`Column`, `Barricade`, `Sandbags`, `Bed`, `Table1x2`, `Battery`, `ChemfuelGenerator`, `Turret_Mini`, `Turret_Autocannon`, `CryptosleepCasket`, `ShipChunk`): `things.spawn(...)`, set `hp = t.hp_`, `emplace_or_replace<Unowned>(e)`.
5. **Trigger existing `LootSystem` & Ancient Danger hooks**:
   - For each `LootHook lh` (`RuinStash`, `SupplyCache`, `CargoPod`, `AncientDanger`):
     ```cpp
     Rng lRng = loot.rngFor(site.seed_ ^ 0x4C4F4F54ULL, 0);
     auto items = loot.roll(lh.lootTable_, lh.pointsHint_, lRng);
     loot.drop(items, CellPos{lh.cellX_, lh.cellY_, 0});
     ```
   - For each `DangerRoomHook dh`: register the sealed room bounds with the narrator/ancient-danger tracker so breaching `breachCellX/Y` opens the cryptosleep caskets and wakes sleeping defenders (Remnant / old crews / chitinids).
6. **Publish cosmetic `PlacedProp` instances to `TerrainDress` / `UTerrainDressSubsystem`**:
   - Store `plan`'s `PlacedProp` list in a `RuinDress` chunk cache mirroring `TerrainDress` (`32 m` chunks, `chunkVersion(cx, cy)`).
   - Call `refreshTerrainDress()` (already called at `Sim.cpp:320`) so terrain rock/grass dressing respects the carved trenches and new ruin walls.

## 3. Unreal Drawing (`UTerrainDressSubsystem` / `URuinDressSubsystem`)
- Shares the exact same `InstancedStaticMeshComponent` 128 m chunking loader as `UTerrainDressSubsystem` (`docs/design/terrain-rules.md`), reading mesh paths from `assets/ruin_props.json`.
- **Per-instance custom data packing** (matching existing `M_RockPBR` / `WetLook` convention):
  - `CustomData[0]`: `moss` (`0..1`)
  - `CustomData[1]`: `wet` (`0..1`)
  - `CustomData[2]`: `soot` (`0..1`, darkens albedo + raises roughness for scorch/fire trails)
  - `CustomData[3]`: `rust` (`0..1`, drives oxidized metal blend)
  - `CustomData[4]`: `damagedMaterial` flag (`0.0 = none`, `0.5 = damaged`, `1.0 = burnt`) — allows existing vehicle/aircraft/shuttle/ship/mech models (`Vehicle_Technical`, `Gunship_Kestrel`, `Shuttle_VTOL`, `Mech_Centroid`, etc.) to render as charred, rusted wrecks with zero mesh duplication!
- **Texture arrays (`assets/ruin_textures.json`)**:
  - Run the same commandlet pattern as `TerrainMaterials` to pack each `variantGroup` (`weathered_concrete`, `broken_plaster`, `rusted_metal`, `scorched_paint`, `mossy_stone`, `cracked_tiles`, `rubble_ground`) into colour + normal texture arrays sampled over 18 m world patches.
