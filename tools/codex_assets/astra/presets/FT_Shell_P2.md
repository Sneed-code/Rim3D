# FT_Shell part 2/8: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the building shell: walls, piers, fences, doors and gates. **This batch goes first and makes the shared material library** (`textures/`) every later batch reuses, so get the materials right here.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 2 of 8 of FT_Shell
Make ONLY the 5 pieces in the table below. The other parts of FT_Shell are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P2.jpg`; your notes go in `README.md` under a heading `Part 2`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_W_Slit` | 1 x 1 | block | - | - | 30k | 13 | Thick block wall with a horizontal firing slit (1.2-1.5 m) and a sandbag sill inside, steel slit frame. |
| `FT_W_Heavy` | 1 x 1 | block | - | - | 30k | 11, 13, 14 | Reinforced block wall (prison, armoury, store): plain render, steel corner angles, no openings, both faces hard. |
| `FT_W_Pier` | 1 x 1 | block | - | - | 30k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18 | Where walls meet (corner, tee, cross, end): a block pier with the sage-green steel portal post (0.2 m RHS) built in, downpipe clips; finishes on all four sides so any join looks right. *(placed by the game automatically)* |
| `FT_W_PierInner` | 1 x 1 | block | - | - | 30k | 02, 04, 05, 06, 07, 10, 11, 13, 14, 15, 16, 18 | Interior junction pier: painted block both ways, no plinth band showing (floors run to it). *(placed by the game automatically)* |
| `FT_W_Inner` | 1 x 1 | block | - | - | 30k | 02, 04, 09, 10, 11, 14, 15, 16, 17 | Interior partition: painted block both faces, skirting, a power outlet and switch on one face. |

## Set previews and focus
- `previews/set_wall_run.png`: a 6 m exterior wall run on a plinth strip (pier, Block_A, Block_B, louvre, glass window, timber door, pier, vent, cooler wall) outside and inside views; `set_corners.png`: corner, tee and end piers with walls joining; `set_veranda.png`: a 4 x 3 m veranda ring of mesh screens with a screen door and rails; `set_doors.png`: every door with its leaf half open; `set_fences.png`: fences and gates on natural ground.
- Material sheet `previews/materials.png`: a sphere and a 1 m tile of every library material.
- Look hardest at concepts 01 warehouse, 03 barracks, 06 clinic, 11 prison, 13 gatehouse, 18 cottage.
