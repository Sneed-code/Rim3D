# FT_Props_Living part 1/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes living furniture and fittings: beds, lockers, wardrobes, desks, chairs, kitchens, bathrooms, sofas, tables, shelves, lights, fans, plants.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 1 of 7 of FT_Props_Living
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Living are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P1.jpg`; your notes go in `README.md` under a heading `Part 1`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_CeilingLight` | 1 x 1 | steel | - | - | 15k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18 | Pendant industrial light: enamel shade, cage, warm LED (emissive), hangs from a 3 m ceiling. *(hangs from the ceiling: its top is the fixing plate; the import hangs it under the 2.75 m ceiling)* |
| `FT_P_CeilingFan` | 1 x 1 | steel | `FT_P_CeilingFan_Blades` | - | 15k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 12, 13, 14, 15, 16, 17, 18 | 1.4 m ceiling fan, 4 timber-look blades as <Piece>_Blades (spins), brushed motor. *(hangs from the ceiling: its top is the fixing plate; the import hangs it under the 2.75 m ceiling)* |
| `FT_P_WallLight` | 1 x 1 | steel | - | - | 15k | 05 | Caged bulkhead wall light (emissive). *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_Extinguisher` | 1 x 1 | steel | - | - | 15k | 01, 04, 08, 09, 16 | Red extinguisher on a wall bracket with a sign plate (no text, pictogram only). *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_RainTank` | 1 x 1 | steel | - | - | 15k | 01, 04, 05, 07, 10, 12, 14, 18 | Sage-green 2,000 l corrugated poly rain tank on a block stand, with a downpipe to eave height (3.4 m), tap. |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
