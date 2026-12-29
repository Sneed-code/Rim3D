# gcu6pv: oil fields, pipes, refinery, plastic, gas power (2026-12-23)

On top of `mks6fz-progress` (which holds empire and the fixed start map). Built and tested in the cloud, **never compiled in Unreal**. No PR until the line is clear. Design: `docs/design/oil.md`.

- Done: all rules with 15 tests, save, replay; models of every machine, pipe piece and barrel; drawing, leaks, flames, pump jack
  motion; smoke test `oil`.
- Changes for old saves: vehicles now have a fuel tank and need chemfuel; modern buildings and recipes cost plastic.
- **Before the PC test**: join `gcu6pv/oil-models.tar.gz.part-*` (project files) and unpack into `Rim3D_Codex` (it replaces the old `Chemfuel` can by a drum). Art steps codex-models and codex-art
  make the rest (materials in `/Game/Rim3D/Generated/Oil/Materials`).
- Smokes: oil buildings load fire power aircraft. Look at: pipes meeting machines facing east and west, the head of a pump jack
  against its cables, grass in the tar, the flare, a valve's wheel (its turn is about the model's middle).
- On the fixed start map the field lies on the place its plan keeps (`area("oil")`); elsewhere the seed finds one.
- When merged with the wires branch (5avmlk): insulated wire can cost `Plastic`.
