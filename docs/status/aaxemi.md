# aaxemi: natural cliffs and terrain (PAUSED 2026-12-22 to save usage; no PR)

Built on zor194. One cliff system for inland and coast, one rock per map (granite, limestone, sandstone, basalt).

Done: reshaped ranges and hilltops (`Map.cpp`), rock skin + scanned cliff courses + rubble + plants (`Cliffs.cpp`,
`data/defs/Rules/CliffScans.json`), textured preview (`tools/terrain_preview/cliffs_textured.py`), scan import steps
(`tools/cliffkit/scan_models.py`, `assets/cliff_scans_art.json`, `cliff-scans-*` in `tools/art_steps.json`),
Unreal drawing (`TerrainSubsystem`, `TerrainDressSubsystem`, `RockKitArtCommandlet` CliffLook).

Checked: everything builds in the cloud; check_defs and uecheck pass; one scan (Cliff_Blocks) went through the import prep.
NOT checked: **the C++ tests have not been run**; Unreal code never compiled or seen; the other 20 scans' import prep.

Next:
1. Run ctest. TerrainRulesTests about the old kit on natural walls likely need `cliffs.on = false`; watch MountainTests
   (climb rate, 70 m peak) and save/hash tests. Add tests: walk clearance, nothing across tunnels, chunk refresh equals a
   full build, one rock per map, skin meets the ground, waterfalls kept clear.
2. Dry-run scan_models.py for all scans (`--megascans DIR`).
3. Preview: leaves a bit dark, a few thin shelves left near the top; full-size coast, foot and beach shots; old against new.
   Tile: `simrun --seed 42 --size 1024 --on-world --world-tile 2890 [--coast 90|180]`. Render one at a time (10 GB RAM).
4. `docs/design/natural-cliffs.md`, terrain-rules.md update.
5. From thread 5jsgwm (branch claude/project-thread-5jsgwm): simCoast negates dy, so north seas land south; world north is
   local y = 0, drop the minus. Its Map::carveWorldRiver replaces carveRivers in generate: shape the coast after it and
   keep the beds. waterEdges is on both branches (keep either); simMapSettings there also takes the site.
