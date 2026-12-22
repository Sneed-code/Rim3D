# Jungle plant library (branch claude/project-thread-zpm2gg), 2026-12-22

99 kinds of plant, 770 models from young to dead with four detail levels each, chosen for every spot by climate, soil, wetness,
shade, salt and height. How it works: `docs/design/plant-library.md`.

- Cloud checks: all 42 sim test groups, `check_defs.py` and `uecheck.py` pass.
- Finished models and textures (1.2 GB) are on sneed's PC in `Rim3D_Codex\PlantLibrary`; never in this public repo (Fab licence).
- **Not yet compiled or run in Unreal**: the `PlantArt` commandlet, `UTerrainSubsystem::LoadPlantLibrary`, the new `Dry` / `Hang` parameters
  of `M_FoliageTex`. On the first PC test look at the import's time and memory, components and fps with the library on and off
  (`Terrain.PlantLibrary`), wind on vines, and leaf colour against the old plants.
- Forest props (vines, epiphytes, logs) are wired by the forest generator's thread.
- No PR until the coordinator says the line is clear.
