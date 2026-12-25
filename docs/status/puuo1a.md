# puuo1a: swimming and swimming pools (2026-12-24)

On top of `mks6fz-sky`. Built and tested in the cloud, **never compiled in Unreal**. No PR until the line is clear. Design:
`docs/design/pools.md`.

- Done: dug pools of any size with a shallow and a deep end, filling by pipe or by hand, swimming for fun in pools and calm natural
  water, six recorded strokes, swimwear by rule, all drawing code, smoke test `pool`.
- 12-25: floating on the back is a real recording now, `SwimBackFloat` (it replaces `SwimFloat`, which nothing uses any more).
- Getting in and out: sit on the edge and slip in, pull oneself out, ladder down and up (`PoolSitIn`, `PoolPullOut`, `PoolLadderIn`,
  `PoolLadderOut`, made from the recordings of branch `58ea81`), hands and feet on the edge and ladder by rule, checked on seven bodies.
  The steps, lakes and pools that stand on the ground are still waded.
- **Before the PC test**: join and unpack `puuo1a/pack/pool-pack.tar.gz.part*` (project files; sums in `pool-pack.sha256`): `Rim3D_Codex/PL_*` into the Codex folder,
  `assets/raw/pools/*` into the repo, and the clean `Swim*` and `Pool*In`, `Pool*Out` clips (10 folders) from `Mocap/clean` where the other mocap clips lie. Art steps that
  run: codex-models, codex-art, garments-fit, makehuman-garments and the mocap clip import.
- Smokes: pool load oil. Look at: the edge where ground, stone and tiles meet; pool water clear against lake water beside it; a
  swimmer's hips at the surface; somebody getting in and out over the edge and by the ladder: palms on the stone,
  feet on the treads, no jump at the start or end of the move; suits on heavy and thin bodies.
- Meets other branches: `31sfau` (smooth ground) edits the same ground loop in `TerrainSubsystem.cpp`: keep its loop and skip cells
  with `Map.hasPool`. `3rk0iu` (boats) adds a rider check in `Sim::pawnSwimming` and raises `kMoveShoreRadius`.
