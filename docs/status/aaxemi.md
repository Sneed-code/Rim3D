# aaxemi: natural cliffs and terrain (cloud work done 2026-12-22; no PR until the coordinator gives a slot)

Built on zor194. One cliff system for inland and coast, one rock per map (granite, limestone, sandstone, basalt).
Design: `docs/design/natural-cliffs.md`.

Done: reshaped ranges and hilltops (`Map.cpp`), rock skin + scanned cliff courses + rubble + plants (`Cliffs.cpp`,
`data/defs/Rules/CliffScans.json`), textured preview (`tools/terrain_preview/cliffs_textured.py`), scan import steps
(`tools/cliffkit/scan_models.py`, `assets/cliff_scans_art.json`, `cliff-scans-*` in `tools/art_steps.json`),
Unreal drawing (`TerrainSubsystem`, `TerrainDressSubsystem`, `RockKitArtCommandlet` CliffLook), tests (`CliffTests.cpp`).
`simCoast` now puts a sea on the side of the map the world has it (world north is local y = 0, as the roads had it).

Scanned rock also covers waterfalls and dug walls, and small scans fill the bare spots; the old kit is no longer drawn.

Not proven: the Unreal code has never been compiled, and nothing of this was seen in the game. The new art steps have
never run on the PC. Frame cost of the scans (about 11,000 on a 1 km mountain map) is unmeasured.

For the merge with 5jsgwm: its `Map::carveWorldRiver` replaces `carveRivers` in generate: shape the coast after it and
keep the beds. `waterEdges` is on both branches (keep either); `simMapSettings` there also takes the site.

Preview tile: `simrun --seed 42 --size 1024 --days 0 --on-world --world-tile 2890 [--coast 90|180]`. Render one at a time
(10 GB RAM).

PAUSED 2026-12-22 16:50 QLD to save usage. Next: look at the new pictures (`/mnt/project-files/aaxemi/*_new.jpg`), post old against new of the same
spots, re-run the scenario ctests and the `scan_models.py` dry-run (its thick rims are new).
