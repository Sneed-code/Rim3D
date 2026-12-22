# CV pass 2 (last pass) — review of pass 1 by Claude
Pass 1 built and tests pass (8/8). Keep the code and data; fix these.
- Finish anything pass 1 left out (REPORT.md was not written when the quota stopped you; check every deliverable).
- Previews show only the outside of a grey block: we cannot judge the caves. Render cutaways (roof hidden above a
  height, section cut) and eye-level views INSIDE: tunnel, chamber with stalactites/flowstone and pool, skylight
  shaft with light beam, cenote from the rim and from the water, mine adit with timber sets, rails, cart, lamps.
  Use the light rules you wrote (emissive lamps, dark fog) so we see the mood.
- Mountain mass looks like a flat-topped blocky slab: caves must work inside the real ranges (TerrainShape erosion);
  entrances should sit at cliff feet, river exits, sea cliffs, sinkholes, not on flat tops; show that on a real
  simrun range if you can read the map export (`simrun --dress-json`), else a heightfield that looks like one.
- Tunnel walls: break the voxel staircase look with rock kit pieces (assets/rock_kit.json) and wall noise rules.
- Mines: spoil heaps sized by tunnel volume, collapsed section with rubble cone, rail spurs, ventilation shaft.
- Use real scan colours (download 1K diffuse of chosen sets). Make `out/previews/pass1_vs_pass2.jpg`. Update REPORT.md.
