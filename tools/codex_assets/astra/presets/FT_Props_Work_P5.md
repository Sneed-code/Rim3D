# FT_Props_Work part 5/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes work and power: racking, forklift, workshop machines, research benches, generator, batteries, solar, wind, tanks, hydroponics.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 5 of 7 of FT_Props_Work
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Work are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P5.jpg`; your notes go in `README.md` under a heading `Part 5`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_PlantRack` | 2 x 1 | steel | - | 6 (Plants, Items) | 40k | 07, 10 | Three-level steel rack with grow strips (emissive), 6 slots show stored plants and seeds. |
| `FT_P_StandingLamp` | 1 x 1 | steel | - | - | 15k | 07 | Brass reading lamp. |
| `FT_P_Generator` | 2 x 2 | steel | `FT_P_Generator_Fan` | - | 80k | 09 | Olive-green diesel genset on a skid: engine, alternator, radiator fan (<Piece>_Fan), exhaust up through the roof. |
| `FT_P_BatteryBank` | 1 x 2 | electronics | - | - | 40k | 09 | Rack of grey battery modules with charge LEDs and cabling. |
| `FT_P_ControlDesk` | 2 x 1 | electronics | - | - | 40k | 09 | Power control desk: switch panel, two screens with grid diagrams (emissive), phone. |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
