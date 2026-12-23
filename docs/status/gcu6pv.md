# gcu6pv: oil fields, pipes, refinery, plastic, gas power (2026-12-23)

On top of `mks6fz-empire`. Built and tested in the cloud, **never compiled in Unreal**. No PR until the line is clear. Design: `docs/design/oil.md`.

- Done: all rules with 15 tests, save, replay; models of every machine, pipe piece and barrel; drawing, leaks, flames, pump jack
  motion; smoke test `oil`.
- Changes for old saves: vehicles now have a fuel tank and need chemfuel; modern buildings and recipes cost plastic.
- **Before the PC test**: unpack `gcu6pv/oil-models.tar.gz` (project files) into `Rim3D_Codex`. Art steps codex-models and codex-art
  make the rest (materials in `/Game/Rim3D/Generated/Oil/Materials`).
- Smokes: oil buildings load fire power aircraft. Look at: pipes meeting machines facing east and west, the head of a pump jack
  against its cables, grass in the tar, the flare, a valve's wheel (its turn is about the model's middle).
- When merged with the fixed start map (bn7uf0): put the field where its `area("oil")` says; now the seed picks the place.
- When merged with the wires branch (5avmlk): insulated wire can cost `Plastic`.
