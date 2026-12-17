# FT_Shell part 6/8: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the building shell: walls, piers, fences, doors and gates. **This batch goes first and makes the shared material library** (`textures/`) every later batch reuses, so get the materials right here.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 6 of 8 of FT_Shell
Make ONLY the 5 pieces in the table below. The other parts of FT_Shell are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P6.jpg`; your notes go in `README.md` under a heading `Part 6`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_D_Inner` | 1 x 1 | timber | `FT_D_Inner_Leaf` | - | 35k (leaf included) | 01, 02, 03, 04, 06, 07, 09, 10, 11, 14, 15, 16, 17, 18 | Interior flush timber door 0.82 x 2.04 m, painted frame, kick plate. *(leaf motion hinge)* |
| `FT_D_Screen` | 1 x 1 | mesh | `FT_D_Screen_Leaf` | - | 35k (leaf included) | 03, 04, 06, 12 | Veranda screen door: teak frame, insect mesh, spring closer, in the mesh-screen wall. *(leaf motion hinge)* |
| `FT_D_Steel` | 1 x 1 | steel | `FT_D_Steel_Leaf` | - | 35k (leaf included) | 05, 06, 11, 13, 14 | Security steel door 0.9 x 2.1 m: heavy frame, vision slot, deadbolt, hazard-stripe jambs. *(leaf motion hinge)* |
| `FT_D_Cold` | 1 x 1 | panel | `FT_D_Cold_Leaf`, `FT_D_Cold_Strips` | - | 35k (leaf included) | 04, 05 | Insulated cold-room door: white panel leaf with heavy chrome hinges and latch, strip curtain behind it as <Piece>_Strips (sways), frost round the seal. *(leaf motion hinge)* |
| `FT_D_Bars` | 1 x 1 | steel | `FT_D_Bars_Leaf` | - | 35k (leaf included) | 11, 16, 17 | Cell/cage gate: steel bars in a frame with a food slot and a heavy lock, slides sideways into the wall. *(leaf motion slide)* |

## Set previews and focus
- `previews/set_wall_run.png`: a 6 m exterior wall run on a plinth strip (pier, Block_A, Block_B, louvre, glass window, timber door, pier, vent, cooler wall) outside and inside views; `set_corners.png`: corner, tee and end piers with walls joining; `set_veranda.png`: a 4 x 3 m veranda ring of mesh screens with a screen door and rails; `set_doors.png`: every door with its leaf half open; `set_fences.png`: fences and gates on natural ground.
- Material sheet `previews/materials.png`: a sphere and a 1 m tile of every library material.
- Look hardest at concepts 01 warehouse, 03 barracks, 06 clinic, 11 prison, 13 gatehouse, 18 cottage.
