# FT_Base part 6/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the ground and structure: floor materials, the plinth skirt, steps, ramp, stair, ladder, upper floors, gallery, ceilings, the corrugated roof kit and the roof fittings.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 6 of 7 of FT_Base
Make ONLY the 5 pieces in the table below. The other parts of FT_Base are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P6.jpg`; your notes go in `README.md` under a heading `Part 6`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_R_GableVent` | 1 x 1 | timber | - | - | 6k | - | Gable-end infill cell: corrugated cladding with a teak louvre vent (the game clips it to the gable triangle). |
| `FT_RF_Solar` | 2 x 1 | glass | - | - | 30k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18 | Two framed PV modules on low rails, for the roof slope. |
| `FT_RF_Tanks` | 2 x 1 | steel | - | - | 30k | 02, 04, 12 | Two sage-green 1,000 l poly tanks on a steel stand with pipework (as on the apartments and mess roofs). |
| `FT_RF_Turbine` | 1 x 1 | steel | `FT_RF_Turbine_Cowl` | - | 30k | 01, 04, 06, 08, 11, 14, 15, 16 | Whirlybird roof ventilator; the cowl <Piece>_Cowl spins in the wind. |
| `FT_RF_Dish` | 1 x 1 | steel | - | - | 30k | 07, 14, 17 | 1.2 m dish on a roof mount. |

## Set previews and focus
- Floor materials (`FT_F_*`) are texture sets only (no piece mesh): put each in `textures/` as `T_FT_F_<Name>_*` and also a 2 x 2 m sample tile GLB `pieces/<Piece>.glb` (the game lays the material, the tile is for checking). `FT_K_Skirt` holds two objects (FT_K_Skirt and FT_K_SkirtDock).
- Set previews: `set_plinth.png` (a 6 x 4 m plinth corner with skirt, steps, ramp, floor materials side by side), `set_roof.png` (a 6 x 5 m gable roof laid from sheet, ridge, eave, barge and gable louvre on a few walls, with a solar panel, tanks and turbine vent; the game tilts the sheets: tilt them 18 degrees for the preview), `set_upper.png` (stair up to a gallery and upper floor), `set_floors.png` (all floor materials).
- Look hardest at concepts 02 apartments, 12 rec hall, 05 cold store, 17 HQ.
