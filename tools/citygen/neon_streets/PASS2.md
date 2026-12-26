# NS pass 2 — review of pass 1 (cloud compile, tests, plan renders)

Read BRIEF.md again, then this file, then review/ (plan_A.jpg = Concord core street junction, plan_B_HG.jpg = HG
district, stats.txt, megascans_city.json). Your pass-1 files are still in out/. Fix everything below in place,
keep what works. Update out/REPORT.md with what pass 2 changed.

## What passed
- GCC 13 and Clang 18 compile everything with -Werror -Wshadow -fno-exceptions -fno-rtti, first try. Good.
- Existing generator tests still pass (25 tiles). Your 5 doctest cases pass (531 assertions).
- All 105 Poly Haven ids exist in the cloud library. 47/47 PR 647 props kept. No wheelie bins.
- Note: the doctest file must be compiled WITH exceptions (doctest requires it); the library code without.
  Make the Makefile do that (separate CXXFLAGS for the test object).

## Defects to fix (all must be fixed)
1. TILE CAPS STARVE WHOLE DISTRICTS. C3 run: props=4200 and decals=6500 exactly (maxPropsPerTile /
   maxDecalsPerTile). All 4200 props and all 6500 decals are in district CC; district HG (7,408 surface strips,
   plan_B_HG.jpg) has ZERO props and ZERO decals. Budgets must be distributed (per street metre, per district),
   never first-come. Add a test: every street longer than 30 m gets props and decals.
2. CLUSTERS NEVER PLACED: stats clusters=0. The 8 cluster recipes (market stalls, cafe sets, scooter rows ...)
   never fire. The night-market look (concept A3) depends on them: CT_P_FoodCart, CT_P_NoodleBar,
   CT_P_FishCrates, CT_P_LanternString, TC_Kiosk etc. exist and are unused. Add a test that C3 and C4 get
   clusters, and that market/under-bridge streets get dense stall rows.
3. ABSURD COUNTS: 961 ThalassaStormInlet and 291 StreetSignCrossing on one tile. Crossing signs only at real
   crossings (one per approach); inlets about every 25-40 m per gutter and at low points, IN the gutter line
   (plan_A shows several on the pavement middle). 416 lamp arms vs 115 street lights: set spacing by road kind
   (main road lamps 25-35 m staggered, alleys hanging lanterns / wall lamps).
4. BOLLARD ZIG-ZAG: plan_A shows 8 light bollards in a crooked diagonal line across a pavement. Bollards go in a
   straight row parallel to the kerb, 0.4-0.6 m behind the kerb face, evenly spaced, at corners and crossings.
   Align every kerb-side prop yaw to the kerb.
5. JUNCTIONS: carriageway strips of crossing streets simply overlap; pavements and kerbs of one street run
   straight across the other street's carriageway; centre dashes run through the junction. Need a junction
   surface (one patch), kerb returns / corner radii, pavements stop at the kerb line, markings stop at stop bars,
   zebra crossings + tactile paving at each approach.
6. PATCHWORK SEAMS: lanes change scan every few metres with hard rectangular edges, and some carriageway
   patches use wildly wrong surfaces (green moss ground and brown mud as the road surface, plan_B_HG.jpg).
   Carriageways must stay asphalt/concrete family; variants blend softly over the ~18 m patch (the blend weight
   is a soft mask, not a rectangle swap); a whole street keeps a consistent base with wear variants, not a
   quilt. Pavements: one paving type per block frontage, change at plot boundaries.
7. OVERSIZED DECALS: 2,965 decals are longer than 3 m; dark rectangles 4-5 m across sit in lanes (plan_A).
   Oil stains 0.3-1.5 m, cracks thin and long, puddles follow gutters/low spots with soft shapes, repairs are
   rectangular cut patches. Scale every decal type realistically.
8. Only 42 of 101 prop kinds and 72 of 110 texture layers appear on C3. Variety: aim for most of the catalogue
   appearing across C3+C4, matched to district (HG harbour: bollards, mooring rings, nets, crates, fish boxes;
   CC core: planters, benches, kiosks, banners).
9. Determinism: identical apart from stats.elapsedMs. Keep timings out of the deterministic JSON (or a separate
   "timing" object your test ignores) so saved output compares byte for byte.

## New resource: Quixel Megascans (free on Fab, licensed for this game)
review/megascans_city.json lists 324 assets (urban_surface 119, urban_prop 85, decal 41, ground) with real
sizes, tiling sizes, tags and average colours. Files are on this PC under the catalogue's pc_root (4K, still
copying). ADD them (keep the Poly Haven layers): more asphalt (cracked/striped), road markings, sidewalks,
curbs, cobbles, manholes as surfaces; barriers, bollards, barrels, pallets, crates, trash bags, cones,
manholes, pipes, guardrails as props; leaks, oil stains, grime, cracks, rust, mud as decals (use the real
decal textures instead of procedural masks where one fits). Source tag "megascans" with the asset id. Use
their real sizes for footprints.

## Acceptance for pass 2 (cloud will check)
- Compiles warning-free GCC/Clang; all tests pass; C3 dress < 300 ms.
- No district without props/decals; clusters > 0 on C3 and C4; counts per km of street sensible and listed in
  REPORT.md (props/km, decals/km by kind).
- Plan renders show: straight kerb-aligned rows, real junctions with zebras, soft asphalt variation, decals at
  real scale.
