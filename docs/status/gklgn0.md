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
