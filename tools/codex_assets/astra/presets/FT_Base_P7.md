# FT_Base part 7/7: Frontier Tropical kit, 1 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the ground and structure: floor materials, the plinth skirt, steps, ramp, stair, ladder, upper floors, gallery, ceilings, the corrugated roof kit and the roof fittings.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 7 of 7 of FT_Base
Make ONLY the 1 pieces in the table below. The other parts of FT_Base are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P7.jpg`; your notes go in `README.md` under a heading `Part 7`.
This is the batch's LAST part: after your pieces, also make the batch's set previews (below) from all parts' pieces and then the batch's `contact_sheet.jpg`.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_RF_Antenna` | 1 x 1 | steel | - | - | 30k | 07, 13, 17 | Roof antenna mast 3 m with two whips and a red aviation light (emissive). |

## Set previews and focus
- Floor materials (`FT_F_*`) are texture sets only (no piece mesh): put each in `textures/` as `T_FT_F_<Name>_*` and also a 2 x 2 m sample tile GLB `pieces/<Piece>.glb` (the game lays the material, the tile is for checking). `FT_K_Skirt` holds two objects (FT_K_Skirt and FT_K_SkirtDock).
- Set previews: `set_plinth.png` (a 6 x 4 m plinth corner with skirt, steps, ramp, floor materials side by side), `set_roof.png` (a 6 x 5 m gable roof laid from sheet, ridge, eave, barge and gable louvre on a few walls, with a solar panel, tanks and turbine vent; the game tilts the sheets: tilt them 18 degrees for the preview), `set_upper.png` (stair up to a gallery and upper floor), `set_floors.png` (all floor materials).
- Look hardest at concepts 02 apartments, 12 rec hall, 05 cold store, 17 HQ.
