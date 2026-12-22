# NS — Thalassa street rules (roads, pavements, kerbs, street props) — Neon pass 1

You are writing the RULES and CODE for every street surface and street prop in THALASSA, the procedural
coastal sprawl city of the game CRASHLANDED (Unreal 5 colony game, sim in plain C++20). One system,
not three: it extends the existing city generator `colony::citygen` (ref/citygen/) and reuses what the
road work (ref/roads647/) and the terrain work (ref/terrain/) already have. Finish the whole job in this run.

## Guiding star
ref/concepts/A1_aerial.jpg (aerial), A2_core_street.jpg, A3_night_market.jpg. Wet, lived-in tropical
megacity at night: layered asphalt patches, worn painted markings, tiled and cast-concrete pavements,
granite kerbs, drains, manholes, puddles, market stalls and clutter under bridges, signs, lamp posts,
bollards, planters, palms. ref/concepts/render_now_*.jpg show what the generator draws today (too clean,
too uniform). Your rules must close that gap.

## Keep what exists, only add (hard rule)
- Road kinds: the 13 kinds in ref/roads647/Roads.json and ref/roads647/Roads.h/.cpp (PR 647). Use them
  as the road kind list; add fields, never rename or remove kinds.
- Street props: the 47 in ref/roads647/StreetProps.json. Keep every one. Add new ones.
- City pieces: ref/kits/existing_pieces.json (UR_ street kit, CT_ / TC_ Thalassa pieces). Reuse them by name.
  Do NOT use domestic suburban pieces such as wheelie bins in Thalassa streets.
- The terrain approach: ref/terrain/terrain_textures.json (`variantPools`, `variantGroups`: many scans per
  material blended in ~18 m patches into one colour + one normal texture array) and
  ref/terrain/terrain_props.json + TerrainDress.h (placement rules per kind). Copy those formats and ideas
  so the Unreal side can share one loader. Read ref/terrain/terrain-rules.md.

## Textures: real photo scans, LOTS of variety
- Free CC0 photo scans first. ref/polyhaven_index.json lists every Poly Haven set already downloaded in the
  cloud (id, name, categories, tags); use those ids. You may also browse polyhaven.com and ambientcg.com
  to pick more (write their ids/URLs; the cloud downloads them). Procedural only where no scan fits.
- HEAPS of variants, not 4 tiles: aim for 10+ scans per main surface (asphalt fresh/worn/patched/cracked/
  wet, concrete slab, pavers, cobbles, terrazzo, metal grating, kerb granite/concrete, drain/gutter,
  painted line wear, tactile paving, bridge deck, market ground, harbour quay stone ...). Sensible total:
  60-120 layers in variantGroups.
- Wear on top by rules: oil stains, tyre marks, cracks, patch repairs, puddles in low spots and gutters,
  litter and leaf decals, moss at kerb edges, paint wear on lines by traffic. Express as decal rules
  (which decal, where, density per road kind and district, seeded).

## Deliverables (all inside this folder, under out/)
1. `out/assets/street_textures.json` — variantPools / variantGroups per surface (same schema as
   terrain_textures.json plus any fields you need), road kind -> surface layers (carriageway, lane
   markings, kerb, gutter, pavement, crossing), district overrides (Concord core, Harbourside, market,
   residential stacks, industrial, palace).
2. `out/assets/street_decals.json` — wear/grime/marking decal rules.
3. `out/assets/street_props.json` — every prop kind: id, mesh source (existing RD_/UR_/CT_/TC_ name, or
   Poly Haven model id), footprint, clearance, and placement rules: spacing, rows along kerbs, distance to
   doors / crossings / junction corners / bridge piers / ramps, never on the carriageway or blocking a
   path or entrance, never floating or sunk (snap to ground height), clusters (market stalls, cafe sets,
   scooter rows), density per road kind and district, day/night variants, lit props feeding the light
   rules. Add 40+ new prop kinds (Poly Haven models are fine: crates, barrels, planters, benches,
   bollards, signs, lamps, vending machines, AC units etc. where they fit).
4. `out/code/StreetDress.h` + `StreetDress.cpp` — namespace `colony::citygen`, takes the citygen road
   network / plots of a tile + seed, outputs (a) surface cells/strips with chosen variant layer ids and
   patch blend, (b) decal instances, (c) prop instances (kind, transform, lit flag). Deterministic, all
   randomness through `colony::Rng` (ref/citygen/Random.h), own stream per pass. C++20, no exceptions,
   no RTTI, warnings are errors (GCC/Clang -Wall -Wextra -Werror, MSVC /W4: no shadowed locals),
   unity-build safe (unique helper names, prefix `streetDress...`), never name anything check/verify/
   ensure/TEXT. Use nlohmann json like the existing code.
5. `out/code/StreetDressTests.cpp` — doctest tests: determinism (same seed = byte-identical), no prop on
   carriageway, clearance to doors/crossings, no overlaps, every prop has ground support, every texture
   layer id exists, variety (no single variant > 25% of a long street), budget (C3 tile dressed in
   < 300 ms, instance counts reported).
6. `out/code/integration.md` — exact changes to wire it into ref/citygen/code (CityGen.h/.cpp,
   city_cli.cpp: add `city dress <tile> --json out.json`) and into the Makefile. Put the patched files in
   `out/code/citygen_patched/` (full files, not diffs).
7. `out/DESIGN.md` — the rules in plain words, why they make streets look like the concept art.
8. `out/REPORT.md` — terse: what you made, counts (layers, scans, props new/kept), open questions.

## Machine rules
- Write only inside this folder. You may read C:\Dev\Rim3D (the game repo) for reference.
- Keep this PC light: never run Blender, Unreal, compilers or heavy processes. The cloud compiles, runs
  the tests and renders previews, then sends you a review (PASS2.md + review/) for pass 2.
- If a scan id is uncertain, write it anyway with a note; the cloud validates ids against the index.
