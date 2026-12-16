# FT_Props_Work part 2/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes work and power: racking, forklift, workshop machines, research benches, generator, batteries, solar, wind, tanks, hydroponics.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 2 of 7 of FT_Props_Work
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Work are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P2.jpg`; your notes go in `README.md` under a heading `Part 2`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_Forge` | 3 x 1 | steel | - | - | 40k | 08 | Brick forge with a steel hood and flue, coal bed glowing (emissive, flickers), tongs, quench tank at one end. |
| `FT_P_Anvil` | 1 x 1 | steel | - | - | 15k | 08 | Anvil on a hardwood stump with a hammer. |
| `FT_P_Lathe` | 3 x 1 | steel | `FT_P_Lathe_Chuck` | - | 40k | 08 | Metal lathe on a bench with a chuck (<Piece>_Chuck spins), swarf, tool rack. |
| `FT_P_DrillPress` | 1 x 1 | steel | - | - | 15k | 08 | Floor drill press, green paint. |
| `FT_P_FabBench` | 5 x 2 | steel | - | - | 120k | 08 | Fabrication bench 5 x 1 m with a robot arm, magnifier lamp, parts bins, screen (emissive). |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
