# RW — Ruins and Wrecks (`colony::ruins`, Pass 2 Final) Report

## What Changed in Pass 2
1. **Confirmed architecture & integration plan** ([integration.md](file:///work/neon3/RW/out/code/integration.md)):
   - **Roads first**: `placeMapRoads` runs before `placeMapFeatures` in `Sim.cpp` so ruins strictly avoid roads.
   - **Map-gen `BuildingHoles` seeding**: every truncated wall (`heightM < 2.80 m`) emits `WallHoleSeed` records (`x, y, z, hpBefore, damage, kind`) matching `ColonySim/Holes.h` (`Holes::note`) so `UWallHoleSubsystem` renders jagged breaks/rebar on load.
   - **Multi-storey ruined shells**: added `storey_` support (`UpperFloor`, `Stairs`, `Ruin_BrokenStairs_A/B`, `Ruin_HangingSlab_Rebar`) for 2-storey `prewar_bunker` & `industrial_yard`, plus a **new 11th archetype `tenement_shell`** (3–4 storey Thalassa outskirts concrete tenement shell).
2. **Silhouette & realism overhaul across archetypes**:
   - **Colony house**: replaced isolated spiky pillars with 2-pass smoothed coherent wall runs + isolated-pillar pruning, legible window cutouts (`sill 0.92 m`, `lintel 2.18 m`), 1–2 standing triangular gable ends (`Ruin_GableTriangle_A`), collapsed roof rafters & corrugated iron fallen **inside**, and volumetric talus rubble cones (`Ruin_RubbleCone_A`) sized from missing wall volume banking right at wall breaks.
   - **Crash site**: deepened carved gouge to **1.55–2.85 m** with prominent **0.55–1.15 m ploughed soil berms** + **0.95 m front dirt prow**, hull sheared into **2–3 distinct sections** along the track (nose hull + rib-exposed `Wreck_FuselageSection_Mid` + tail/engine), wide scorched ground fan, **5–9 uprooted/snapped trees & palm trunks** at the entry, and power-law debris thinning with distance.
   - **Battlefield**: rebuilt from sparse bowls into a full combat scar with **carved zigzag trench lines**, **2–4 foxholes**, continuous **sandbag walls**, **concertina barbed wire coils**, **2–3 overlapping shell crater clusters** (7–12 craters + puddles), integrated **destroyed concrete bunker** with rebar & turret, **burnt vehicle** in no-man's-land, **spent brass casings decals**, and **age-driven tropical overgrowth**.
   - **Tropical overgrowth**: dense climbing & hanging vines on walls, tropical palm saplings & mature palms bursting through floors, **north-shaded face moss bias** (`+0.42` `northMoss`), and gnarled jungle roots **lifting & tilting broken floor slabs** (`8–22°`).
   - **Per-seed variety**: 90° plan rotations (`0/90/180/270°`), multiple plan shapes (`variantTag`: `rect_cabin`, `l_homestead`, `porch_cottage`, `t_wing`, `2f_l_bastion`, `stepped_shrine`, `4f_slab_tenement`, `u_courtyard`, etc.), varied sizes, materials, and decay states.
3. **Real Poly Haven 1K scans & tighter preview framing** ([preview.py](file:///work/neon3/RW/out/preview.py)):
   - Downloaded **55/55** Poly Haven 1K diffuse maps (`dl.polyhaven.org` -> `out/textures_cache/`) and box-projected them onto walls, floors, roofs, rubble cones, terrain, mud, scorch, and timber.
   - Framed each site tightly to **~70% of the 1024 px image** at **35° 3/4 oblique** + **1 top view** (`06_diorama_top.jpg`).
   - Created Pass 1 vs Pass 2 side-by-side comparison sheet: [pass1_vs_pass2.jpg](file:///work/neon3/RW/out/previews/pass1_vs_pass2.jpg).

## Files (all inside `/work/neon3/RW/out/`)
- Docs: [DESIGN.md](file:///work/neon3/RW/out/DESIGN.md), [NEW_PIECES.md](file:///work/neon3/RW/out/NEW_PIECES.md), [integration.md](file:///work/neon3/RW/out/code/integration.md), [REPORT.md](file:///work/neon3/RW/out/REPORT.md).
- Data: [RuinRules.json](file:///work/neon3/RW/out/data/RuinRules.json) (v2, 11 archetypes), [ruin_textures.json](file:///work/neon3/RW/out/data/ruin_textures.json), [ruin_props.json](file:///work/neon3/RW/out/data/ruin_props.json) (92 entries).
- Code (`namespace colony::ruins`, `ruinGen` prefix, C++20 `-fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Werror -Wshadow`):
  - [RuinGen.h](file:///work/neon3/RW/out/code/RuinGen.h), [RuinGen.cpp](file:///work/neon3/RW/out/code/RuinGen.cpp), [ruin_cli.cpp](file:///work/neon3/RW/out/code/ruin_cli.cpp), [tests.cpp](file:///work/neon3/RW/out/code/tests.cpp), [Makefile](file:///work/neon3/RW/out/code/Makefile).
- Previews & Texture Cache:
  - [preview.py](file:///work/neon3/RW/out/preview.py) + 55 cached Poly Haven 1K diffuse JPEGs in `out/textures_cache/`.
  - Side-by-side sheet: [pass1_vs_pass2.jpg](file:///work/neon3/RW/out/previews/pass1_vs_pass2.jpg).
  - 8 individual 1024 px renders in `out/previews/`: `01_colony_house_oblique.jpg`, `02_prewar_bunker_oblique.jpg`, `03_overgrown_temple_oblique.jpg`, `04_crash_site_oblique.jpg`, `05_battlefield_oblique.jpg`, `06_diorama_top.jpg`, `07_tenement_shell_oblique.jpg`, `08_industrial_yard_oblique.jpg` (+ JSONs and `map_512_seed42.json`).

## Asset Counts (Reused vs New)
- **Texture layers**: **78** verified photo-scanned sets across **7 `variantGroups`** (6–10 scans each) + 5 decal groups:
  - Poly Haven CC0: **47** (all 47 + 8 terrain/bark/wood scans downloaded at 1K for previewing = 55 cached)
  - Quixel Megascans (already on PC): **28**
  - ambientCG CC0: **3** | Procedural: **0**
- **Props & wreck meshes**: **92** entries in `ruin_props.json` (+18 added in Pass 2):
  - Reused existing game meshes: **40** (+`UpperFloor`, `Stairs`)
  - Reused downloaded Megascans 3D models: **37** (+12 in Pass 2: dusty concrete stairs, dead tree, palm trunks, tree debris, hanging/green vines, Alexandra/tropical palms, torn/square sandbags, wood planks)
  - New pieces to model later: **17** (11 from Pass 1 + 6 in Pass 2: `Ruin_HangingSlab_Rebar`, `Ruin_GableTriangle_A`, `Mil_BarbedWire_Coil`, `Mil_SpentCasings_Decal`, `Ruin_RubbleCone_A`, `Wreck_FuselageSection_Mid` — all documented in [NEW_PIECES.md](file:///work/neon3/RW/out/NEW_PIECES.md)).
- **Archetypes**: **11** (preserved `legacy_ruin` + 9 upgraded + new 3–4 storey `tenement_shell`).

## Build, Tests & Timings
- Compiler: `g++ 13.3.0`, `-std=c++20 -O2 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Werror -Wshadow` — **0 warnings, 0 errors**.
- Doctest suite (`./ruin_tests`): **10/10 test cases passed, 165,410/165,410 assertions passed**:
  1. Determinism (byte-identical JSON per seed; distinct across seeds)
  2. All 11 archetypes (including `TenementShell`) grounded, non-overlapping (3D `(cx, cy, storey)`), valid prop/texture IDs, BFS-walkable to non-sealed loot, valid `WallHoleSeed`s on truncated walls
  3. Legacy `MapFeatures` compatibility (`AncientWall`, 200 HP, ~68% standing)
  4. Colony house coherent runs, window openings, gable ends, rubble cones, `BuildingHoles` seeds, north-face moss bias, root-lifted tilted slabs
  5. Multi-storey shells (`TenementShell` 3–4 storeys, `PreWarBunker` & `IndustrialYard` 2 storeys: upper walls, `UpperFloor`, `Stairs`/broken stairs, hanging slabs on rebar)
  6. Crash site deep trench (`<= -1.35 m`), ploughed berms (`>= 0.45 m`), scorch fan, `>= 2` hull sections, `>= 4` snapped trees, thinning debris
  7. Battlefield zigzag trench, foxholes, sandbags, barbed wire, overlapping craters, destroyed bunker, burnt vehicle, spent casings, age-driven overgrowth delta
  8. Per-seed variety across 16 seeds (`>= 3` shapes, `>= 3` orientations, `>= 4` sizes)
  9. Surface variant variety over 512×512 grid (all 6 main surface groups use 8–10 scans, every variant `<= 25%`)
  10. Full 512×512 map scatter safety, spacing, and budget
- **Timings & instance budgets**:
  - Single showcase site (`ruin_cli`): **0.18–0.47 ms**
  - 6-site diorama (`88×88`): **1.24 ms** (228 walls, 482 floors, 9 roofs, 16 things, 582 props, 559 carves, 299 hole seeds, 6 loot hooks)
  - Full 512×512 map scatter (`tests.cpp` benchmark): **0.83 ms** (8 sites, 206 walls, 503 floors, 16 roofs, 13 things, 505 props, 285 carves, 247 hole seeds, 6 loot hooks — well under 250 ms and 4,000 prop budget).

## Visual Audit Fixes Applied During Pass 2
1. Replaced full-world `HorizonGround` slab in `preview.py` with a 4-strip perimeter apron outside `[0..tw]×[0..th]` so deep carved crash trenches (`1.55–2.85 m`) render their full scorched depth without grass clipping through the trench floor.
2. Added stairwell support validation (`stairSupport >= 4`) before spawning `Ruin_BrokenStairs_A/B` on storeys `>= 2` so upper stair flights never float when surrounding tenement walls collapse.
3. Matched talus rubble cone geometry to low-angle ~30° multi-block scree aprons textured from the site's concrete/masonry family instead of contrasting steep cones.

## Open Questions
None — all Pass 1 open questions were answered and implemented in Pass 2. Ready for ColonySim & Unreal integration.
