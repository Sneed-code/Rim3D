# FT_Base part 4/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the ground and structure: floor materials, the plinth skirt, steps, ramp, stair, ladder, upper floors, gallery, ceilings, the corrugated roof kit and the roof fittings.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 4 of 7 of FT_Base
Make ONLY the 5 pieces in the table below. The other parts of FT_Base are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P4.jpg`; your notes go in `README.md` under a heading `Part 4`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_Stair` | 1 x 3 | steel | - | - | 25k (stair 40k) | 02, 13, 17 | External steel stair 1 x 3 cells climbing 3.0 m toward +Y: sage-green stringers, galvanised grating treads, yellow handrails both sides, a landing plate at the top. |
| `FT_Ladder` | 1 x 1 | steel | - | - | 25k (stair 40k) | 13 | Steel ladder 3 m with a safety cage, climbing on the cell's +Y side. |
| `FT_U_Floor` | 1 x 1 | timber | - | - | 8k | 02, 13, 17 | Habitable upper floor cell (top z 0, game puts it at 3 m per level): vinyl-plank or timber top; underside (z -0.25 to 0) exposed sage-green steel joists, ply soffit, a light strip on some cells. |
| `FT_U_Gallery` | 1 x 1 | steel | - | - | 8k | 02, 13, 17 | Open gallery/balcony/walkway cell: galvanised grating on sage-green steel joists, toe board where it meets a rail. |
| `FT_U_Ceiling` | 1 x 1 | steel | - | - | 8k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18 | The ceiling under every roof: from below, exposed sage-green steel purlins over foil insulation with battens (the concepts' open roof look), a light strip on some cells; top a plain plywood roof-deck (builders walk on it). *(placed by the game automatically)* |

## Set previews and focus
- Floor materials (`FT_F_*`) are texture sets only (no piece mesh): put each in `textures/` as `T_FT_F_<Name>_*` and also a 2 x 2 m sample tile GLB `pieces/<Piece>.glb` (the game lays the material, the tile is for checking). `FT_K_Skirt` holds two objects (FT_K_Skirt and FT_K_SkirtDock).
- Set previews: `set_plinth.png` (a 6 x 4 m plinth corner with skirt, steps, ramp, floor materials side by side), `set_roof.png` (a 6 x 5 m gable roof laid from sheet, ridge, eave, barge and gable louvre on a few walls, with a solar panel, tanks and turbine vent; the game tilts the sheets: tilt them 18 degrees for the preview), `set_upper.png` (stair up to a gallery and upper floor), `set_floors.png` (all floor materials).
- Look hardest at concepts 02 apartments, 12 rec hall, 05 cold store, 17 HQ.
