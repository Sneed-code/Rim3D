# FJ — Forests & Jungle Beyond Ground Cover (Pass 1 Report)

## Second pass (Claude, 2026-12-22)

- `scene_real.py` renders the generator's own output at eye level with real scans (Megascans plants and floors, Poly Haven
  trees and bark), in place of the coloured shapes of `preview.py`.
- Reviewed against photos of lowland rainforest and fixed: layered undergrowth, buttresses and roots that meet the ground,
  lianas hung between crowns, litter and dead leaves on trails, mist and light by stand.
- The generator, its rules and tests now live in the game's sim: see `docs/design/procgen.md`.

## Deliverables (all under `/work/neon3/FJ/out/`)

| File | Purpose |
|---|---|
| `out/DESIGN.md` | Ecological stand rules, 6-pass pipeline, stratification, hydrology/aspect, walkability & RimWorld parity |
| `out/NEW_PIECES.md` | 17 specialized tropical meshes to model later (4 new tree species × 2 variants + 13 cosmetic forest props); 0 procedural textures needed |
| `out/data/ForestRules.json` | All procedural tuning numbers (climate, patches, treefall gaps, walkability, 5 strata, 11 stand archetypes, 14 prop groups, 6 floor surfaces) |
| `out/data/forest_plants.json` | Sim plant manifest: 16 reused RimWorld plant defs + 8 new tropical plant defs with RimWorld-baseline stats (`Plants.json` schema) |
| `out/data/forest_props.json` | 78 cosmetic dressing prop kinds in exact `assets/terrain_props.json` schema |
| `out/data/forest_textures.json` | 6 forest-floor `variantGroups` (45 layers, `terrain_textures.json` schema) + 24 bark scans + 21 foliage/vine/litter atlases |
| `out/code/ForestGen.h`, `out/code/ForestGen.cpp` | Standalone C++20 `colony::forest` (`forestGen` prefix), no exceptions, no RTTI, `-Wall -Wextra -Wpedantic -Werror -Wshadow` |
| `out/code/forest_cli.cpp`, `out/code/tests.cpp`, `out/code/Makefile` | CLI exporter, doctest suite (6 test cases, 2,429,928 assertions), `-O3` build |
| `out/code/integration.md` | Exact integration points into `Sim`, `Plants`, `TerrainDress`, `UTerrainDressSubsystem`, `UTerrainSubsystem`, `TerrainMaterials` |
| `out/preview.py` | Blender 5.3 Cycles preview renderer (`blender -b --python preview.py -- <json> <out.jpg>`) |
| `out/previews/*.jpg` | 6 inspected 1024 px previews (`rainforest_gap_34`, `rainforest_top`, `rainforest_gap_closeup`, `mangrove_coast_34`, `cloud_forest_range_34`, `bamboo_river_34`) |

---

## Asset & Def Counts (Reused vs. New)

| Category | Reused (existing repo) | New (verified CC0 / Megascans) | New to model later (`NEW_PIECES.md`) | Total |
|---|---:|---:|---:|---:|
| **Sim plant defs** | 16 (`Plants.json`) | 4 (`Plant_Alocasia`, `Plant_Fern`, `Plant_Chokevine`, `Plant_SwampReed`) | 4 (`Plant_TreeKapok`, `Plant_TreeMangrove`, `Plant_TreeCloudLaurel`, `Plant_TreeFern`) | **24** |
| **Cosmetic dressing props** | 29 (`terrain_props.json` / `tree_art.json`) | 36 (downloaded Megascans 3D) | 13 (buttress flange, mangrove stilts, hollow stump, lianas, epiphytes, fungi/lichen) | **78** (14 groups) |
| **Forest floor texture layers** | 17 (`terrain_textures.json`) | 28 (Poly Haven CC0, ambientCG CC0, Megascans) | 0 | **45** (6 `variantGroups`, 6–8 scans each) |
| **Bark & foliage atlases** | — | 24 bark scans + 21 foliage/vine/litter atlases | 0 | **45** |
| **Stand archetypes / strata** | — | 11 stands × 5 vertical strata | — | **11 stands / 5 layers** |

