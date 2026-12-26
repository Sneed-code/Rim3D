# IN — Interiors (Neon Pass 1) Report

## Second pass (Claude, 2026-12-22)

- Rules: chairs stand round tables, every work place keeps a free cell, no picture hangs behind a bookcase, looted and
  abandoned rooms are ransacked instead of only dirty.
- `scene_real.py` renders a room at eye level with scanned furniture, floors and walls. Pieces with no free scan (toilet,
  basin, fridge, counters) are modelled in the script. Wet rooms are tiled to chest height with plaster above.
- The generator, its rules and tests now live in the game's sim: see `docs/design/procgen.md`.

## Files written (all under `/work/neon3/IN/out/`)
- **Docs**: `out/DESIGN.md`, `out/NEW_PIECES.md`, `out/code/integration.md`, `out/REPORT.md`
- **Data**: `out/data/InteriorRules.json`, `out/data/interior_textures.json`, `out/data/interior_props.json`, `out/data/InteriorNewDefs.json`
- **C++20 Code (`colony::interiors`, prefix `interiorGen`)**: `out/code/InteriorGen.h`, `out/code/InteriorGen.cpp`, `out/code/interior_cli.cpp`, `out/code/tests.cpp`, `out/code/Makefile`
- **Previews**: `out/preview.py` + 7 rendered 1024 px plates in `out/previews/` (`family_house_middle_iso.jpg`, `family_house_middle_top.jpg`, `clinic_concord_rich_iso.jpg`, `bar_noodle_fray_iso.jpg`, `workshop_looted_ruin_iso.jpg`, `police_post_watch_iso.jpg`, `palace_court_rich_iso.jpg`) and their `.json` plans.

## Asset & rule counts (reused vs. new)
- **Building types / room types / Thalassa plot mappings**: **20** building types (including 4 distinct shop kinds), **35** room types, **35** `astra_tcr` Thalassa plot-type mappings, **4** eras, **3** wealth tiers, **4** states (`tidy`, `lived_in`, `abandoned`, `looted`), **5** faction styles.
- **Textures (`interior_textures.json`)**: **106** photo-scanned surface layers (86 verified CC0 Poly Haven + 20 verified local Quixel Megascans) across **12** `variantGroups` (8–10 scans/group) + **10** Megascans wear decals (`crack`, `leak`, `blood`, `graffiti`, `paper_trash`). **0** procedural surface textures required.
- **Props & items (`interior_props.json`)**: **130** total prop entries + **24** exact existing stored item defs:
  - **78** reused existing game `ThingDefs` (`Buildings.json`, `BuildingsFurniture.json`, `FurnitureMore.json`, `Batch18–24.json`, `Art.json`, etc.)
  - **25** reused existing `FT_`/`CT_`/`TH_` preset kit pieces (`tools/presets/kit.py`, `city-buildings.md`, `town-hall.md`, `modules.json`)
  - **7** reused local Quixel Megascans 3D models (crates, pallets, drums, trash bags, rubble, broken tiles, houseplants)
  - **6** **pending TC_18** pieces wired by exact ID (`TC_Evidence`, `TC_ArmRack`, `TC_Exam`, `TC_Dispensary`, `TC_Archive`, `TC_BenchSeat`)
  - **4** new RimWorld-baseline functional furniture defs (`BarStool`, `BarCounter`, `ClassroomDesk`, `Chalkboard` in `InteriorNewDefs.json`)
  - **10** new small cosmetic tabletop clutter pieces (documented in `NEW_PIECES.md`)

## Build, tests & timings
- **Compiler**: `g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror -Wshadow -fno-exceptions -fno-rtti -DJSON_NOEXCEPTION` — **0 warnings, 0 errors**.
- **Doctest (`./interior_tests`)**: **7 / 7 test cases passed, 63,696 / 63,696 assertions passed, 0 failed**:
  - Byte-identical determinism verified on multi-storey `clinic`.
  - All 20 building types verified: 100% rooms reachable via BFS from entrance, 0 blocked doors, 100% beds/chairs/workbenches/storage interaction spots free and reachable, 0 solid overlaps, 100% pieces inside room bounds & supported (floor/wall/ceiling/rug/tabletop), 100% prop/texture/decal/stored-item IDs valid in JSON.
  - Wealth (`Rich` impressiveness > `Poor`), state (`Looted` filth > `Tidy`, stock < `Tidy`), all 6 `TC_18` pieces verified present in clinic/Watch/office/court, L-shaped `cellMask` footprint verified.
  - Texture variety across 460 rooms: **25** distinct floor scans (max share **5.4%**) and **26** distinct wall scans (max share **8.5%**) — well under the 25% cap.
  - Real Thalassa `astra_tcr` integration: loaded and verified **12** distinct landmark/district plots directly from `thalassa.json`.
- **Performance budget**: **200** buildings generated in **42.67 ms** (**0.213 ms/building**), 720 rooms, 6,971 piece instances (avg 34.9/building).

## Visual preview review & fixes applied
Rendered 7 Blender 5.3 Cycles plates (1024 px, 32 samples) and inspected every image:
- Pass 1 caught 5 visual issues: coplanar floor/plinth and wall-cap Z-fighting, `lived_in` randomly dropping a dining table, sparse large civic foyers, workbenches sharing pew geometry, and bright circular filth discs.
- Pass 2 fixed all 5 in `InteriorRules.json`, `InteriorGen.cpp`, and `preview.py` (procedural floor plank/tile/carpet shaders, non-coplanar plinth/caps, `lived_in` `furnitureKeepChance: 1.0`, `Table2x2 -> Table1x2` narrow-room fallback, enriched reception/waiting foyers, proper workbench and open-canopy noodle-stall shapes, and dark multi-lobe filth smudges). Re-tested (63,696/63,696 passed) and visually verified on re-rendered plates.

## Open questions / next steps
1. **Huge landmark wings (`Palace` 258×178, `Garrison` 138×98)**: currently clamped to a core walkable wing (up to 28×20) per `thalassaPlotMapping.maxW/maxD`; for multi-wing landmarks, the city tile loader can invoke `generateInterior()` per wing sub-footprint with shared `plotId` seeds.
2. **Upper-storey roof/setback masks**: `ShopRow` top-floor setbacks and `astra_tcr` `bands` insets can pass a shrunken `cellMask` per level once multi-level `cellMask` arrays are wired in pass 2.
3. **TC_18 art handoff**: swap placeholder bounds for `TC_Evidence`, `TC_ArmRack`, `TC_Exam`, `TC_Dispensary`, `TC_Archive`, and `TC_BenchSeat` once Astra job `TC_18` lands its GLBs.
