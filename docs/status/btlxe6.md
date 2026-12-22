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
- **Neon (gemini-4-neon-high, two passes, 2026-12-21):** pieces seated by footprint (no floating boulders, none on cliff
  lips, test), cliff seams broken by staggered/overlapping faces plus seam covers. 68 ground texture layers in
  `assets/terrain_textures.json` (12 variant groups, 4-8 photo-scanned CC0 sets each; test: 3+ variants per surface) and
  67 prop kinds in `assets/terrain_props.json` (40 new Poly Haven scans, the rest reused Megascans/Poly Haven meshes);
  61-65 kinds used per 1 km map, ~53-67k pieces, dressing ~230-290 ms.
- **Wiring (Claude):** `TerrainMaterials` packs the variant sets into one colour + one normal texture array and blends them
  in as ~18 m patches (`variantPools` in terrain_textures.json, material params `VarOn`/`VarPatch`). `M_RockPBR` lays a
  scanned rock detail texture on the kit in world space (`DetailStrength`). Props: cloud converts the Poly Haven GLBs to
  Rim3D_Codex\_backlog\TerrainProps; steps `terrain-props-install`/`-models`/`-art` (`assets/terrain_props_art.json`).
  `UTerrainDressSubsystem` finds reused meshes by `meshPath` in terrain_props.json, else by name.
- Previews with the real props: project files `btlxe6/terrain_rules_neon_pass2.jpg`.
- **Untested on the PC:** the new terrain shader code (texture array sampling), RockKitArt detail, prop imports.
