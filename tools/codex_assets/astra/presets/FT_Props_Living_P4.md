# FT_Props_Living part 4/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes living furniture and fittings: beds, lockers, wardrobes, desks, chairs, kitchens, bathrooms, sofas, tables, shelves, lights, fans, plants.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 4 of 7 of FT_Props_Living
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Living are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P4.jpg`; your notes go in `README.md` under a heading `Part 4`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_OfficeChair` | 1 x 1 | fabric | - | - | 15k | 01, 06, 13, 17 | Grey mesh office chair on castors. |
| `FT_P_Kitchenette` | 2 x 1 | steel | - | - | 40k | 02 | Kitchenette bench: two-plate hob, small sink, teak top, sage-green cupboards, shelf above with a kettle. |
| `FT_P_KitchenBench` | 3 x 1 | steel | - | - | 40k | 18 | Family kitchen run: oven and four-plate cooker, sink, teak top, open shelves with jars above. |
| `FT_P_Fridge` | 1 x 1 | steel | `FT_P_Fridge_Door` | 3 (Food) | 15k | 02, 18 | Stainless upright fridge 1.8 m, door <Piece>_Door; three shelf slots inside show the food stored. |
| `FT_P_Shower` | 1 x 1 | glass | `FT_P_Shower_Glass` | - | 15k | 02, 03, 18 | Tiled shower corner with glass screen (<Piece>_Glass), chrome rose, drain. |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
