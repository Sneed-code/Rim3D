# FT_Shell part 3/8: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the building shell: walls, piers, fences, doors and gates. **This batch goes first and makes the shared material library** (`textures/`) every later batch reuses, so get the materials right here.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 3 of 8 of FT_Shell
Make ONLY the 5 pieces in the table below. The other parts of FT_Shell are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P3.jpg`; your notes go in `README.md` under a heading `Part 3`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_W_Tile` | 1 x 1 | block | - | - | 30k | 02, 03, 06, 18 | Interior partition faced both sides with white 100 mm glazed tiles to 2.1 m then paint (clinic, wet rooms). |
| `FT_W_GlassInner` | 1 x 1 | glass | `FT_W_GlassInner_Glass` | - | 30k | 01, 07 | Interior partition: 0.9 m block dado then steel-framed glazing to 2.7 m; pane object <Piece>_Glass. |
| `FT_W_Panel` | 1 x 1 | panel | - | - | 30k | 04, 05 | Cold-store partition: 100 mm white insulated sandwich panel, aluminium cover strips, frost at the foot. |
| `FT_W_Cage` | 1 x 1 | mesh | - | - | 30k | 11, 16, 17 | Steel weld-mesh cage panel 3 m tall in a sage-green RHS frame (armoury, chemical cage, prison yard), see-through. |
| `FT_W_Hatch` | 1 x 1 | steel | - | - | 30k | 04 | Inner wall with a 1.0 m wide serving hatch: stainless counter at 0.95 m, roller shutter box above. |

## Set previews and focus
- `previews/set_wall_run.png`: a 6 m exterior wall run on a plinth strip (pier, Block_A, Block_B, louvre, glass window, timber door, pier, vent, cooler wall) outside and inside views; `set_corners.png`: corner, tee and end piers with walls joining; `set_veranda.png`: a 4 x 3 m veranda ring of mesh screens with a screen door and rails; `set_doors.png`: every door with its leaf half open; `set_fences.png`: fences and gates on natural ground.
- Material sheet `previews/materials.png`: a sphere and a 1 m tile of every library material.
- Look hardest at concepts 01 warehouse, 03 barracks, 06 clinic, 11 prison, 13 gatehouse, 18 cottage.
