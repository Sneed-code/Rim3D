# CV — Caves & Mines (Pass 2 Final Report)

## Pass 2 Fixes Delivered (vs Pass 1 Review)

1. **Cutaway & Eye-Level Interior Previews (`out/preview.py`, `out/previews/`)**:
   - Replaced Pass 1's exterior grey-slab-only views with geological section cutaways (`01_karst_eroded_cutaway.jpg`, `02_mine_quarry_cutaway.jpg`), intact eroded range exterior (`11_eroded_range_exterior.jpg`), cliff-foot mine exterior (`03_mine_exterior_spoil_vent.jpg`), and **7 eye-level interior & cenote renders**:
     - Natural karst tunnel (`04_interior_tunnel.jpg`)
     - Chamber with stalactites, travertine flowstone, and cave pool (`05_interior_chamber_pool.jpg`)
     - Skylight shaft with sunbeam and tropical ferns (`06_interior_skylight.jpg`)
     - Cenote from the rim (`07_cenote_from_rim.jpg`) and from the water looking up (`08_cenote_from_water.jpg`)
     - Working mine adit with 1.5 m timber sets, rails, ore cart, glowing 2400 K lamps, and ventilation shaft daylight (`09_interior_mine_adit.jpg`)
     - Abandoned mine collapsed section with roof-fall rubble cone and snapped timbers (`10_interior_mine_collapse.jpg`)
   - Interior renders use our `CaveRules.json` lighting/fog rules (emissive 2400 K mine lamps, skylight downward spot + beam cone, crystal/hive glow, Cycles Mist Pass dark cave fog + Fog Glow bloom).
   - Built side-by-side comparison sheet [`out/previews/pass1_vs_pass2.jpg`](file:///work/neon3/CV/out/previews/pass1_vs_pass2.jpg).
2. **Real Eroded Mountain Ranges (`TerrainShape` + `simrun --dress-json`)**:
   - Added `colony::caves::loadDressJson(...)` in `CaveGen.h/.cpp` and `--dress-json <file>` in `cavegen_cli` to ingest real `simrun --dress-json` map exports directly (verified by doctest round-trip).
   - Ported `Map.cpp` (`mapGenMountainField`, `raiseMountains`) and `TerrainShape.cpp` (`shapeTerrain` D8 drainage runoff, buttress ribs, ridge convexity, spur folds, channel cuts, talus aprons, crest smoothing) into `cavegen_cli.cpp` so standalone scenarios generate 6–60 m eroded tropical mountain ranges instead of flat-topped blocks.
   - Enforced cliff-foot / lowland-apron entrance siting (`naturalMinCliffHeightM = 5.5 m`, `entranceMaxGroundStepM = 2.2 m`) so entrances sit at cliff feet, river gorge exits, sea cliffs, and sinkholes—never on flat tops.
3. **Tunnel Wall Noise & Rock Kit Lining (`assets/rock_kit.json`)**:
   - Wired 11 additional existing `assets/rock_kit.json` meshes (`Cliff_Face_4m_A/B/C`, `Cliff_Face_1m_A/B`, `Cliff_Corner_Outer`, `Cliff_Corner_Inner`, `Cliff_Foot_A/B`, `Cliff_Lip_A/B`) into `cave_props.json` and `CaveRules.json` (`wallDressing`).
   - Added spatially coherent wall noise (`wallNoiseSpanM = 5.5 m`, jitter, yaw/lean/scale variation) plus automatic 90° concave/convex voxel staircase corner breaking (`Cliff_Corner_Inner`/`Cliff_Corner_Outer`) and wall toes/lips.
4. **Mine Upgrades**:
   - **Volume-sized spoil heaps**: Computed from excavated rock volume (`carvedCells * driftHeightM`) × `1.35` swell × `0.30` retained share solved for a `32°` repose cone (`R = 2.2..6.2 m`), raising actual graded `RoughStone`/`CaveRubble` terrain mounds plus volume-scaled `MS_Rubble_Pile_A` and `5` rock chunks per `100 m³`.
   - **Collapsed section with rubble cone**: `Mine_Collapse_RubbleCone` (`2.4–3.3 m` tall) choking collapsed abandoned drifts with flanking boulders and tilted `Mine_TimberSet_Damaged` timbers.
   - **Rail spurs**: Added `Mine_Rail_Switch` turnout switches feeding both interior cross-cut spurs and exterior dump spurs (`4.5–8.5 m`) leading out to the spoil heap with end bumpers and ore carts.
   - **Ventilation shafts**: Deep drifts (`>= 16 m`) punch `CaveZone::MineVentShaft` (`Roof::None`, radius `1.15 m`) through the mountain with a surface `Mine_VentShaft_Collar` (`PropAnchor::RockTop`), interior `WoodenLadder`, and pale daylight down-shaft light.
5. **Real 1K Photo-Scan Colours (`out/textures/`)**:
   - Downloaded **19 real 1K CC0 Poly Haven diffuse maps** (`out/textures/*_diff_1k.jpg` + `scan_manifest.json`) covering all 8 cave/mine surface groups plus exterior forest soil and coastal sand, applied via box-projected world-space PBR materials + bump in `out/preview.py`.

## Files Updated / Created (all inside `/work/neon3/CV/out/`)

- **Rules & Data**:
  - `out/data/CaveRules.json` — RimWorld `GenStep_Caves` baseline, cliff-foot siting, `wallDressing` rock-kit & noise rules, tropical karst, upgraded mines (spoil volume physics, collapse cones, rail spurs, ventilation shafts), quarries, dressing, lighting/fog, and surface variant blending. Zero hard-coded gameplay numbers in C++.
  - `out/data/cave_textures.json` — 60 photo-scanned layers across 8 surface groups (`assets/terrain_textures.json` schema).
  - `out/data/cave_props.json` — 88 prop kinds (`assets/terrain_props.json` schema).
  - `out/textures/` — 19 downloaded 1K Poly Haven diffuse textures + `scan_manifest.json` with measured linear/sRGB scan colours.
- **Code (`namespace colony::caves`, `caveGen` unity-build prefix)**:
  - `out/code/CaveGen.h` & `out/code/CaveGen.cpp` — C++20 6-pass deterministic generator + `loadDressJson` + `dressMinedCell`.
  - `out/code/cavegen_cli.cpp` — CLI with `TerrainShape`-eroded mountain range scenarios + `--dress-json FILE` mode.
  - `out/code/tests.cpp` — 9 doctest test cases (141,067 assertions).
  - `out/code/Makefile` & `out/code/integration.md`.
- **Docs & Previews**:
  - `out/DESIGN.md`, `out/NEW_PIECES.md`, `out/REPORT.md`.
  - `out/preview.py` — Blender 5.3 headless Cycles renderer with 11 modes (eroded exterior, section cutaways, eye-level cave/mine/cenote interiors, 1K scan PBR textures, Cycles Mist Pass fog + Fog Glow bloom).
  - `out/previews/` — 5 scenario JSONs, 11 inspected 1024×768 JPEG renders (`01`..`11`), and `pass1_vs_pass2.jpg`.

## Asset Counts (Reused vs New)

- **Texture layers (`cave_textures.json`)**: **60 total** across **8 surface groups** (`cave_mud` 8, `wet_limestone` 8, `flowstone` 7, `cave_basalt` 7, `guano` 8, `mine_timber` 7, `rusty_rails` 7, `cave_rubble` 8):
  - **11 reused** existing layers from `assets/terrain_textures.json`
  - **49 newly wired photo-scanned sets** (33 Poly Haven CC0 + 16 downloaded Quixel Megascans; **19 downloaded at 1K** in `out/textures/` for previews)
  - **0 procedural textures**
- **Prop kinds (`cave_props.json`)**: **88 total** (+14 vs Pass 1):
  - **50 reused** existing Rim3D meshes (`rock_kit.json` **19** [+11], `terrain_props.json` 11, `Hives.json`/`codex_art.json` brood mounds 9, `codex_art.json` lamps/chunks/tools/ladder 11)
  - **15 newly wired** locally downloaded Quixel Megascans 3D models
  - **23 new bespoke pieces** to model later (11 speleothems/formations + 12 mine pieces [+3: `Mine_Rail_Switch`, `Mine_Collapse_RubbleCone`, `Mine_VentShaft_Collar`], listed in `out/NEW_PIECES.md`; 0 living creatures)

## Build, Test Results & Timings

- **Compiler**: `g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -Wshadow -fno-exceptions -fno-rtti -O2` — **0 warnings, 0 errors**.
- **Doctest (`./cavegen_tests`)**: **9 / 9 test cases passed, 141,067 / 141,067 assertions passed**:
  - JSON integrity (every rule, prop, rock-kit wall/corner piece, Pass 2 mine piece, hive prop, and texture scan verified)
  - Byte-identical determinism across repeated runs
  - Karst mountains, river/waterfall non-interference, 100% roof support compliance (`<= 6.9 m`), BFS reachability, rock-kit tunnel wall lining & corner breaking
  - Mines (working & abandoned), 1.5 m timber sets, rails, carts, headframes, quarries, volume-sized spoil heaps, collapse rubble cones, rail spurs, and ventilation shafts with mountain-top collars (`PropAnchor::RockTop` grounding)
  - Coastal sea caves & cenotes
  - 3D non-overlap & strict ceiling/floor grounding checks across all 88 prop kinds
  - Texture variety: no single variant exceeds 25% share over any large cave surface group
  - Player mining reuse (`dressMinedCell`) deterministic and updates 32 m chunk versions
  - `simrun --dress-json` loader round-trip & invariant validation
  - `256×256` performance & instance budget benchmark
- **Timings & Instance Budgets**:
  - `128×128` eroded-range scenarios (`karst_mountain`, `abandoned_mine`, `working_mine_quarry`, `river_waterfall_cave`, `coastal_cenote`): **2.88–5.56 ms** per map, **706–1,287 carved cells**, **1,461–1,701 prop instances** (including rock-kit wall lining & corners), **7–19 lights**, **7–8 fog volumes**, **0–3 Chitinid hive spots**.
  - `256×256` benchmark (`seed=777`): **7.37–9.98 ms**, 1,902 carved cells, 13 features, 2,661 pieces (880 `tunnel_wall`, 518 `tunnel_corner`, 337 `tunnel_foot`, 77 `tunnel_lip`, 319 `stalactite`, 67 `stalagmite`, 82 `flowstone`, 112 `wet_wall`), 26 lights, 8 fog volumes, 1 hive spot.

## Open Questions for Integration

1. **Structural columns vs `RoofCollapse`**: Should `Cave_Flowstone_Column` and `Mine_TimberSet_Intact` register as lightweight `Column` buildings (`holdsRoof: true`, minable for tactical cave-ins), or as a roof-support flag directly on `Map`?
2. **Mine cart & rail gameplay**: Should narrow-gauge rails + switches remain cosmetic/walk-speed-bonus terrain dress, or give colonists a hauling speed multiplier (e.g. `1.25×`) on mine tracks?
3. **Ventilation shaft gameplay**: Should `Mine_VentShaft_Collar` / `MineVentShaft` cells equalize underground mine temperature/air quality with the exterior climate (and serve as an alternate roof-drop raid/egress point)?
4. **World-tile cave toggle**: Should RimWorld's per-world-tile "Has Caves" flag gate `colony::caves::generate` while abandoned mines & quarries spawn on any hilly/mountainous tile?