---

## Build, Tests & 1 km Performance Budget

- **Compile**: `g++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -Werror -Wshadow -fno-exceptions -fno-rtti` — **0 warnings, 0 errors**.
- **Doctest**: **6 / 6 test cases passed, 2,429,928 / 2,429,928 assertions passed** (determinism, JSON manifest integrity, ground/trunk/canopy/log support & non-overlapping trunks, path & footprint clearances + BFS walkability, ecological stand rules, variety ≤ 25%, and 1 km budget).
- **1 km (1024 × 1024) Benchmark** (`full_1km`, seed 6650):
  - **Total time**: **`274.2 ms`** (budget `< 400.0 ms`):
    - Pass 1 (Site & Ecology): `78.6 ms`
    - Pass 2 (Treefall Gaps): `1.9 ms`
    - Pass 3 (Emergent / Canopy / SubCanopy): `54.4 ms`
    - Pass 4 (Understory & Ground): `67.2 ms`
    - Pass 5 (32 m Chunk Dressing): `62.5 ms`
    - Pass 6 (Floor Surfaces): `4.8 ms`
  - **Sim plants**: **`565,656`** (`Emergent = 1,002`, `Canopy = 28,030`, `SubCanopy = 44,782`, `Understory = 220,494`, `Ground = 271,348`).
  - **Solid trees**: **`56,703`** (`treeShare = 0.062 <= 0.220` walkable cap).
  - **Treefall gaps**: **`78`**.
  - **Cosmetic props**: **`238,630`** (`leaf_litter_decal = 50,020`, `trunk_moss = 44,879`, `mangrove_root = 39,212`, `understory_accent = 23,408`, `deadfall_branch = 19,523`, `liana_vine = 18,066`, `epiphyte = 14,950`, `buttress_root = 11,757`, `bracket_fungi = 7,564`, `canopy_rock = 2,911`, `bamboo_debris = 2,884`, `tree_stump = 1,717`, `fallen_log = 1,206`, `coastal_drift = 533`).
  - **Variety**: Every floor surface group max single-scan share `17.4%–23.4%` (`<= 25%`); max single prop kind `6.18%`; max single plant def `12.54%`.

---

## Visual Inspection Fixes Applied (Preview Pass 1 → Pass 2)

1. Fixed `bmesh` face-order material-index drift in `preview.py` that put stray bark triangles on broadleaf/pine crowns.
2. Enforced realistic emergent girth (`>= 0.82 m` diameter) on giant treefall gap logs and restricted `LogTop` mushrooms/moss to horizontal logs (`sizeZ <= 1.25 m`).
3. Smoothed the mangrove-mudflat to inland-soil elevation ramp in `mangrove_coast` and added a ridge camera angle in `cloud_forest_range` showcasing sunny north-facing pine needles beside mossy cloud-forest.
4. Added exact clearance checks on offset tree-anchored props (buttress roots, mangrove stilts, hanging lianas) so zero props intrude onto paths or building footprints.

---

## Open Questions for Next Pass / Integration

1. **Dynamic tree felling**: Decide whether player-felled trees should immediately convert their `ForestPiece` trunk-attachments into temporary ground debris + stump in `ForestChunk`, or simply remove attachments and leave `Plants`'s normal `WoodLog` drop.
2. **Brackish water signal in `Map`**: Currently `Map` distinguishes `Water` / `ShallowWater` / `Marsh` / `Mud` without a salinity flag; integrating `MangroveSwamp` cleanly requires a coastal/estuary brackish mask from the world tile coastline (falls back cleanly to `RiverGallery` on inland maps).
3. **Tree-crown art priority**: Among the 4 new tree species in `NEW_PIECES.md`, modelling `SM_Forest_TreeKapok` (emergent giant) and `SM_Forest_TreeMangrove` first gives the largest immediate silhouette jump in Unreal.
