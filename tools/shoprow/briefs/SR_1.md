# Job SR_1: material library + upper-floor walls (8 pieces)

This job goes first: it makes `SR_Library.blend` (all six shared materials, `textures/`, a material preview sheet
`library_sheet.jpg` with a 2 x 2 m swatch of each at the default tint plus three tints: faded mint, faded salmon,
sun-bleached yellow) that every later job reuses. Spend real care on the materials: they are most of what the player
sees on every building in the city.

Pieces (1 m x 3 m wall cells, see the grid rules):
- `SR_Wall_A`, `SR_Wall_B`, `SR_Wall_C`: rendered block wall. A: sound render with hairline cracks and a painted-over
  patch. B: render fallen off in a patch showing `SR_Block` courses beneath (render 15 mm thick with broken edges as
  geometry). C: old repair: a different-shade patch, a filled chase where a pipe ran, a rusted wall plug and a stub
  of old cable bracket. All three: thin moulded string course at z 2.85..3.0 (a 0.03 m proud band in `SR_Concrete`,
  the line between storeys) and a damp/grime line at the foot.
- `SR_Window_A`, `_B`, `_C`: the same wall with a window opening 0.75 m wide (x -0.375..0.375), sill height z 0.9,
  head z 2.25; a cast concrete lintel band, an aluminium frame (trim sheet) in a 0.05 m reveal. A: two-pane sliding
  sash, one pane open a third. B: glass louvre (jalousie) window, 8 blades, two blades missing. C: window bricked up
  with raw block, rough mortar, render patch half over it. Glass is `<Piece>_Glass` (own object). No sill and no
  grille: those are attachments (SR_4).
- `SR_Pier`: the corner/end pier, 0.5 m x 0.5 m column x -0.25..0.25, y -0.25..0.25, z 0..3: rendered, with arrises
  chipped, a vertical crack and the string course wrapping round. Used at building corners and between neighbours.
- `SR_PartyWall`: the blank side wall where two buildings touch or where a neighbour was demolished: raw `SR_Block`
  with ghost marks of the old neighbour (a darker rectangle where its floors were, stub of a torn-off slab edge,
  tile fragments), mould streaks.

Assembly test in the contact sheet: a 6-cell x 2-storey facade mixing the 8 pieces with three different tints.
