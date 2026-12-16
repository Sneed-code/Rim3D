# FT_Props_Work part 3/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes work and power: racking, forklift, workshop machines, research benches, generator, batteries, solar, wind, tanks, hydroponics.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 3 of 7 of FT_Props_Work
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Work are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P3.jpg`; your notes go in `README.md` under a heading `Part 3`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_TailorBench` | 3 x 1 | timber | - | - | 40k | 08 | Sewing bench with an electric sewing machine, cutting mat, fabric rolls on a rack. |
| `FT_P_Stonecutter` | 3 x 1 | steel | `FT_P_Stonecutter_Blade` | - | 40k | 08 | Wet saw table with a diamond blade (<Piece>_Blade), water tray, stone blocks. |
| `FT_P_ToolWall` | 2 x 1 | steel | - | - | 40k | 08 | Pegboard tool wall over a red roller cabinet (tools hang in outline). *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_CraneBeam` | 1 x 1 | steel | - | - | 15k | 08 | 1 m segment of a yellow overhead gantry beam hung at 2.9 m; FT_P_CraneHoist is the hoist segment. *(hangs from the ceiling: its top is the fixing plate; the import hangs it under the 2.75 m ceiling)* |
| `FT_P_CraneHoist` | 1 x 1 | steel | `FT_P_CraneHoist_Hook` | - | 15k | 08 | Beam segment with the chain hoist, hook <Piece>_Hook (swings). *(hangs from the ceiling: its top is the fixing plate; the import hangs it under the 2.75 m ceiling)* |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
