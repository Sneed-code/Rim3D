# Job: mountain cliff face kit (dresses the new mountain ranges' rock faces)

The game now has mountain ranges (docs/design/mountains.md): rock that rises from a flat tropical plain, 4 m to 120 m
high, sometimes as a sheer cliff 20-40 m tall. The sim builds them from 1 x 1 m rock cells, so a face is drawn as flat
1 m wide strips with a tiled rock texture: from the ground it reads as a stepped grey wall. Make a photoreal **cliff
face kit** the game lays along every rock face, so the ranges read as real tropical mountains: weathered limestone /
dark volcanic rock of a hot, wet rainforest coast (think karst towers of Ha Long Bay, the basalt walls of Hawaiian
valleys, wet tropical gorges). Rain streaks, black and green algae runs, moss and small ferns in cracks (as geometry
on a few pieces), rust-orange mineral stains, pale calcite flowstone, sharp fractures and ledges.

Game rules (one cell = 1 x 1 m):
- Each face piece covers **one cell's face**: 1 m along X (x -0.5..0.5), standing from z 0 up, its **front at y 0**
  facing -Y (open air), everything else behind it inside the rock cell (y 0..+0.9). Nothing may stick out in front
  of y = -0.05 (pawns walk right up to the face; nothing may hang into the walkable cell). Sides at x = +-0.5 must meet
  the next piece with no visible seam or gap at game distance (shared silhouette profile at the sides, or overlap
  that stays inside x -0.55..0.55 and behind y 0).
- Heights: `Cliff_Face_4m_A`, `_B`, `_C` (z 0..4, three looks; the most common piece), `Cliff_Face_1m_A`, `_B`
  (z 0..1, to stack and fill), `Cliff_Face_8m` (z 0..8, a taller unbroken stretch for sheer cliffs). Pieces stack
  vertically: top and bottom edges of the 4 m and 1 m pieces line up with any other piece above/below with no seam.
- Corners: `Cliff_Corner_Outer` (an outside corner: the cell's -X and -Y faces both open; front at y 0 and x -0.5),
  `Cliff_Corner_Inner` (an inside corner where two faces meet, filling the crease) - each 4 m tall.
Materials: `CL_Limestone`, `CL_Basalt`, `CL_Moss`, `CL_Flowstone`, `CL_Plant` (ferns, roots), PNGs in `textures/`.
Each face material must also hold up **tiled vertically 30 times** on a 120 m mountain and seen from 300 m: give each
face look enough large-scale variation (strata bands, big fractures) and check a 10 x 30 piece wall render at 300 m
for repetition. No chunks needed (rock faces don't break).
(The foot, lip and boulder pieces are a separate job, MountainCliffEdges, made to match this one.)
Deliver ONE file `Cliff_Kit.glb` (each piece its own object, names as above, origin at the face's bottom middle
(x 0, y 0, z 0)), `manifest.json` (every piece: size, front plane, materials), `contact_sheet.jpg` with: each piece
alone; a 12 m wide x 24 m tall wall built from the kit (mixed A/B/C, 8 m pieces, corners) seen from 3 m,
30 m and 300 m; a person 1.8 m tall at its foot; the three inspection lights.
