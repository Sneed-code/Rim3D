# RW — Ruins and Wrecks (`colony::ruins`, Pass 1) Report

## Files Created (all inside `/work/neon3/RW/out/`)
- Docs:
  - [DESIGN.md](file:///work/neon3/RW/out/DESIGN.md) — rules, 10 archetypes, 4 eras, 7 RimWorld materials, load-path collapse, weathering, overgrowth, crash trench geometry.
  - [NEW_PIECES.md](file:///work/neon3/RW/out/NEW_PIECES.md) — 11 new wreck/ruin meshes needed (sizes, look, 1-line briefs) + inventory of 63 reused meshes.
  - [integration.md](file:///work/neon3/RW/out/code/integration.md) — exact hooks into `MapFeatures.cpp`, `Sim.cpp`, `LootSystem`, `Holes.h`, `TerrainDress`, and Unreal `CustomData` flags.
- Data:
  - [RuinRules.json](file:///work/neon3/RW/out/data/RuinRules.json) — all placement, RimWorld HP baselines, era, material, collapse, weathering, crash/vehicle/mech/battlefield rules, and 10 archetypes (no hard-coded numbers in C++).
  - [ruin_textures.json](file:///work/neon3/RW/out/data/ruin_textures.json) — `terrain_textures.json`-compatible schema (`patchMetres: 18`).
  - [ruin_props.json](file:///work/neon3/RW/out/data/ruin_props.json) — `terrain_props.json`-compatible schema with `damagedMaterial` (`none` / `damaged` / `burnt`) flags.
- Code (`namespace colony::ruins`, `ruinGen` unity-build prefix, C++20, `-fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Werror -Wshadow`):
  - [RuinGen.h](file:///work/neon3/RW/out/code/RuinGen.h), [RuinGen.cpp](file:///work/neon3/RW/out/code/RuinGen.cpp), [ruin_cli.cpp](file:///work/neon3/RW/out/code/ruin_cli.cpp), [tests.cpp](file:///work/neon3/RW/out/code/tests.cpp), [Makefile](file:///work/neon3/RW/out/code/Makefile).
- Previews:
  - [preview.py](file:///work/neon3/RW/out/preview.py) — Blender 5.3 Cycles renderer (deformed terrain + trenches/craters, 1024 px, 32 samples, sun + sky).
  - 6 renders in `out/previews/`: `01_colony_house_oblique.jpg`, `02_prewar_bunker_oblique.jpg`, `03_overgrown_temple_oblique.jpg`, `04_crash_site_oblique.jpg`, `05_battlefield_oblique.jpg`, `06_diorama_top.jpg` (+ JSON inputs and `map_512_seed42.json`).

## Asset Counts (Reused vs New)
- **Texture layers**: **78** total verified scans across **7** `variantGroups` (6–10 scans per surface) + 5 decal overlay groups (`cracks`, `leaks`, `oil_soot`, `rust`, `mud_drifts`):
  - Poly Haven CC0: **47** (all verified in `polyhaven_index.json`)
  - Quixel Megascans (already on PC): **28** (all verified in `megascans_catalogue.json`)
  - ambientCG CC0: **3** (`PaintedMetal004`, `PaintedMetal012`, `Metal041A`)
  - Procedural textures: **0** (per-instance custom data handles moss/wet/soot/rust blending on top of scans)
- **Props & wreck meshes**: **74** entries in `ruin_props.json`:
  - Reused existing game meshes: **38** (vehicles, aircraft, `Shuttle_VTOL`, `TitleWreck*`, ship parts, pods, 7 Remnant mechs, wall kits/chunks/cover/trees/terrain plants — wrecks reuse existing meshes via `damagedMaterial: "burnt"`/`"damaged"`)
  - Reused downloaded Megascans 3D models: **25** (rubble piles, brick/concrete/asphalt/limestone debris, broken barriers, rusty barrels, pipes, scaffolding, trench sandbags/crates, temple roots, ivy, moss)
  - New pieces to model later: **11** (documented in `NEW_PIECES.md`)
- **Archetypes**: **10** (1 preserved legacy `MapFeatures` style `legacy_ruin` + 9 new: `colony_house`, `prewar_bunker`, `overgrown_temple`, `industrial_yard`, `derelict_outpost`, `crash_site`, `vehicle_wreck`, `mech_wreck`, `battlefield_remnant`).

## Build, Tests & Timings
- Compiler: `g++ 13.3.0`, `-std=c++20 -O2 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Werror -Wshadow` — **0 warnings, 0 errors**.
- Doctest suite (`./ruin_tests`): **7/7 test cases passed, 38,344/38,344 assertions passed**:
  - Determinism (byte-identical JSON for same seed; distinct for different seed)
  - All 10 archetypes grounded, non-overlapping, valid prop/texture IDs, BFS-walkable to non-sealed loot hooks
  - Legacy `MapFeatures` compatibility (`AncientWall`, 200 HP, unowned, ~68% standing rate)
  - Load-path collapse (corners outlive and stand taller than mid-span walls; older ruins have fewer standing walls and more overgrowth)
  - Crash trench geometry (parabolic carved gouge + raised berms + burnt primary hull + trailing debris fan)
  - Surface variant variety across 512×512 grid (all 6 main surface groups use 8–10 scans; every single variant ≤ 25% share)
  - Full 512×512 map scatter safety (no water/road/cliff placements, ≥ 45 m centre clear, ≥ 25 m spacing)
- **Timings & instance budgets**:
  - Single showcase site (`ruin_cli`): **0.12–0.33 ms**
  - 6-site diorama (`76×76`): **0.87 ms** (55 walls, 277 floors, 18 roofs, 12 things, 224 props, 337 carved cells, 4 loot hooks, 1 Ancient Danger vault)
  - Full 512×512 map scatter (`tests.cpp` benchmark): **0.86 ms** (8 sites, 111 walls, 402 floors, 18 things, 255 props, 139 carves, 5 loot hooks — well under 250 ms and 4,000 prop budget).

## Visual Audit Fixes Applied After First Render Pass
1. Eliminated coplanar corner top z-fighting artifacts in `preview.py`.
2. Tightened roof support check (`roofSupportMinWallHeightM: 2.75`, requiring ≥ 1 directly adjacent tall wall and ≥ 2 nearby tall walls) so no roof slab ever cantilevers above a shorter stepped-down wall.
3. Fixed wall-attached climbing ivy (`overgrowth_vine`) orientation to align flush with E-W vs N-S wall runs.
4. Added crater clearance check (`radius + 1.0 m`) in `battlefield_remnant` so crates/sandbag piles never perch on crater rims.
5. Extended grassy horizon ground plane in `preview.py` for clean landscape framing.

## Open Questions / Next Pass Candidates
1. Should `placeMapRoads` move before `placeMapFeatures` in `Sim.cpp` so roads carve first and ruins avoid them, or should roads route around already-placed ruins? (`integration.md` recommends roads-first.)
2. Should truncated ruin walls (`heightM < 2.8 m`) seed initial `BuildingHoles` hits at map-gen time so `UWallHoleSubsystem` renders jagged masonry/rebar immediately on load? (`integration.md` outlines this hook.)
3. Multi-storey ruined shells (collapsed upper floors using `UpperFloor` + `Stairs`) could be added in Pass 2 for `prewar_bunker` and `industrial_yard`.
