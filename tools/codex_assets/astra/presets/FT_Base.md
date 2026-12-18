# FT_Base (whole batch; the queue runs it as the _P1.. parts below): Frontier Tropical kit, 31 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the ground and structure: floor materials, the plinth skirt, steps, ramp, stair, ladder, upper floors, gallery, ceilings, the corrugated roof kit and the roof fittings.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch"): read them first. Where this part says more, it wins.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_F_Concrete` | 1 x 1 | concrete | - | - | material only | - | Floor style (a 4K tileable material set the game lays on the plinth): power-floated concrete, sealed, faint trowel swirls, hairline cracks, macro variation so 20 m of it never repeats. |
| `FT_F_Tile` | 1 x 1 | concrete | - | - | material only | - | Floor style: 300 mm white non-slip tiles and grey grout on top (clinic, wet rooms). |
| `FT_F_Epoxy` | 1 x 1 | concrete | - | - | material only | - | Floor style: pale grey epoxy coat (lab, cold store, server room); a drain grate on some cells. |
| `FT_F_Timber` | 1 x 1 | timber | - | - | material only | - | Floor style: teak strip boards (homes, rec hall, offices). |
| `FT_F_Barn` | 1 x 1 | concrete | - | - | material only | - | Floor style: grooved concrete (anti-slip, 40 mm grooves), dung and straw stains. |
| `FT_F_Straw` | 1 x 1 | concrete | - | - | material only | - | Floor style: barn floor under a straw bedding layer (strands as real geometry at the surface). |
| `FT_F_Stage` | 1 x 1 | timber | - | - | material only | - | Floor style: dark-stained stage boards (the stage cells' ground is 0.25 m higher; the skirt is FT_K_Skirt). |
| `FT_F_Deck` | 1 x 1 | timber | - | - | material only | - | Floor style: weathered hardwood decking boards with dark 6 mm gaps (relief in the normal and height maps). |
| `FT_F_Dock` | 1 x 1 | concrete | - | - | material only | - | Floor style: broom-finished dock concrete, tyre marks. |
| `FT_K_Skirt` | 1 x 1 | concrete | - | - | 10k | - | Drawn by the game along every plinth edge without a wall: the 0.5 m board-formed concrete face from the ground to the plinth top, a 0.4 m pier at the cell's middle, drip edge; dock version FT_K_SkirtDock adds a rubber buffer and yellow-black edge paint (two objects in one file: FT_K_Skirt and FT_K_SkirtDock). *(placed by the game automatically)* |
| `FT_K_SkirtCorner` | 1 x 1 | concrete | - | - | 10k | - | Outer corner of the skirt (faces -Y and -X), with a corner pier. *(placed by the game automatically)* |
| `FT_F_Yard` | 1 x 1 | concrete | - | - | material only | - | Floor style for ground-level yards: concrete apron with oil stains, cracks with grass. |
| `FT_F_BeaconPad` | 1 x 1 | concrete | - | - | material only | - | Floor style: concrete with yellow hazard chevrons; a 3 x 3 m pattern (decal atlas, the game picks the cell's ninth). |
| `FT_Steps` | 1 x 1 | concrete | - | - | 25k (stair 40k) | 01, 02, 03, 04, 06, 07, 08, 10, 11, 12, 14, 15, 16, 17, 18 | Three concrete steps from the ground (z 0) up to the plinth (z 0.5), front (-Y) the bottom step, safety-yellow steel handrails both sides, yellow step nosings. |
| `FT_Ramp` | 1 x 3 | concrete | - | - | 25k (stair 40k) | 01, 05, 08, 09, 10, 15 | Ramp 1 m wide, 3 m long: z 0 at its front (-Y) end to z 0.5 at the back; grooved concrete with a steel checker-plate lip, wheel kerbs, yellow bollard at the front corners. |
| `FT_Stair` | 1 x 3 | steel | - | - | 25k (stair 40k) | 02, 13, 17 | External steel stair 1 x 3 cells climbing 3.0 m toward +Y: sage-green stringers, galvanised grating treads, yellow handrails both sides, a landing plate at the top. |
| `FT_Ladder` | 1 x 1 | steel | - | - | 25k (stair 40k) | 13 | Steel ladder 3 m with a safety cage, climbing on the cell's +Y side. |
| `FT_U_Floor` | 1 x 1 | timber | - | - | 8k | 02, 13, 17 | Habitable upper floor cell (top z 0, game puts it at 3 m per level): vinyl-plank or timber top; underside (z -0.25 to 0) exposed sage-green steel joists, ply soffit, a light strip on some cells. |
| `FT_U_Gallery` | 1 x 1 | steel | - | - | 8k | 02, 13, 17 | Open gallery/balcony/walkway cell: galvanised grating on sage-green steel joists, toe board where it meets a rail. |
| `FT_U_Ceiling` | 1 x 1 | steel | - | - | 8k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18 | The ceiling under every roof: from below, exposed sage-green steel purlins over foil insulation with battens (the concepts' open roof look), a light strip on some cells; top a plain plywood roof-deck (builders walk on it). *(placed by the game automatically)* |
| `FT_U_MeshRoof` | 1 x 1 | mesh | - | - | 8k | 11 | Exercise-yard cage roof: weld mesh in a steel frame, see-through, rain passes (looks only). *(placed by the game automatically)* |
| `FT_R_Sheet` | 1 x 1 | steel | - | - | 6k | - | One 1 x 1 m slope segment of weathered off-white corrugated iron (76 mm profile), 8 cm thick incl. purlin, rust blooms at laps and fixings, lichen near the eaves, the sheet laps every 1 m; drawn tilted by the game. |
| `FT_R_Ridge` | 1 x 1 | steel | - | - | 6k | - | Roll-top ridge capping segment, 1 m. |
| `FT_R_Eave` | 1 x 1 | steel | - | - | 6k | - | Eave edge 1 m: deep 0.6 m overhang with sage-green rafter tails, quad gutter with leaf litter, drip edge. |
| `FT_R_Barge` | 1 x 1 | steel | - | - | 6k | - | Gable-end barge flashing and fascia segment, 1 m. |
| `FT_R_GableVent` | 1 x 1 | timber | - | - | 6k | - | Gable-end infill cell: corrugated cladding with a teak louvre vent (the game clips it to the gable triangle). |
| `FT_RF_Solar` | 2 x 1 | glass | - | - | 30k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18 | Two framed PV modules on low rails, for the roof slope. |
| `FT_RF_Tanks` | 2 x 1 | steel | - | - | 30k | 02, 04, 12 | Two sage-green 1,000 l poly tanks on a steel stand with pipework (as on the apartments and mess roofs). |
| `FT_RF_Turbine` | 1 x 1 | steel | `FT_RF_Turbine_Cowl` | - | 30k | 01, 04, 06, 08, 11, 14, 15, 16 | Whirlybird roof ventilator; the cowl <Piece>_Cowl spins in the wind. |
| `FT_RF_Dish` | 1 x 1 | steel | - | - | 30k | 07, 14, 17 | 1.2 m dish on a roof mount. |
| `FT_RF_Antenna` | 1 x 1 | steel | - | - | 30k | 07, 13, 17 | Roof antenna mast 3 m with two whips and a red aviation light (emissive). |

## Set previews and focus
- Floor materials (`FT_F_*`) are texture sets only (no piece mesh): put each in `textures/` as `T_FT_F_<Name>_*` and also a 2 x 2 m sample tile GLB `pieces/<Piece>.glb` (the game lays the material, the tile is for checking). `FT_K_Skirt` holds two objects (FT_K_Skirt and FT_K_SkirtDock).
- Set previews: `set_plinth.png` (a 6 x 4 m plinth corner with skirt, steps, ramp, floor materials side by side), `set_roof.png` (a 6 x 5 m gable roof laid from sheet, ridge, eave, barge and gable louvre on a few walls, with a solar panel, tanks and turbine vent; the game tilts the sheets: tilt them 18 degrees for the preview), `set_upper.png` (stair up to a gallery and upper floor), `set_floors.png` (all floor materials).
- Look hardest at concepts 02 apartments, 12 rec hall, 05 cold store, 17 HQ.
