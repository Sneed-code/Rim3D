# o6ssnk (hair): only changed hair styles grow again (2026-12-22)

- 667's PC test: hair-grow 116 min (two bases one after the other, one Blender each, ~50 styles x base/Hat/Under,
  ~260 grooms, ~25 s each), garments-fit 87, stumps-fit 55, scan-skin-bake 52 (side by side).
- hair-grow now grows only styles whose inputs changed (tools/makehuman/hair_keys.py, grow_hair_cached.py,
  grow_hair.py --skip). Body slider/morph changes (rest shape the same) regrow nothing; a head shape change still
  regrows all (it must). Existing grooms are adopted once when their inputs match, so this PR regrows nothing itself.
- Checked in cloud Blender: a style grown alone gives the same strand points as a full regrow.
- Also carries the clip-list path rewrite (game/Saved/Mocap absolute paths -> repo paths) left out of PR 715.
- Not done (report): garments-fit and stumps-fit time goes into one body build per body-shape slider, shared by every
  garment, already run in parallel; per-garment keys would save little. Their win is the same rest-shape idea: skip
  when the body's shape and the garment list didn't change.
