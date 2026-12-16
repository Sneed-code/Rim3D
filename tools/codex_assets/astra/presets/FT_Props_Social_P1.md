# FT_Props_Social part 1/8: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes prison, defence, trade, recreation, barn and HQ props.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 1 of 8 of FT_Props_Social
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Social are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P1.jpg`; your notes go in `README.md` under a heading `Part 1`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_CellBed` | 1 x 2 | steel | - | - | 40k | 11 | Steel cell bed bolted to the wall, thin mattress. |
| `FT_P_CellToilet` | 1 x 1 | steel | - | - | 15k | 11 | Stainless toilet-basin combo. |
| `FT_P_GuardDesk` | 2 x 1 | electronics | - | - | 40k | 11 | Guard desk with three CCTV screens (emissive), radio, logbook. |
| `FT_P_CCTV` | 1 x 1 | electronics | - | - | 15k | 11 | Wall camera on a bracket, red LED. *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_YardBench` | 2 x 1 | concrete | - | - | 40k | 11 | Concrete bench with a steel seat. |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
