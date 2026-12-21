# CV — Caves & Mines (Pass 1) Report

## Files Created (all inside `/work/neon3/CV/out/`)

- **Rules & Data**:
  - `out/data/CaveRules.json` — all RimWorld `GenStep_Caves` baseline constants (`minRockClusterCells = 300`, `tunnelsPerRockCells = 3000`, `branchChancePerStep = 0.10`, `roofSupportRadiusM = 6.9`, `ceilingHeightM = 4.0`), tropical karst (cenotes, river caves, sea caves, collapsed entrances, skylights), mines (working/abandoned adits, `1.5 m` timber sets & rails, carts, lamps, collapses, spoil heaps, headframes), quarries, cave dressing, player-mining reuse, Unreal lighting/fog, and surface variant blending. Zero hard-coded gameplay numbers in C++.
  - `out/data/cave_textures.json` — exact `assets/terrain_textures.json` schema (`layers`, `variantGroups`, `variantPools`).
  - `out/data/cave_props.json` — exact `assets/terrain_props.json` schema (`props` with sizes, anchors, walkability, light emitters, mesh paths).
- **Code (`namespace colony::caves`, `caveGen` unity-build prefix)**:
  - `out/code/CaveGen.h` & `out/code/CaveGen.cpp` — standalone C++20 6-pass seeded generator (`colony::Rng`, independent stream per pass, no exceptions, no RTTI, `-Wall -Wextra -Wpedantic -Werror -Wshadow`), 32 m chunk output matching `TerrainDress`, plus `dressMinedCell` for player mining reuse.
  - `out/code/cavegen_cli.cpp` — CLI generating 5 realistic tropical mountain/mine/karst scenarios to JSON.
  - `out/code/tests.cpp` — doctest suite (8 test cases, 40,579 assertions).
  - `out/code/Makefile` — builds `CaveGen.o`, `cavegen_cli`, and `cavegen_tests`.
  - `out/code/integration.md` — exact Rim3D sim & Unreal wiring guide (`Map.cpp`, `Sim.cpp`, `Mineables.cpp`, `MapFeatures.cpp`, `RoofCollapse.cpp`, `TerrainDress`, `UTerrainDressSubsystem`, `UCaveLightingSubsystem`).
- **Docs & Previews**:
  - `out/DESIGN.md` — full procedural rules, RimWorld baselines, karst & mine systems, lighting/fog spec, texture & prop tables.
  - `out/NEW_PIECES.md` — 20 bespoke pieces to model later (sizes, anchors, look, 1-line briefs; zero living creatures).
  - `out/preview.py` — Blender 5.3 headless Cycles renderer (`three_quarter`, `top`, `close`).
  - `out/previews/` — 5 scenario JSONs + 6 inspected 1024×768 JPEG renders (`01_karst_3q.jpg` .. `06_coastal_cenote_3q.jpg`).

## Asset Counts (Reused vs New)

- **Texture layers (`cave_textures.json`)**: **60 total** across **8 surface groups** (`cave_mud` 8, `wet_limestone` 8, `flowstone` 7, `cave_basalt` 7, `guano` 8, `mine_timber` 7, `rusty_rails` 7, `cave_rubble` 8):
  - **11 reused** existing layers from `assets/terrain_textures.json`
  - **49 newly wired photo-scanned sets** (33 verified CC0 Poly Haven + 16 locally downloaded Quixel Megascans)
  - **0 procedural textures**
- **Prop kinds (`cave_props.json`)**: **74 total**:
  - **39 reused** existing Rim3D meshes (`rock_kit.json` 8, `terrain_props.json` 11, `Hives.json`/`codex_art.json` brood mounds 9, `codex_art.json` lamps/chunks/tools/ladder 11)
  - **15 newly wired** locally downloaded Quixel Megascans 3D models (`Quarry Cliff`, `Limestone Rubble/Rocks`, `Rusty/Wooden Barrels`, `Wooden Crates/Pallet`, `Cable Reel`, `Rubble Pile`, `Leakage`/`Mud Stain` decals)
  - **20 new bespoke pieces** to model later (11 speleothems/formations + 9 mine timber/rail/cart/headframe/lantern pieces, listed in `out/NEW_PIECES.md`; 0 living creatures)

