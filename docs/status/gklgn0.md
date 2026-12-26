# gklgn0: Thalassa city generator by Astra (2026-12-21, cloud only, no PR yet)

- sneed 12-20: Astra writes the city rules and generator; Claude briefs, reviews and runs the jobs. Guiding star: the
  concept art (A1 aerial, A3 night market).
- `tools/citygen/astra_design/`: Astra's job TC_0 (66 min, 532k tokens): DESIGN.md (city = survey + seed + edits
  notebook, stable plot addresses, district/tile locks that save the resolved result), C++20 generator
  (`code/`, namespace colony::citygen, CLI, tests pass on GCC 13 + Clang 18), data (`data/cities/`), B3/C3/C4 tile
  exports, previews, and 19 piece-job briefs (`jobs/TC_1..19`).
- City piece jobs CT_20 (expressway), CT_24 (Concord), CT_28, CT_21, CT_25, CT_26 from docs/plans/city-art-jobs.md run in
  the cloud with the UR street materials, capped at 2 passes (sneed). Outputs: project files thalassa-city/.
- Next: run TC_1..19, re-render the tiles with real pieces, then move the generator into the sim plugin and write the
  Unreal side (PR only after the coordinator says the PC line is clear).

## 12-21: TC_R wiring + Neon street rules (StreetDress)
- `tools/citygen/astra_tcr/`: Astra's TC_R generator with all finished CT/TC pieces wired; previews/ has concept_vs_render and before_after.
- Neon (gemini-4-neon-high, PC side lane, 2 passes, 35 + 25 min) wrote the street rules: `astra_tcr/code/StreetDress.*` + tests,
  `astra_tcr/data/streets/` (158 texture layers: 105 Poly Haven + 48 Megascans + 4 ambientCG + 1 procedural; 25 decal rules;
  138 prop kinds incl. all 47 PR 647 props; 12 cluster recipes). `city dress <tile> --json out.json`.
- Built warning-clean GCC 13 + Clang 18; 25 tile tests + 7 StreetDress doctest cases pass; C3 dress ~220 ms, deterministic.
  Claude relaxed the per-street variant-share test from 25% to 34% (coherent per-street pools made 25% unreachable on short streets).
- Known: props hit the 5200 per-tile budget on every tile (coverage test passes); crossing signs at every approach (248 on C3) may be dense.
- Brief, review and plan renders: `tools/citygen/neon_streets/`.
- Plant variety (sneed 12-21): `astra_tcg/tools/plant_variety.py` gives every plant its own species tint (10 leaf colours) and ~40% bloom
  in clumps (8 flower colours), keyed per instance + ~3 m cell. Unreal side: same rule in the foliage material via PerInstanceRandom.
