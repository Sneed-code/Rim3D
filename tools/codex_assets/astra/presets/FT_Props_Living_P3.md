# FT_Props_Living part 3/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes living furniture and fittings: beds, lockers, wardrobes, desks, chairs, kitchens, bathrooms, sofas, tables, shelves, lights, fans, plants.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 3 of 7 of FT_Props_Living
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Living are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P3.jpg`; your notes go in `README.md` under a heading `Part 3`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_Footlocker` | 1 x 1 | steel | `FT_P_Footlocker_Lid` | 1 (Apparel, Weapons, Items) | 15k | 03, 13 | Olive steel footlocker 0.9 x 0.45 x 0.45 m; lid as <Piece>_Lid (opens); inside one slot shows the stored items. |
| `FT_P_Wardrobe` | 2 x 1 | timber | `FT_P_Wardrobe_DoorL`, `FT_P_Wardrobe_DoorR` | 6 (Apparel) | 40k | 02, 18 | Teak two-door wardrobe 2.0 m tall, doors as <Piece>_DoorL/_DoorR; hanging rail and shelves inside are slots (clothes stored are shown on the rail). |
| `FT_P_Locker` | 1 x 1 | steel | `FT_P_Locker_Door` | 2 (Apparel) | 15k | 02, 11, 13, 15 | Bank of two grey steel lockers with vents and padlocks; door <Piece>_Door; slots inside. |
| `FT_P_Desk` | 2 x 1 | timber | - | - | 40k | 01, 02, 06, 13 | Teak and steel desk with a drawer pedestal, desk lamp (emissive), a few papers. |
| `FT_P_Chair` | 1 x 1 | timber | - | - | 15k | 02, 03, 04, 11, 12, 13, 17, 18 | Teak slat chair on a steel frame. |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
