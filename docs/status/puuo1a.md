# puuo1a: swimming and swimming pools (2026-12-24)

On top of `mks6fz-sky`. Built and tested in the cloud, **never compiled in Unreal**. No PR until the line is clear. Design:
`docs/design/pools.md`.

- Done: dug pools of any size with a shallow and a deep end, filling by pipe or by hand, swimming for fun in pools and calm natural
  water, six recorded strokes, swimwear by rule, all drawing code, smoke test `pool`.
- Ready but not hooked up: `PoolLadderUp`, `PoolLadderDown`, `PoolClimbOut`, `EdgeSitKick` (branch `58ea81`). Getting in and out is wading
  and gliding over the edge until then. Do it after the first look on the PC: the heights need the real picture.
- **Before the PC test**: join and unpack `puuo1a/pack/pool-pack.tar.gz.part*` (project files; sums in `pool-pack.sha256`): `Rim3D_Codex/PL_*` into the Codex folder,
  `assets/raw/pools/*` into the repo, and the clean `Swim*` clips from `Mocap/clean` where the other mocap clips lie. Art steps that
  run: codex-models, codex-art, garments-fit, makehuman-garments and the mocap clip import.
- Smokes: pool load oil. Look at: the edge where ground, stone and tiles meet; pool water clear against lake water beside it; a
  swimmer's hips at the surface; the step in and out; suits on heavy and thin bodies.
- Meets other branches: `31sfau` (smooth ground) edits the same ground loop in `TerrainSubsystem.cpp`: keep its loop and skip cells
  with `Map.hasPool`. `3rk0iu` (boats) adds a rider check in `Sim::pawnSwimming` and raises `kMoveShoreRadius`.
