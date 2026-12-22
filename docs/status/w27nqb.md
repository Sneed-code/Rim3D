# Generated forests, ruins, caves and houses in the game (2026-12-22)

sneed 2026-12-22: "show me how realistic it can get", "do it all". Second quality pass on the forest, interior and highway
generators, and the generators wired into the sim. Detail: `docs/design/procgen.md`.

- **Sim:** `ForestGen`, `RuinGen`, `CaveGen`, `InteriorGen` moved from `tools/procgen` into the plugin; `Procgen` runs them
  for every map of 192 m or more; `ProcDress` holds the cosmetic pieces. Settlements of walled-in factions have four houses
  with real rooms. Rules in `data/defs/Rules/{Forest,Ruin,Cave,Interior}Rules.json`, new plants in
  `data/defs/Things/ForestPlants.json`.
- **Unreal:** `UProcDressSubsystem` draws the pieces. **Written in the cloud, never compiled or run in Unreal.** Kinds whose
  mesh is not in the project are skipped, and most scanned pieces are not imported yet: that needs an art step.
- **Old saves:** maps are shaped anew from the seed, so big maps in old saves can get rock or trees in new places.
- **Not wired:** highways (wait for the city generator, in `tools/procgen/highways`), gun and vehicle part kits (their parts
  have no meshes yet, so a variant would look like the gun it came from), clutter and wall fittings inside houses.
- Preview pictures (`tools/procgen/*/previews`) are Blender renders with the real free scans, not the game.

## Paused here (2026-12-22 00:35 UTC, to save usage)

- **The game code has not been tested.** The sim library compiles; the test programs were still building, no test was run
  since the wiring. Next: `ninja -C build -j4 colonysim_tests simrun` (no Blender beside it, 15 GB of memory), run the
  "Forest:", "Ruins:", "Caves:", "Interiors:", "Procgen:" and settlement tests, then the whole suite in shards.
  `MapGenTests.cpp` counts `AncientWall` and other fixed-seed tests on maps of 192 m or more may need new numbers.
  Then the speed of making a 512 m and 1 km map, and a look at a `simrun --png` map.
- `tools/uecheck.py` gives 3 problems, all in files this branch did not touch (`SmokeTestClothes`, `SmokeTestHoles`,
  `SmokeTestWalls`: `HitPoints` without `ShopRow.h`). Check whether main has them too, fix before a PR.
- Pictures: forest trail done and near photo quality; bamboo needs another camera; mangrove, cloud forest and kapok to
  render. Kitchen re-rendered with the right tile size (not looked at); living room, bedroom and the first highway view to
  look at and correct. Render one at a time. Then the pass 1 against pass 2 pictures and the REPORT files.
- No PR until the coordinator says the line is clear.
