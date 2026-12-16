# FT_Base part 5/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the ground and structure: floor materials, the plinth skirt, steps, ramp, stair, ladder, upper floors, gallery, ceilings, the corrugated roof kit and the roof fittings.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 5 of 7 of FT_Base
Make ONLY the 5 pieces in the table below. The other parts of FT_Base are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P5.jpg`; your notes go in `README.md` under a heading `Part 5`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_U_MeshRoof` | 1 x 1 | mesh | - | - | 8k | 11 | Exercise-yard cage roof: weld mesh in a steel frame, see-through, rain passes (looks only). *(placed by the game automatically)* |
| `FT_R_Sheet` | 1 x 1 | steel | - | - | 6k | - | One 1 x 1 m slope segment of weathered off-white corrugated iron (76 mm profile), 8 cm thick incl. purlin, rust blooms at laps and fixings, lichen near the eaves, the sheet laps every 1 m; drawn tilted by the game. |
| `FT_R_Ridge` | 1 x 1 | steel | - | - | 6k | - | Roll-top ridge capping segment, 1 m. |
| `FT_R_Eave` | 1 x 1 | steel | - | - | 6k | - | Eave edge 1 m: deep 0.6 m overhang with sage-green rafter tails, quad gutter with leaf litter, drip edge. |
| `FT_R_Barge` | 1 x 1 | steel | - | - | 6k | - | Gable-end barge flashing and fascia segment, 1 m. |

## Set previews and focus
- Floor materials (`FT_F_*`) are texture sets only (no piece mesh): put each in `textures/` as `T_FT_F_<Name>_*` and also a 2 x 2 m sample tile GLB `pieces/<Piece>.glb` (the game lays the material, the tile is for checking). `FT_K_Skirt` holds two objects (FT_K_Skirt and FT_K_SkirtDock).
- Set previews: `set_plinth.png` (a 6 x 4 m plinth corner with skirt, steps, ramp, floor materials side by side), `set_roof.png` (a 6 x 5 m gable roof laid from sheet, ridge, eave, barge and gable louvre on a few walls, with a solar panel, tanks and turbine vent; the game tilts the sheets: tilt them 18 degrees for the preview), `set_upper.png` (stair up to a gallery and upper floor), `set_floors.png` (all floor materials).
- Look hardest at concepts 02 apartments, 12 rec hall, 05 cold store, 17 HQ.
