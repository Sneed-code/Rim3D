# Job: mountain cliff edges (the foot, the lip and loose boulders of the mountain ranges)

The game now has mountain ranges (docs/design/mountains.md): rock that rises from a flat tropical plain, 4 m to 120 m
high, sometimes as a sheer cliff 20-40 m tall. The sim builds them from 1 x 1 m rock cells, so a face is drawn as flat
1 m wide strips with a tiled rock texture: from the ground it reads as a stepped grey wall. A companion job (MountainCliffKit) makes the face pieces the game lays along every rock face, so the ranges read as real tropical mountains: weathered limestone /
dark volcanic rock of a hot, wet rainforest coast (think karst towers of Ha Long Bay, the basalt walls of Hawaiian
valleys, wet tropical gorges). Rain streaks, black and green algae runs, moss and small ferns in cracks (as geometry
on a few pieces), rust-orange mineral stains, pale calcite flowstone, sharp fractures and ledges.

Game rules (one cell = 1 x 1 m): same frame as the face kit: front plane at y 0 facing -Y (open air), everything
behind it inside the rock cell (y 0..+0.9), nothing in front of y = -0.05, origin at the bottom middle of the front
(x 0, y 0, z 0), sides at x = +-0.5 meet the next piece with no seam.
- `Cliff_Foot_A`, `_B`: the bottom 1.2 m of a face where it meets the ground: a rough ledge, a little scree and
  moss, still never in front of y -0.05.
- `Cliff_Lip_A`, `_B`: the top edge of a face where the mountain's sloping top begins: rounded, mossy, roots and small
  plants hanging a little over the face (inside the cell's footprint).
- `Rock_Boulder_S`, `_M`, `_L`: loose boulders fitting a 1 x 1 m footprint (L up to 1.4 m tall), for the tops and
  ledges of the ranges (placed only on rock cells; origin at the footprint centre on the ground).
Match the face kit's look: if `..\MountainCliffKit\Cliff_Kit.glb` exists, import it and use its materials and
render your pieces against a wall of it; otherwise make materials named `CL_Limestone`, `CL_Basalt`, `CL_Moss`,
`CL_Plant` in the same tropical limestone/basalt look. PNGs in `textures/`. No chunks needed.
Deliver ONE file `Cliff_Edges.glb` (each piece its own object), `manifest.json`, `contact_sheet.jpg` (each piece
alone; a 12 m wide x 12 m tall wall with feet along its bottom, lips along its top and boulders on top, from 3 m,
30 m and 300 m; a person 1.8 m tall at its foot; the three inspection lights).
