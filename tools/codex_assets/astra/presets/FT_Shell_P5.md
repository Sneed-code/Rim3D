# FT_Shell part 5/8: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the building shell: walls, piers, fences, doors and gates. **This batch goes first and makes the shared material library** (`textures/`) every later batch reuses, so get the materials right here.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 5 of 8 of FT_Shell
Make ONLY the 5 pieces in the table below. The other parts of FT_Shell are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P5.jpg`; your notes go in `README.md` under a heading `Part 5`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_W_Cooler` | 1 x 1 | steel | `FT_W_Cooler_Fan`, `FT_W_Cooler_FanOut` | - | 30k | 05 | Block wall with a cold-room evaporator inside (fan as <Piece>_Fan, spins) and on the outside (-Y) a condensing unit on brackets under a small corrugated shade roof (outdoor fan <Piece>_FanOut). Outside unit may stand 0.8 m proud. |
| `FT_W_PenRail` | 1 x 1 | steel | - | - | 12k | 15 | Animal pen divider: 1.3 m galvanised tube rails on sage-green posts, kick board at the foot. |
| `FT_Fence_Mesh` | 1 x 1 | mesh | - | - | 12k | 09, 14 | Compound fence: 2.1 m chain-link on sage-green posts with a top rail and three strands of barbed wire. |
| `FT_Fence_Paddock` | 1 x 1 | timber | - | - | 12k | 15 | Paddock post-and-rail: weathered hardwood posts, three rails, galvanised wire mesh at the foot. |
| `FT_D_Timber` | 1 x 1 | timber | `FT_D_Timber_Leaf` | - | 35k (leaf included) | 01, 02, 03, 04, 06, 07, 08, 10, 12, 13, 15, 16, 17, 18 | Exterior teak door 0.9 x 2.1 m with a louvred upper panel, brass lever, caged bulkhead light over it (emissive), sage-green steel frame in the block wall. Leaf hinges, swings in. *(leaf motion hinge)* |

## Set previews and focus
- `previews/set_wall_run.png`: a 6 m exterior wall run on a plinth strip (pier, Block_A, Block_B, louvre, glass window, timber door, pier, vent, cooler wall) outside and inside views; `set_corners.png`: corner, tee and end piers with walls joining; `set_veranda.png`: a 4 x 3 m veranda ring of mesh screens with a screen door and rails; `set_doors.png`: every door with its leaf half open; `set_fences.png`: fences and gates on natural ground.
- Material sheet `previews/materials.png`: a sphere and a 1 m tile of every library material.
- Look hardest at concepts 01 warehouse, 03 barracks, 06 clinic, 11 prison, 13 gatehouse, 18 cottage.
