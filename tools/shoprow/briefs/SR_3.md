# Job SR_3: corners, slabs, roofs, parapets and roof clutter (11 pieces)

Uses `SR_Library.blend` (copied into this folder). Roof and floor cells hang below their origin (top at z 0).
- `SR_Corner_A`, `_B`: the building's **corner cell**, one storey (z 0..3): a 0.5 x 0.5 m rendered pier at the cell
  centre (x, y -0.25..0.25) plus two wall stubs to the cell's edges so the walls of both sides meet it with no gap:
  one along +X (x 0.25..0.5, y -0.125..0.125) and one along +Y (y 0.25..0.5, x -0.125..0.125). The pier's two outer
  faces (-X and -Y) are the building's corner, chipped arrises, the string course wrapping round at z 2.85..3.0. The
  game turns it in quarter turns for the other three corners. B: a vertical crack, render fallen off one arris showing
  block, a rusty cable cleat.
- `SR_Slab`: 1 x 1 m concrete floor slab cell 0.2 m deep (z -0.2..0): top is floor screed (scuffed), soffit painted.
  Used for every floor and for the roof structure.
- `SR_SlabEdge_A`, `_B`: the slab edge seen on the facade at each floor line where the building steps back or a
  balcony runs: 1 m long, 0.2 m deep concrete edge with a drip groove, rust streaks (B: spalled with exposed rebar).
  Origin on the wall face like an attachment (y 0 face, projects 0.3 m to y -0.3), top z 0.
- `SR_Roof_A`, `_B`: flat roof cell on top of `SR_Slab`: bitumen membrane with laps (A), patched with a puddle,
  gravel and a moss patch (B). 0.03 m thick, z -0.03..0.
- `SR_Parapet_A`, `_B`: 1 m roof edge on the facade line: 1.0 m high rendered parapet (z 0..1.0, same 0.25 m wall
  y -0.125..0.125) with a concrete coping that overhangs both faces by 0.04, rust and black streaks below the coping
  drip. B: coping cracked and a section missing, a rebar starter sticking up, a weed in the crack.
- `SR_ParapetCorner`: the parapet's corner cell on top of `SR_Corner` (same outline: pier plus the two stubs, z 0..1.0,
  coping mitred round the corner).
- `SR_RoofHut`: 2 x 3 m stair-head hut on the roof (origin footprint centre): block walls rendered, a steel door
  `<Piece>_Door`, a lean-to corrugated roof, a fluorescent bulkhead light.
- `SR_WaterTank`: 1.6 m round black poly water tank on a steel angle stand 1.5 m high, ball-valve pipe, overflow
  stain on the roof under it (decal card), 1.2 x 1.2 m footprint.
- `SR_Aerial`: rooftop TV/sat clutter on a 0.5 x 0.5 m base: a rusty pole aerial, a small dish, cables down, ballast
  blocks.

Assembly test: a 6 x 4 m roof with parapets on three sides, a pier corner, two roof types, the hut, tank and aerial,
on top of two storeys of SR_1 walls with `SR_Corner` at the corners.
