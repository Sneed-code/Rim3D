# FT_Props_Care part 5/5: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes food, medicine and chemistry: mess tables, kitchen, cold racks, hospital, refinery, brewery, drug lab.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 5 of 5 of FT_Props_Care
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Care are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P5.jpg`; your notes go in `README.md` under a heading `Part 5`.
This is the batch's LAST part: after your pieces, also make the batch's set previews (below) from all parts' pieces and then the batch's `contact_sheet.jpg`.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_DrumRack` | 2 x 1 | steel | - | 4 (Fuel, Items) | 40k | 16 | Two-level drum rack, 4 slots: stored chemfuel/barrels are shown as drums. |
| `FT_P_BrewKettle` | 2 x 2 | steel | - | - | 80k | 16 | Copper-clad brew kettle and mash tun on a platform with a stair, steam vent. |
| `FT_P_FermentTank` | 1 x 1 | steel | - | - | 15k | 16 | Conical stainless fermenter on legs, valve. |
| `FT_P_Barrel` | 1 x 1 | timber | - | - | 15k | 16 | Oak barrel on a cradle with a tap and airlock. |
| `FT_P_DrugLab` | 3 x 1 | steel | `FT_P_DrugLab_Glass` | - | 40k | 16 | Chemistry bench: glassware, hot plate, balance, fume hood (glass sash <Piece>_Glass). |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
