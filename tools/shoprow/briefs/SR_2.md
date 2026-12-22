# Job SR_2: ground floor: shopfronts and doors (8 pieces)

Uses `SR_Library.blend` (copied into this folder): load its materials, do not remake them. Ground floor pieces are
1 m x 3 m wall cells like the upper walls; a shop is 2 to 4 shopfront cells side by side, so the shopfront parts must
continue across cells: the shutter box, rails and stall riser run on, and each cell carries half a shutter guide
at both ends, so two cells meet in one full guide.

- `SR_Shop_A`: shopfront cell, roller shutter UP: shutter box (galvanised, dented) at z 2.45..2.85 spanning the cell,
  guides at both edges, aluminium-framed glass from z 0.4 to 2.4 (`<Piece>_Glass`) on a tiled stall riser, a
  0.15 m step in terrazzo. Inside behind the glass: a dark interior card at y +0.6 (so the glass is not see-through
  into nothing).
- `SR_Shop_B`: the same cell with the shutter DOWN: galvanised slats, a padlock eye on the bottom bar, graffiti tags
  (abstract shapes only, no words), rust at the bottom slats. The shutter `<Piece>_Shutter` is its own object
  (the game rolls it up: its pivot at the shutter box axis, slats as a strip the game can scroll).
- `SR_Shop_C`: open-front stall cell: no glass, shutter up, a counter top at z 0.9 (tiled), crates of goods on it is
  NOT this piece's job (the game adds props). Strip-light fitting under the shutter box.
- `SR_SignBand`: 1 m x 0.6 m sign fascia attachment that sits above any shop cell (origin at its bottom centre on
  the wall face, z 0 = bottom; the generator places it at z 2.85 storey-relative): painted steel sheet in a frame,
  blank sign area for decals (UV1 0..1 across a run's width; mark it in the manifest), bird spikes, two cable
  glands. Variants `SR_SignBand_A`, `_B` (B older: rusted, a corner peeled away, an old fluorescent tube bracket).
- `SR_Door_Stair`: tenement stair entry cell: a steel-barred gate leaf `<Piece>_Gate` (hinges at x -0.45, opens
  inward) in front of a dark stairwell opening 0.9 x 2.2 m, a tiled step, a column of rusty letterboxes and a doorbell
  panel beside it, flaking painted house number (digits only).
- `SR_Door_Back`: back/side steel door cell, 0.9 x 2.1 m leaf `<Piece>_Door` (hinge x -0.45), painted, kicked dents,
  a padlock hasp, a small concrete canopy.
- `SR_Plinth_A`, `_B`: ground-floor plain wall cells for sides and backs: render with a 0.4 m high dark plinth band
  (A: tiles half gone; B: painted plinth, a meter box `<Piece>_Meter` with a door, a wall vent).

Assembly test: a 7-cell ground floor (stair door, 3 shop cells shutters up, 2 shutters down, a plinth) with sign
bands over the shops and two SR_1 upper storeys above.
