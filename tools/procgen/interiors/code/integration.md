# Integration Guide: `colony::interiors` into CRASHLANDED (`ColonySim` + Unreal)

## 1. Files to copy into the game repo

1. **Sim C++20 code** (plain C++20, `-fno-exceptions -fno-rtti`, `COLONY_API`, unity-build prefix `interiorGen`):
   - `out/code/InteriorGen.h` -> `game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/InteriorGen.h`
   - `out/code/InteriorGen.cpp` -> `game/Plugins/ColonySim/Source/ColonySim/Private/InteriorGen.cpp`
   - `out/code/tests.cpp` -> `game/Plugins/ColonySim/Tests/InteriorGenTests.cpp` (register in `game/Plugins/ColonySim/CMakeLists.txt`).
2. **Rules & asset data**:
   - `out/data/InteriorRules.json` -> `data/defs/Rules/InteriorRules.json`
   - `out/data/InteriorNewDefs.json` -> `data/defs/Things/InteriorFurniture.json`
   - `out/data/interior_textures.json` -> `assets/interior_textures.json`
   - `out/data/interior_props.json` -> `assets/interior_props.json`

## 2. How `ColonySim` calls `colony::interiors`

### A. Thalassa city tiles (`astra_tcr` / `CityGen`)
- `CityGen::tile()` produces plot records (`id`, `district`, `x`, `y`, `z`, `w`, `d`, `yaw`, `type`, `storeys`, `walkable`, `era`, `footprint`) as documented in `astra_tcr/INTERFACE.md`.
- For each walkable building plot when a city tile is instantiated in `Sim` (towns step 14 / map gen):
  1. Call `colony::interiors::footprintFromThalassaPlot(ruleDb, plotId, plotJson, tileSeed, spec)`.
  2. Call `colony::interiors::InteriorPlan plan = colony::interiors::generateInterior(ruleDb, spec)`.
  3. Transform each building-local cell `(x, y, level)` into tile world coordinates using `INTERFACE.md`'s exact transform: subtract `(width/2, depth/2)`, rotate by `worldYawDeg`, add `(worldX, worldY, worldZ)`.

### B. ShopRow tenements (`ColonySim/ShopRow.h` / `Private/ShopRow.cpp`)
- After `shoprow::generate(lot, seed, grimeBias)` builds the outer shell and floor slabs:
  - Construct a `FootprintSpec` directly from `shoprow::Building`:
    - `width = b.lot.width`, `depth = b.lot.depth`, `storeys = std::min(b.lot.storeys, 4)`
    - `partyLeft = !b.lot.openLeft`, `partyRight = !b.lot.openRight`
    - `buildingType = "shop_general"` (ground shops + upper flats) or `"tenement_flat"`
    - `wealth = (b.grime > 0.65f) ? WealthTier::Poor : WealthTier::Middle`
  - Call `generateInterior(ruleDb, spec)` to populate interior partitions, doors, shop counters/gondolas on level 0, and flats on levels 1..3.

### C. Preset buildings, town buildings & ruins (`Blueprints.h`, `MapGen`, `OtherMapRules`)
- Any rectangular or masked building shell (town planner plots, ruin footprints on colony/encounter maps) fills `FootprintSpec` (optionally setting `cellMask` for L-shaped/courtyard ruins and `state = BuildingState::Abandoned` or `BuildingState::Looted`).
- Call `generateInterior(ruleDb, spec)` once at map/site generation time.

## 3. Committing `InteriorPlan` into live `Sim` systems

Walk the returned `InteriorPlan` in order:

1. **Walls, doors, windows (`Map`, `Things`, `Doors`)**:
   - For each `LevelGrid` cell `(x, y)` on `level`:
     - `CellKind::OuterWall` / `InnerWall`: spawn `Wall` (or skip `OuterWall` when filling an already-built `ShopRow` or Thalassa shell!).
     - `CellKind::Door`: look up matching `OpeningRecord`; if `!missingLeaf`, spawn `op.defName` (`Door`, `Autodoor`, or `GlassDoor`) via `Things::spawnBuilding`. If `missingLeaf`, leave the cell open floor (doorframe torn off in ruins).
     - `CellKind::Window`: spawn `Wall` + apply window opening (existing `WindowTool` / `Map::setWindow` API).
2. **Floors (`Floors::setFloor`)**:
   - For each `RoomRecord`, lay `room.floorDef` (`WoodFloor`, `StoneTile`, `Carpet`, `SterileTile`, `SmoothedStone`, `Flagstone`) across every cell belonging to `room.id`.
3. **Real furniture things (`Things::spawnBuilding`)**:
   - For every `PlacedPiece` with `mount == Floor | Wall | Ceiling | Rug` and `source != "new_clutter"`:
     - Spawn `p.defName` at `(p.cellX, p.cellY, p.level)` with rotation `p.yawDeg` and initial HP `p.hp`.
     - If `p.storedItems` is non-empty, spawn each `StoredStack` (`ss.itemDefName`, `ss.count`) at the storage piece's cell (`Things::spawnItem`), letting shelf storage (`storageStacksPerCell` / `Slot01..N`) hold and render the real items.
4. **Filth (`Filth::add`)**:
   - For each `FilthRecord`, call `sim.filth().add({f.x, f.y, f.level}, f.defName, f.thickness)`.
5. **Cosmetic clutter, surface blends & wear decals (Unreal bridge / `Snapshot`)**:
   - Pieces with `mount == Tabletop` or `category == "ruin_clutter"`, `RoomRecord::floorSurface` / `wallSurface` scan-blend weights, and `WearDecalRecord`s are passed in the building's static dressing list (seeded from `spec.seed`, zero per-tick sim cost, identical to `TerrainDress` / `ShopRow` attachments).
6. **Rooms & RoomStats (`Rooms::update`, `RoomStats::step`)**:
   - After spawning all walls, doors, floors, furniture, items, and filth, call `sim.rooms().update()` once; `Rooms` automatically roofs enclosed rooms and `RoomStats` computes live beauty/space/wealth/cleanliness/impressiveness matching `RoomRecord::stats`.

## 4. Unreal-side wiring

- **Textures (`assets/interior_textures.json`)**: extend `USurfaceMaterialsCommandlet` (same loader as `assets/terrain_textures.json`) to pack each `variantGroup` (8–10 2K scans) into a texture array (`Color` + `NormalDX` + `ORM`), driven per-room by `primaryLayerId`, `secondaryLayerId`, `secondaryWeight`, `tint`, and `grime`.
- **Props & Clutter (`assets/interior_props.json`)**: existing `ThingDefs` draw through `UBuildingSubsystem` as usual; `pending_TC_18` IDs map to TC_18 GLBs once delivered (`TC_Evidence`, `TC_ArmRack`, `TC_Exam`, `TC_Dispensary`, `TC_Archive`, `TC_BenchSeat`); `Tabletop` clutter and `WearDecal`s instance via HISM/decal pool per building.
- **Saves**: deterministic by seed (`FootprintSpec` + live sim `Things`/`Filth` damage deltas); no extra save section needed for furniture, and cosmetic clutter/decals regenerate byte-identically on load from `(spec.seed, buildingId)`.
