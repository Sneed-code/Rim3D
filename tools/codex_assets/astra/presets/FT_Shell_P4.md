# FT_Shell part 4/8: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the building shell: walls, piers, fences, doors and gates. **This batch goes first and makes the shared material library** (`textures/`) every later batch reuses, so get the materials right here.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 4 of 8 of FT_Shell
Make ONLY the 5 pieces in the table below. The other parts of FT_Shell are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P4.jpg`; your notes go in `README.md` under a heading `Part 4`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_W_Mesh` | 1 x 1 | mesh | - | - | 30k | 03, 04, 06, 12 | Veranda insect screen: teak louvre dado (0-1.0 m), fine insect mesh above to 2.7 m, sage-green steel post at the cell's middle (holds the roof), top rail. Mostly see-through. |
| `FT_W_Rail` | 1 x 1 | steel | - | - | 30k | 02, 17, 18 | Veranda/gallery/balcony edge: sage-green steel post at the outer half (holds the roof, 3 m) with a 1.1 m handrail, mid rail and mesh infill along the cell; yellow-capped where steps meet it. |
| `FT_W_Lattice` | 1 x 1 | steel | - | - | 30k | 13 | Watchtower lattice: two angle-steel legs and cross bracing filling the 1 x 3 m cell side (stacks per level). |
| `FT_W_CabinWall` | 1 x 1 | steel | - | - | 30k | 13 | Watchtower cabin side: 1.0 m steel plate half wall, open window above with a corner post to 2.4 m. |
| `FT_W_SecWall` | 1 x 1 | concrete | `FT_W_SecWall_Wire` | - | 30k | 13 | Perimeter wall: 2.4 m precast concrete panel between sage-green posts, razor wire coil on top (separate object <Piece>_Wire), safety-orange stripe at the base. |

## Set previews and focus
- `previews/set_wall_run.png`: a 6 m exterior wall run on a plinth strip (pier, Block_A, Block_B, louvre, glass window, timber door, pier, vent, cooler wall) outside and inside views; `set_corners.png`: corner, tee and end piers with walls joining; `set_veranda.png`: a 4 x 3 m veranda ring of mesh screens with a screen door and rails; `set_doors.png`: every door with its leaf half open; `set_fences.png`: fences and gates on natural ground.
- Material sheet `previews/materials.png`: a sphere and a 1 m tile of every library material.
- Look hardest at concepts 01 warehouse, 03 barracks, 06 clinic, 11 prison, 13 gatehouse, 18 cottage.
