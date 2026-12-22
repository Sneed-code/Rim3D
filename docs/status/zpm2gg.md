# Jungle plant library (branch claude/project-thread-zpm2gg) - PAUSED 2026-12-22 00:35 UTC to save usage

Done:
- `tools/plants/`: leaf cutter (`atlas.py`), barks, leafy-branch maker (`sprays.py`), mesh kit with 4 detail levels (`kit.py`), recipes, scans list, `build.py`, `render.py`. Full build made 99 kinds, 773 models, 129 texture sets.
- `data/defs/Rules/PlantModels.json` (what was built) and `PlantLibrary.json` (climate, soil, wetness, salt, shade, altitude per kind).
- `colony::PlantLibrary` + `PlantLibraryTests.cpp`: 8 of 8 new tests pass on their own. The full sim build and full test run have NOT finished yet; uecheck not run (no game/Source change).

Stopped at:
- `tools/plants/preview/scene.py` (eye-level jungle scenes: forest, mangrove, cloud, river; uses `pick.cpp`, the game's own picker) crashes with a segmentation fault after about 4 s, before rendering. Not yet debugged. Its paths point at the cloud container's `/home/user/jp`.
- Real reference photos were being fetched from Wikimedia Commons to `/home/user/jp/photos` (rate limited, list.txt has licence and author).

Next: fix the scene, compare with real photos, show sneed; licence list per scan; `docs/design/plants.md`; Unreal import commandlet and TerrainSubsystem use; full tests; ship models to the PC (never into this public repo: Fab licence). No PR until the coordinator says the line is clear.
