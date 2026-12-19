# Job: ancient ruin wall kit (replaces grey code boxes)

Ruins on the map (`AncientWall`) draw as plain grey boxes. Make a photoreal **ancient ruin wall kit**: walls from a
colony that fell long ago, overgrown and weathered by centuries of tropical rain.

Game rules: one cell = 1 x 1 m. Ruin walls are **0.5 m thick** (y -0.25..0.25), full height **2.2 m** (z 0..2.2),
standing on the natural ground (z 0), each piece in its own frame, origin at the footprint centre at the bottom.

Pieces (each its own object in ONE file `AncientWall_Kit.glb`, with chunks):
- `AncientWall_Straight_A`, `_B`, `_C` (1 m along X, x -0.5..0.5, ends clean so neighbours meet with no gap; three
  looks: cast concrete with exposed rusted rebar, cut-stone blocks, rendered brick with fallen render),
- `AncientWall_Corner` (L, the cell's centre post plus two half walls to -X and +Y), `AncientWall_Tee`, `AncientWall_Cross`,
- `AncientWall_End` (wall ends at x 0 with a clean finished end), `AncientWall_Broken_A`, `_B` (1 m piece broken down to
  0.6-1.4 m with a jagged top, loose blocks on the ground inside the cell), `AncientWall_Window` (1 m with a
  collapsed window opening), `AncientWall_Doorway` (1 m wide gap with stub jambs and a broken lintel),
- `AncientRubble_A`, `_B`, `_C` (loose rubble heaps, 1 x 1 m footprint, up to 0.5 m high).
Weathering: moss and algae thick at the foot and on tops, vines and roots in cracks (as geometry on a few pieces,
kept inside the cell), water stains, spalled edges, faded old paint traces, red dust splash. Materials named
`AW_Concrete`, `AW_Stone`, `AW_Brick`, `AW_Render`, `AW_Moss`, `AW_Inside` (fracture faces), PNGs in `textures/`.
Chunks for every piece (`<Piece>__C01`...).
