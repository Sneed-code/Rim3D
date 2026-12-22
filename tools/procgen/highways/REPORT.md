# HW — Highway Ramps & Elevated Roads Report (Neon Pass 1)

## Second pass (Claude, 2026-12-22)

- New `HighwayMesh`: decks, parapets and road paint are swept along the real curve, with correct banking, clean ramp merges
  and flyovers that clear what they cross. Piers sit under their deck. Market stalls stand in rows with an aisle.
- `scene_real.py` renders at eye level with scanned concrete, asphalt, trees and street furniture.
- Not in the game yet: goes in together with the city generator.

Procedural elevated-highway, flyover, interchange, ramp, and under-the-bridge life system (`colony::highways`, `hwGen` prefix) extending Thalassa's `astra_tcr` elevated layer (`CT_20`, `CT_21`, `TC_8`) and coordinating cleanly with `StreetDress`.

---

## Files Delivered (all under `/work/neon3/HW/out/`)

- **Design & Specs**:
  - [DESIGN.md](file:///work/neon3/HW/out/DESIGN.md) — civil-engineering rules, geometry tables, interchange topologies, under-deck life, 7-pass pipeline.
  - [NEW_PIECES.md](file:///work/neon3/HW/out/NEW_PIECES.md) — 10 new highway-specific pieces with dimensions, material briefs, and 1-line descriptions.
  - [integration.md](file:///work/neon3/HW/out/code/integration.md) — exact hooks into `astra_tcr` (`CityGen.h`/`CityGen.cpp`), `ColonySim` (`Map::setDeck` / pathfinder / destruction), and UE5 (`StreetMaterials` / ISM).
- **Data (zero hard-coded numbers in C++)**:
  - [highway_rules.json](file:///work/neon3/HW/out/assets/highway_rules.json) — design speeds, curve radii, grades, parabolic vertical curves, superelevation, tapers, cross-sections, piers/portals/abutments, 5 interchange topologies, district under-deck profiles, walkable grid, budgets.
  - [highway_textures.json](file:///work/neon3/HW/out/assets/highway_textures.json) — `variantGroups`/`variantPools` matching `terrain_textures.json` & `street_textures.json`.
  - [highway_props.json](file:///work/neon3/HW/out/assets/highway_props.json) — structural + under-deck prop catalog & 5 bay clusters.
- **C++20 Code & Build (`-std=c++20 -O2 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Werror -Wshadow`)**:
  - [HighwayGen.h](file:///work/neon3/HW/out/code/HighwayGen.h), [HighwayGen.cpp](file:///work/neon3/HW/out/code/HighwayGen.cpp), [highway_cli.cpp](file:///work/neon3/HW/out/code/highway_cli.cpp), [tests.cpp](file:///work/neon3/HW/out/code/tests.cpp), [Makefile](file:///work/neon3/HW/out/code/Makefile).
- **Previews (Blender 5.3 Cycles, 1024 px, 32 samples, visually inspected & polished)**:
  - [preview.py](file:///work/neon3/HW/out/preview.py)
  - [01_diamond_oblique.jpg](file:///work/neon3/HW/out/previews/01_diamond_oblique.jpg), [02_parclo_oblique.jpg](file:///work/neon3/HW/out/previews/02_parclo_oblique.jpg), [03_stacked_oblique.jpg](file:///work/neon3/HW/out/previews/03_stacked_oblique.jpg), [04_ringway_top.jpg](file:///work/neon3/HW/out/previews/04_ringway_top.jpg), [05_underdeck_night_market.jpg](file:///work/neon3/HW/out/previews/05_underdeck_night_market.jpg), [06_thalassa_C4_oblique.jpg](file:///work/neon3/HW/out/previews/06_thalassa_C4_oblique.jpg), [07_trumpet_oblique.jpg](file:///work/neon3/HW/out/previews/07_trumpet_oblique.jpg).
- **Sample Exports**: `out/samples/{diamond,parclo,trumpet,stacked,ringway,thalassa_C4}.json` + `thalassa_C4_fixtures.json`.

---

## Asset & Material Counts (Reused vs. New)

| Category | Total | Reused / Verified Free Scans | New |
| --- | ---: | ---: | ---: |
| Texture layers (`highway_textures.json`) | **105** | **104** (59 Poly Haven CC0 + 45 Quixel Megascans 4K on PC) | **1** (procedural lane/gore thermoplastic paint mask) |
| Surface `variantGroups` / `variantPools` | **8 / 13** | 6–18 verified scans per surface group (max single-variant share `5.4%–14.4%`, all `< 25%`) | — |
| Structural & under-deck props (`highway_props.json`) | **77** | **67** (`CT_20`, `CT_21`, `TC_8`, `CT_25/26/28`, `TC_14`, `UR_*`, `RD_S_*`, Megascans 3D, Poly Haven) | **10** (listed in [NEW_PIECES.md](file:///work/neon3/HW/out/NEW_PIECES.md)) |
| Under-deck bay clusters | **5** | `underdeck_night_market`, `underdeck_noodle_bay`, `underdeck_transit_shelter`, `underdeck_informal_shelter`, `underdeck_maintenance_yard` | — |

---

## Test Results & Timings (`g++ 13.3`, `-O2 -Werror -Wshadow`)

- **Doctest suite**: **6 / 6 test cases PASSED, 160,787 / 160,787 assertions PASSED, 0 failed, 0 warnings.**
- Verified: JSON ID integrity, curve radius/superelevation math, byte-identical determinism across runs, grounded pier embedding & acyclic `supportIndex < index`, zero street-lane or building-door pier blocking, automatic `PortalFrame` street straddling, zero ground-prop overlaps, walkable deck & ramp portal continuity, `< 25%` single-variant cap, and real `astra_tcr` tile compatibility (`B3`, `C3`, `C4`).

| Scenario / Tile | Routes | Pieces | Piers (S/H/P/B/M + Abut) | Market Bays | Props | Decals | Lights | Walk Cells (Portals) | Layers (Max Share) | Build Time |
| --- | ---: | ---: | --- | ---: | ---: | ---: | ---: | --- | --- | ---: |
| `Diamond` (`HA`) | 5 | 652 | `16/13/4/0/0 + 4` | 8 | 336 | 124 | 116 | `4,356 (218)` | `34 (9.2%)` | `3.33 ms` |
| `PartialCloverleaf` (`CC`) | 5 | 623 | `19/13/0/0/0 + 4` | 4 | 275 | 121 | 102 | `3,953 (178)` | `34 (9.1%)` | `2.77 ms` |
| `Trumpet` (`ST`) | 6 | 731 | `18/13/11/0/0 + 1` | 5 | 318 | 144 | 90 | `4,657 (55)` | `41 (9.2%)` | `3.29 ms` |
| `Stacked` (`CC`) | 7 | 1,362 | `32/13/17/0/0 + 2` | 4 | 524 | 213 | 179 | `7,995 (96)` | `47 (8.0%)` | `4.54 ms` |
| `Ringway` (`HG`) | 5 | 1,199 | `17/37/4/0/0 + 4` | 2 | 653 | 223 | 215 | `10,814 (202)` | `40 (9.8%)` | `6.00 ms` |
| **Thalassa `B3`** | 6 | 1,573 | `11/30/22/0/21 + 0` | 16 | 631 | 228 | 192 | `9,602` | `56 (5.4%)` | `12.89 ms` |
| **Thalassa `C3`** | 6 | 1,424 | `9/24/24/0/11 + 0` | 7 | 432 | 163 | 150 | `9,138` | `54 (5.9%)` | `7.26 ms` |
| **Thalassa `C4`** | 8 | 1,657 | `15/19/11/32/0 + 3` | 18 | 654 | 251 | 197 | `11,190 (107)` | `51 (9.0%)` | `10.73 ms` |

All tiles finish well under the `120 ms` build budget (`2.8–12.9 ms`) and instance caps (`<= 4,500` pieces/tile).

---

## Visual Inspection Fixes Applied (Pass 1 → Polish)

1. Fixed checkerboard gaps in acoustic `NoiseWall` emission → continuous barrier runs with clean breaks only at expansion joints.
2. Fixed `Stacked` Level-2/Level-3 flyover merges → direct connectors now merge flush into Level-2 (`18.5 m`) and the Level-3 semi-directional flyover crests at `25 m` and descends smoothly into Level-2.
3. Fixed `PartialCloverleaf` and `Trumpet` loop & flyover tangents → all loops and flyovers merge tangent and flush onto mainlines and cross-arterials.
4. Enforced ground-stall dependency for overhead under-deck awnings/trays so no awning floats without its stall, and clipped ground street preview lines to tile bounds.
5. Tuned Blender 5.3 `MULTIPLE_SCATTERING` sky exposure and pier-clear under-deck aisle camera for `05_underdeck_night_market.jpg`.

---

## Open Questions for Pass 2 / Engine Handoff

1. **Curved deck mesh deformation in UE5**: `CT_X_Deck` and `CT_X_Ramp` are 8 m straight GLBs; confirm whether Unreal will bend them via `USplineMeshComponent` along `curvatureInvR` + `rollDeg`, or instance trimmed trapezoidal wedges at tight loop ramps (`R = 38–46 m`).
2. **Dynamic vehicle lane spline export**: `WalkableDeckCell` already exposes `vehiclePassable` and `(slopeX, slopeY)` for Rim3D's grid pathfinder; if future Thalassa ambient traffic uses continuous Bezier splines, we can add a compact lane-centerline array per `HighwayRouteInput` in Pass 2.
3. **Destruction cascade of continuous box girders**: `supportIndex` currently binds each deck bay to its nearest pier/abutment (`parent < child`); confirm whether destroying one pier should collapse both flanking spans (`±20 m`) or leave cantilevered stumps with damaged mesh swaps.
