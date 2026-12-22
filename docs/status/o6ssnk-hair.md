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

## Art cache keeps all the hair (2026-12-22)

The art cache used to keep only the files a step wrote in that run. hair-grow now rewrites only the styles that
changed, so a cache entry would have held the new keys and only the changed grooms. A copy further behind (the game
folder after several merges) would then have got the new keys with its old grooms, and nothing would have flagged it.
Art steps can now set `"cacheWhole": true`, which keeps every file in their cacheDirs, and hair-grow sets it. It doesn't
change the step's fingerprint, so nothing rebuilds because of it.
