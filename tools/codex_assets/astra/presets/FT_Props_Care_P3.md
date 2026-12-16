# FT_Props_Care part 3/5: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes food, medicine and chemistry: mess tables, kitchen, cold racks, hospital, refinery, brewery, drug lab.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 3 of 5 of FT_Props_Care
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Care are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P3.jpg`; your notes go in `README.md` under a heading `Part 3`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_OpTable` | 1 x 2 | steel | - | - | 40k | 06 | Surgical table with a twin-head operating light on an arm (lights emissive), instrument tray. |
| `FT_P_Monitor` | 1 x 1 | electronics | - | - | 15k | 06, 11 | Vitals monitor on a wheeled stand, screen emissive with traces. |
| `FT_P_MedCabinet` | 1 x 1 | steel | `FT_P_MedCabinet_Glass` | 4 (Medicine) | 15k | 06, 11 | White steel cabinet with glass doors (<Piece>_Glass), 4 slots (medicine stored is shown). |
| `FT_P_MedShelf` | 2 x 1 | steel | - | 8 (Medicine, Drugs) | 40k | 06 | Locked white steel shelving, 8 slots. |
| `FT_P_MedFridge` | 1 x 1 | steel | `FT_P_MedFridge_Door` | 3 (Medicine) | 15k | 06 | Glass-door pharmacy fridge, 3 slots. |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
