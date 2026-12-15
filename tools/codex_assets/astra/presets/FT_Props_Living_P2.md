# FT_Props_Living part 2/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes living furniture and fittings: beds, lockers, wardrobes, desks, chairs, kitchens, bathrooms, sofas, tables, shelves, lights, fans, plants.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 2 of 7 of FT_Props_Living
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Living are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P2.jpg`; your notes go in `README.md` under a heading `Part 2`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_Plant` | 1 x 1 | fabric | - | - | 15k | 01, 02, 03, 04, 06, 07, 12, 17, 18 | Potted tropical palm in a glazed pot. |
| `FT_P_Bollard` | 1 x 1 | steel | - | - | 15k | 01, 13 | Yellow steel bollard 1 m, concrete-filled. |
| `FT_P_DoubleBed` | 2 x 2 | timber | `FT_P_DoubleBed_Net` | - | 80k | 02, 18 | Teak double bed, linen in sage and off-white, two pillows, a folded throw; mosquito net frame as <Piece>_Net (hideable). |
| `FT_P_Bed` | 1 x 2 | steel | `FT_P_Bed_Net` | - | 40k | 03 | Single steel-frame bed, olive blanket, pillow, mosquito net on a frame as <Piece>_Net. |
| `FT_P_Bunk` | 1 x 2 | steel | `FT_P_Bunk_Net` | - | 40k | 03, 13 | Two-tier steel bunk with ladder, two mattresses, olive blankets, nets as <Piece>_Net. Sleeps two (code task). *(2 sleeping places)* |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
