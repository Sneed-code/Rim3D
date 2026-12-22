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

## Checked and open (2026-12-22)

- All 2,195 sim tests and all simrun checks pass in the cloud, the highway tests too (11). `check_defs.py` and `uecheck.py`
  pass. A 1 km jungle map with ruins and caves takes about 3 s to make, 512 m about 1 s.
- `SimSettings::ruins = false` makes a map without ruins, for tests that count things: ruins hold loot.
- The colony (seeds 3, 7) and house (42, 7) play-throughs pass. They found two faults, both fixed: colonists fetched jelly
  from living hives and died there (hive jelly and ruin loot now start forbidden, as in RimWorld), and they cleaned far
  caves (cleaning is only for the home area, and hives and ruins never make home area).
- **Plants:** the plant library (branch `claude/project-thread-zpm2gg`, `docs/design/plant-library.md`) covers the forest's
  roots, logs, lianas, epiphytes and moss. Once both branches are in main, let `UProcDressSubsystem` ask
  `colony::PlantLibrary::pick` for those groups instead of looking for a mesh by name.
- **Known flaws in the pictures:** a ramp's barrier end sticks into the street under the stacked interchange; open sand by
  the bamboo river looks bare.
- **Open:** compile and look at it in Unreal; an art step that imports the scanned pieces the rules name; the city generator
  has to take the highways; better trees for kapok, mangrove, tree fern (existing meshes stand in, the plant library
  has them).
- No PR until the coordinator says the line is clear. Merge main first.
