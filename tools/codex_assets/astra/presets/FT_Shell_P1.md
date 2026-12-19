# FT_Shell part 1/8: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the building shell: walls, piers, fences, doors and gates. **This batch goes first and makes the shared material library** (`textures/`) every later batch reuses, so get the materials right here.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 1 of 8 of FT_Shell
Make ONLY the 5 pieces in the table below. The other parts of FT_Shell are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P1.jpg`; your notes go in `README.md` under a heading `Part 1`.
This first part also makes the shared material library (`textures/`) every later job reuses: get every material to final quality here, with the material sheet preview.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_W_Block_A` | 1 x 1 | block | - | - | 30k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 12, 13, 14, 15, 16, 17, 18 | Exterior wall: 0.5 m concrete plinth band at the foot (z -0.5 to 0, below the floor: the wall stands on the plinth, flush with the plinth face, with a drip groove), then rendered concrete block (off-white, weathered, mould streaks under sills, red-dust splash at the foot) from the floor (z 0) to 3.0 m; a sage-green steel girt at 2.4 m. Inside face painted block, light warm grey. |
| `FT_W_Block_B` | 1 x 1 | block | - | - | 30k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 12, 13, 14, 15, 16, 17, 18 | As FT_W_Block_A with different staining, a conduit run and a small vent brick; used on every other cell. |
| `FT_W_Louvre` | 1 x 1 | timber | `FT_W_Louvre_Blades` | - | 30k | 01, 02, 03, 04, 06, 07, 08, 09, 10, 12, 13, 14, 15, 16, 17, 18 | Block wall with a teak louvre window (0.9-2.2 m): sage-green steel frame, 8 angled teak blades as separate object <Piece>_Blades (pivot on the blade axis line, so the game can open/close them), insect mesh behind, safety-orange stencil tick on the frame. |
| `FT_W_Vent` | 1 x 1 | block | - | - | 30k | 01, 02, 03, 04, 06, 08, 09, 10, 11, 13, 14, 15, 16, 17, 18 | Block wall with a high teak louvre vent band (2.2-2.8 m) for cross-ventilation (as along every concept's eaves). |
| `FT_W_Glass` | 1 x 1 | glass | `FT_W_Glass_Glass` | - | 30k | 07 | Block wall with a steel-framed glass window (0.9-2.4 m), the 6 mm pane a separate object <Piece>_Glass. |

## Set previews and focus
- `previews/set_wall_run.png`: a 6 m exterior wall run on a plinth strip (pier, Block_A, Block_B, louvre, glass window, timber door, pier, vent, cooler wall) outside and inside views; `set_corners.png`: corner, tee and end piers with walls joining; `set_veranda.png`: a 4 x 3 m veranda ring of mesh screens with a screen door and rails; `set_doors.png`: every door with its leaf half open; `set_fences.png`: fences and gates on natural ground.
- Material sheet `previews/materials.png`: a sphere and a 1 m tile of every library material.
- Look hardest at concepts 01 warehouse, 03 barracks, 06 clinic, 11 prison, 13 gatehouse, 18 cottage.
