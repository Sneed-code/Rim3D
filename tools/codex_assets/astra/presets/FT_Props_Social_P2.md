# FT_Props_Social part 2/8: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes prison, defence, trade, recreation, barn and HQ props.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 2 of 8 of FT_Props_Social
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Social are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P2.jpg`; your notes go in `README.md` under a heading `Part 2`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_PullUpBar` | 1 x 1 | steel | - | - | 15k | 11 | Pull-up/dip station, worn grips. |
| `FT_P_Sandbags` | 1 x 1 | fabric | - | - | 15k | 13 | Waist-high stacked sandbags (olive/tan), sagging naturally. |
| `FT_P_WeaponRack` | 2 x 1 | steel | - | 6 (Weapons) | 40k | 03, 11, 13 | Steel rifle rack with 6 upright slots and a shelf; weapons stored are shown in them. |
| `FT_P_Searchlight` | 1 x 1 | steel | `FT_P_Searchlight_Head` | - | 15k | 13 | Searchlight on a yoke; the head <Piece>_Head turns, lens emissive. |
| `FT_P_MarketCounter` | 3 x 1 | timber | - | 3 (Items) | 40k | 14 | Timber market counter with a scale and a cash box; 3 top slots show items for sale. |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
