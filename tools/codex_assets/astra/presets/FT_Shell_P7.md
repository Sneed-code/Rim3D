# FT_Shell part 7/8: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the building shell: walls, piers, fences, doors and gates. **This batch goes first and makes the shared material library** (`textures/`) every later batch reuses, so get the materials right here.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 7 of 8 of FT_Shell
Make ONLY the 5 pieces in the table below. The other parts of FT_Shell are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P7.jpg`; your notes go in `README.md` under a heading `Part 7`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_D_Roller` | 1 x 1 | steel | `FT_D_Roller_Leaf` | - | 35k (leaf included) | 01, 08, 09, 10, 14, 15 | 1 m segment of a ribbed steel roller door 2.6 m tall (neighbours make one door), the curtain rolls up into a drum hood; a short cantilevered corrugated awning above the opening outside; yellow bollard at free ends. *(leaf motion lift, 2.6 m)* |
| `FT_D_Gate` | 1 x 1 | steel | `FT_D_Gate_Leaf` | - | 35k (leaf included) | 13 | 1 m segment of the gatehouse's sliding vehicle gate: sage-green steel frame with diagonal bracing and plate, hazard stripes on the leading edge, wheel at the foot; slides sideways. *(leaf motion slide)* |
| `FT_D_FenceGate` | 1 x 1 | mesh | `FT_D_FenceGate_Leaf` | - | 35k (leaf included) | 09, 14 | Chain-link gate leaf in a sage-green frame with drop bolt, matching FT_Fence_Mesh. *(leaf motion hinge)* |
| `FT_D_RailGate` | 1 x 1 | steel | `FT_D_RailGate_Leaf` | - | 35k (leaf included) | 02, 13, 18 | Low gate in a veranda rail: sage-green frame, mesh infill, self-closing hinge. *(leaf motion hinge)* |
| `FT_D_PenGate` | 1 x 1 | steel | `FT_D_PenGate_Leaf` | - | 35k (leaf included) | 15 | Galvanised tube pen gate on a sage-green post, chain latch. *(leaf motion hinge)* |

## Set previews and focus
- `previews/set_wall_run.png`: a 6 m exterior wall run on a plinth strip (pier, Block_A, Block_B, louvre, glass window, timber door, pier, vent, cooler wall) outside and inside views; `set_corners.png`: corner, tee and end piers with walls joining; `set_veranda.png`: a 4 x 3 m veranda ring of mesh screens with a screen door and rails; `set_doors.png`: every door with its leaf half open; `set_fences.png`: fences and gates on natural ground.
- Material sheet `previews/materials.png`: a sphere and a 1 m tile of every library material.
- Look hardest at concepts 01 warehouse, 03 barracks, 06 clinic, 11 prison, 13 gatehouse, 18 cottage.
