# One real Thalassa district (2026-12-22)

sneed 2026-12-22: "do it all" (item: build one real Thalassa district, streets, buildings, shop signs and highways
together, matched to the concept art, with textured street-level pictures). Cloud only, branch
`claude/project-thread-dhl24z`, **no PR until the coordinator says the PC line is clear**.

- District: Harbourside round the night market (tile C4, layout A), picked because two concept pictures show it.
- `tools/citygen/district/` (new): plain C++ rules turn a layout tile plus the highways module's output into packed
  streets, a market lane, a square under the highway closed by a market hall, facades, cables, stalls, crowd places
  and shop frontages. 7 doctest cases. Rules: `docs/design/city-district-rules.md`, how to run: the folder's README.
- Shop signs, awnings and paint come from `simrun --shopfronts` (branch 72cfxk), highways from branch 3divcl, unchanged.
- `tools/signs/fonts.json`: LuckiestGuy moved to `apache/` upstream, link and licence fixed.
- **Preview only, unproven in Unreal:** the pictures are Blender Cycles renders. The rules are not called by the game,
  the `DX_*` pieces and materials are not Unreal assets yet, `HW_*` pieces stand in for highway parts the kits lack,
  and the crowd is posed figures where the game would have live pawns. Frame rate has not been measured.
- Next: bake the `DX_*` pieces to meshes, feed the placements into the city's instanced meshes, measure frame rate.
- Known faults: some long tunics let the trousers show through, people are barefoot and stiff, buildings beyond the
  detail radius are plain window grids up close.
- Pictures: project files `dhl24z/` (street, market, square, rooftops, and two side by side with the concept art).
