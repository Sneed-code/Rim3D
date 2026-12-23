# Job: waterfall rocks (the lip, the plunge pool and the wet rock round a waterfall)

The game's mountain ranges now have waterfalls (docs/design/mountains.md): a stream runs down the rock to a lip, falls
14-40 m down a face into a round plunge pool (5 m radius, about 2 m deep) dug at the foot. The water itself (stream,
falling sheet, spray, foam, sound) is drawn by the game. Make the **rock pieces round it**, photoreal, wet and
water-polished, tropical (dark basalt and limestone, black algae, bright green moss and ferns where the spray falls):
- `Fall_Lip_A`, `_B`: the notch the water spills over: 2-4 m wide (x -2..2), a worn channel in the top 1.5 m of a
  face, front at y 0 facing -Y, everything behind y -0.05 (inside the rock), origin at the channel's bottom middle on
  the front plane; polished smooth where the water runs, mossy at the sides.
- `Fall_Face_A`, `_B`: 2 m wide x 4 m tall face pieces for behind the falling water: smooth, wet, dark, streaked with
  white mineral and green algae (stack them up the face; same front-plane and stacking rules as the cliff kit:
  sides at x +-1 meet with no seam, top/bottom edges line up).
- `Pool_Rim_A`, `_B`, `_C`: rounded wet boulders and slabs for the pool's edge, each within a 1 x 1 m footprint
  (up to 0.8 m tall), partly below the waterline (z -0.6..), placed on the pool's bank cells.
- `Pool_Bed`: a 10 m round bowl of wet stones and gravel for the pool's floor (z -2.2..0, open on top), so the bed
  under the clear water is real stone, not soil.
Wet look: low roughness where wet (0.05-0.2), a darker base colour, puddles; dry rock above the spray line.
Materials `WF_WetRock`, `WF_Moss`, `WF_Algae`, `WF_Gravel`, PNGs in `textures/`. No chunks needed.
Deliver ONE file `Waterfall_Rocks.glb`, `manifest.json`, `contact_sheet.jpg` (each piece; a 4 m wide x 20 m tall
face with the lip on top and the rim round a pool at its foot, a person 1.8 m tall beside it, from 5 m, 30 m and
100 m, the three inspection lights; render a plain white translucent sheet in the falling water's place in one view
so the rocks read with it).
