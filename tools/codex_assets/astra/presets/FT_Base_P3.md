# FT_Base part 3/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the ground and structure: floor materials, the plinth skirt, steps, ramp, stair, ladder, upper floors, gallery, ceilings, the corrugated roof kit and the roof fittings.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 3 of 7 of FT_Base
Make ONLY the 5 pieces in the table below. The other parts of FT_Base are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P3.jpg`; your notes go in `README.md` under a heading `Part 3`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_K_SkirtCorner` | 1 x 1 | concrete | - | - | 10k | - | Outer corner of the skirt (faces -Y and -X), with a corner pier. *(placed by the game automatically)* |
| `FT_F_Yard` | 1 x 1 | concrete | - | - | material only | - | Floor style for ground-level yards: concrete apron with oil stains, cracks with grass. |
| `FT_F_BeaconPad` | 1 x 1 | concrete | - | - | material only | - | Floor style: concrete with yellow hazard chevrons; a 3 x 3 m pattern (decal atlas, the game picks the cell's ninth). |
| `FT_Steps` | 1 x 1 | concrete | - | - | 25k (stair 40k) | 01, 02, 03, 04, 06, 07, 08, 10, 11, 12, 14, 15, 16, 17, 18 | Three concrete steps from the ground (z 0) up to the plinth (z 0.5), front (-Y) the bottom step, safety-yellow steel handrails both sides, yellow step nosings. |
| `FT_Ramp` | 1 x 3 | concrete | - | - | 25k (stair 40k) | 01, 05, 08, 09, 10, 15 | Ramp 1 m wide, 3 m long: z 0 at its front (-Y) end to z 0.5 at the back; grooved concrete with a steel checker-plate lip, wheel kerbs, yellow bollard at the front corners. |

## Set previews and focus
- Floor materials (`FT_F_*`) are texture sets only (no piece mesh): put each in `textures/` as `T_FT_F_<Name>_*` and also a 2 x 2 m sample tile GLB `pieces/<Piece>.glb` (the game lays the material, the tile is for checking). `FT_K_Skirt` holds two objects (FT_K_Skirt and FT_K_SkirtDock).
- Set previews: `set_plinth.png` (a 6 x 4 m plinth corner with skirt, steps, ramp, floor materials side by side), `set_roof.png` (a 6 x 5 m gable roof laid from sheet, ridge, eave, barge and gable louvre on a few walls, with a solar panel, tanks and turbine vent; the game tilts the sheets: tilt them 18 degrees for the preview), `set_upper.png` (stair up to a gallery and upper floor), `set_floors.png` (all floor materials).
- Look hardest at concepts 02 apartments, 12 rec hall, 05 cold store, 17 HQ.