## Build, Test Results & Timings

- **Compiler**: `g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -Wshadow -fno-exceptions -fno-rtti -O2` — **0 warnings, 0 errors**.
- **Doctest (`./cavegen_tests`)**: **8 / 8 test cases passed, 40,579 / 40,579 assertions passed**:
  - JSON integrity (every rule, prop, hive prop, and texture scan verified)
  - Byte-identical determinism across repeated runs
  - Zero river or waterfall interference
  - 100% roof support compliance (`<= 6.9 m` to rock or flowstone/timber support on every `Roof::Thick` cell)
  - 100% BFS reachability from open exterior ground to every cave, mine, cenote, river/sea cave, and quarry entrance
  - Zero overlaps among blocking props; zero floating/sunk pieces; ceiling pieces strictly under `Roof::Thick` flush at `4.0 m` with `>= 1.85 m` floor clearance; interior wall decals strictly `<= 4.0 m` ceiling height
  - Texture variety: no single variant exceeds 25% dominant share over any large cave surface group
  - Player mining reuse (`dressMinedCell`) deterministic and updates 32 m chunk versions
- **Timings & Instance Budgets**:
  - `128×128` scenarios (`karst_mountain`, `abandoned_mine`, `working_mine_quarry`, `river_waterfall_cave`, `coastal_cenote`): **3.58–5.14 ms** per map, **581–1,535 carved cells**, **330–696 prop instances**, **6–23 lights**, **6–7 fog volumes**, **0–3 Chitinid hive spots**.
  - `256×256` benchmark (`seed=777`): **11.39 ms**, 2,033 carved cells, 13 features, 763 pieces, 25 lights, 8 fog volumes.

## Visual Inspection Fixes Applied

Inspecting the initial Blender renders caught and resolved 4 issues:
1. `MS_Leakage_Decal_A` had imported `20 m` height from Megascans catalogue metadata, creating vertical spikes above the mountain; clamped to `2.4 m` in `cave_props.json` and added a strict `<= ceilingHeightM` regression check in `tests.cpp`.
2. Snapped the CLI test waterfall lip directly onto the mountain cliff edge so the falling sheet connects cleanly to its plunge pool.
3. Replaced the full-map backdrop plane in `preview.py` (which occluded recessed water at `13.2 m`) with 4 exterior border strips so rivers, cenotes, waterfall pools, and coastal sea caves render uncovered.
4. Tuned AgX exposure (`-2.5`), rock cutaway caps, and headframe cross-bracing for clear visual inspection across all 6 renders.

## Open Questions for Integration / Pass 2

1. **Structural columns vs `RoofCollapse`**: Should `Cave_Flowstone_Column` and `Mine_TimberSet_Intact` register as lightweight `Column` buildings (`holdsRoof: true`, minable by the player for tactical cave-ins), or as a roof-support flag directly on `Map`?
2. **Mine cart & rail gameplay**: Should narrow-gauge rails remain cosmetic/walk-speed-bonus terrain dress for Pass 1, or give colonists a hauling speed multiplier (e.g. `1.25x`) on mine tracks in Pass 2?
3. **World-tile cave toggle**: Should RimWorld's per-world-tile "Has Caves" flag gate `colony::caves::generate` (defaulting on for large hills / mountainous / tropical karst tiles), while abandoned mines & quarries spawn on any hilly/mountainous tile?
4. **Multi-level shafts**: Should `Mine_Headframe` vertical shafts stay decorative landmarks in Pass 1 or link to an underground `level = -1` deep-mining layer once levels expand below `0`?
