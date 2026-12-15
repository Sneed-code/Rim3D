# FT_Assembly: build all 18 preset buildings from the kit and compare to the concepts  [Codex Astra 6.3 HIGH, final quality]

You work alone; final message at most 12 lines; iterate the renders and fixes until every building reads as its concept. Read the shared kit rules (`_ft_shared.md`)
first: the frames, origins and materials are as there.

## Inputs
`layouts/NN_*.json` (every instance: `piece`, `i`, `j`, `level`, `face`, `size`, `blender` {x, y, z, rotZ}; `plinth`
cells with `lift`; `terrain` floors; `roof` rectangles [i0, j0, i1, j1, level]; `fittings`), `concepts/`, `plans/`, and
the six delivered batch folders beside your own: `FT_Shell`, `FT_Base`, `FT_Props_Living`, `FT_Props_Care`,
`FT_Props_Work`, `FT_Props_Social` (each with `pieces/`, `pieces.json`, `textures/`; the library is FT_Shell's).

## Do
1. For each of the 18 layouts, assemble the building in Blender: natural ground plane (grass and red earth) at z -0.5
   relative to the layouts' z 0; the plinth as a 0.5 m raised slab on the `plinth` cells (0.75 for lift 0.75) with
   `FT_K_Skirt` along exposed edges; floor materials on the `terrain` cells; every instance at its `blender` transform
   (z + 0.5 for pieces on the plinth, natural-ground pieces at z 0 = ground, as in the shared rules); ceilings; the
   roof over each `roof` rectangle as a gable along the longer side, 18 degrees, laid from FT_R_Sheet/Ridge/Eave/
   Barge/GableVent with 0.6 m eaves; the `fittings` on the slope. Save `assembly/NN_name.blend`.
2. Render per building (Cycles GPU if available, 128 samples, 2000 x 1500): `renders/NN_concept.png` (isometric
   half-cutaway like the concept: front-left 3/4 from above, roof and front walls of the nearest rooms cut away),
   `renders/NN_outside.png` (eye height, warm late-afternoon sun, light haze), `renders/NN_inside.png` (the main room),
   and for 01, 06, 13: `renders/NN_broken.png` (two walls and a roof corner as chunks fallen apart, a door leaf off)
   and `renders/NN_building.png` (a third as `__Frame`, a third finished, a third missing).
3. **Fit check** per building, written to `fit/NN_name.json` and summarised in README: pieces that clip each other
   (intersection volume > 1 cm3, ignoring wall-to-pier joins), gaps between wall neighbours > 5 mm, doors whose leaf
   swing hits furniture, props outside their footprint, stair/ladder landings not meeting the floor (> 2 cm), roof
   eaves not reaching past the walls.
4. **Small fixes**: where a misfit is a piece's own fault and the fix is small (a bound, a pivot, an origin, a socket
   position, a UV seam), fix that piece in its batch folder (GLB + pieces.json entry; keep a note in that batch's
   README under "Fixed in assembly") and re-render. Do not remodel pieces; list bigger problems instead.
5. `contact_sheet.jpg` LAST: for each building its concept beside its concept-angle render (2 columns, 18 rows,
   at most 2400 px wide, quality 85).

## Acceptance
All 18 `.blend` files and renders exist; every instance in every layout placed (count matches `count`); fit report
lists zero clipping and zero landing errors, or the README says exactly which piece and why; side by side with its
concept each building reads as the same building in the same style.
