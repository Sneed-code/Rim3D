# FT_Base part 2/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the ground and structure: floor materials, the plinth skirt, steps, ramp, stair, ladder, upper floors, gallery, ceilings, the corrugated roof kit and the roof fittings.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 2 of 7 of FT_Base
Make ONLY the 5 pieces in the table below. The other parts of FT_Base are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P2.jpg`; your notes go in `README.md` under a heading `Part 2`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_F_Straw` | 1 x 1 | concrete | - | - | material only | - | Floor style: barn floor under a straw bedding layer (strands as real geometry at the surface). |
| `FT_F_Stage` | 1 x 1 | timber | - | - | material only | - | Floor style: dark-stained stage boards (the stage cells' ground is 0.25 m higher; the skirt is FT_K_Skirt). |
| `FT_F_Deck` | 1 x 1 | timber | - | - | material only | - | Floor style: weathered hardwood decking boards with dark 6 mm gaps (relief in the normal and height maps). |
| `FT_F_Dock` | 1 x 1 | concrete | - | - | material only | - | Floor style: broom-finished dock concrete, tyre marks. |
| `FT_K_Skirt` | 1 x 1 | concrete | - | - | 10k | - | Drawn by the game along every plinth edge without a wall: the 0.5 m board-formed concrete face from the ground to the plinth top, a 0.4 m pier at the cell's middle, drip edge; dock version FT_K_SkirtDock adds a rubber buffer and yellow-black edge paint (two objects in one file: FT_K_Skirt and FT_K_SkirtDock). *(placed by the game automatically)* |

## Set previews and focus
- Floor materials (`FT_F_*`) are texture sets only (no piece mesh): put each in `textures/` as `T_FT_F_<Name>_*` and also a 2 x 2 m sample tile GLB `pieces/<Piece>.glb` (the game lays the material, the tile is for checking). `FT_K_Skirt` holds two objects (FT_K_Skirt and FT_K_SkirtDock).
- Set previews: `set_plinth.png` (a 6 x 4 m plinth corner with skirt, steps, ramp, floor materials side by side), `set_roof.png` (a 6 x 5 m gable roof laid from sheet, ridge, eave, barge and gable louvre on a few walls, with a solar panel, tanks and turbine vent; the game tilts the sheets: tilt them 18 degrees for the preview), `set_upper.png` (stair up to a gallery and upper floor), `set_floors.png` (all floor materials).
- Look hardest at concepts 02 apartments, 12 rec hall, 05 cold store, 17 HQ.
