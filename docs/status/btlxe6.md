# Rule-based cliffs and hills (btlxe6, 2026-12-21)

sneed: "get astra to write the rules", Claude does the job. Built on the mountains branch (PR 665, not merged yet) plus
main. No PR until the PR test line is clear.

- **Sim (Astra, two passes, cloud):** erosion on hills and ranges (`TerrainShape.cpp`), the rock kit laid by rules
  (`TerrainDress`: faces, corners, lips, feet, boulders, waterfall rocks; moss, wet, lean and tint per piece), ground cover
  per cell (bare rock, scree, moss, fern, grass, wet; blurred over 5 m), wild plant habitats by cover. All numbers in
  `data/defs/Rules/TerrainRules.json`. Tests `TerrainRulesTests.cpp`. Flat 16 m plots lose under 0.3 points; map
  generation about +190 ms; dressing about 110 ms, ~50-60k pieces on a 1 km map. Design: `docs/design/terrain-rules.md`.
- **Unreal (Claude):** `UTerrainDressSubsystem` draws the pieces (instanced, 128 m regions, moss/wet as custom data;
  `TerrainDress.Enable`, `TerrainDress.FlipY`, `TerrainDress.CullM`). `TerrainSubsystem` sets rock faces back 85 cm behind
  the kit (`Terrain.RockFaceRecessCm`) and tints the ground and ground-cover density by the cover.
- **Art:** steps `rock-kit-install` (Astra's kit GLBs from Rim3D_Codex\_backlog), `rock-kit-models` (Blender cut, one model
  per piece, `assets/rock_kit.json`), `rock-kit-art` (GunArt, Nanite), `rock-kit-look` (`RockKitArt` commandlet: M_RockPBR).
- Previews (Blender in the cloud): project files `btlxe6/terrain_rules_before_after.jpg`.
- **Not yet seen in Unreal.** First PC run must check: piece facing (FlipY), the set-back faces, Nanite cost, the rock
  material. Large-map saves made before this load a different land.
- Kit gap Astra names: a 3 x 1 x 0.8 m recessed ledge to break long vertical joints (not made).
