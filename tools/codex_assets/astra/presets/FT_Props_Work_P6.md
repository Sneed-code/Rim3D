# FT_Props_Work part 6/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes work and power: racking, forklift, workshop machines, research benches, generator, batteries, solar, wind, tanks, hydroponics.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 6 of 7 of FT_Props_Work
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Work are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P6.jpg`; your notes go in `README.md` under a heading `Part 6`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_Switchboard` | 1 x 1 | electronics | - | - | 15k | 09 | Grey electrical switchboard cabinet with hazard stickers (pictograms). *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_FuelTank` | 4 x 3 | steel | - | tank gauge | 120k | 09 | Horizontal 10,000 l fuel tank on saddles inside a low concrete bund, gauge, pump, hazard diamond pictogram. |
| `FT_P_SolarArray` | 4 x 4 | glass | - | - | 120k | 09 | Ground-mount solar array: 8 PV modules on a tilted steel frame. |
| `FT_P_WindTurbine` | 5 x 2 | steel | `FT_P_WindTurbine_Rotor` | - | 120k | 09 | Small lattice-mast wind turbine 9 m, three-blade rotor <Piece>_Rotor (spins), tail vane. |
| `FT_P_HydroRack` | 4 x 1 | steel | - | 12 plant spots | 80k | 10 | Three-tier hydroponic rack 4 m: white trays, purple-white grow lights (emissive) on each tier, pipes; each tier's plants are the game's (12 plant slots). |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
