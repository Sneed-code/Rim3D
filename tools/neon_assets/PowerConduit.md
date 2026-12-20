# Shared brief for every Rim3D Codex asset (read this first)

You are making ONE finished, game-ready, photoreal 3D asset for Rim3D, a 3D colony survival game in
Unreal Engine 5.8 (realistic look, like a modern AAA survival shooter; NOT stylised, NOT low-poly cartoon).
Setting: a tropical frontier world in the year 6650; tech is a mix of rugged industrial and worn spacer
gear built and repaired by colonists. Everything should look used: scuffs, chipped paint, dirt in
crevices, sun-faded paint, light rust on steel, finger grease on handles. Original design (do not copy any
existing game's art or any trademark/logo). No text except small generic stencils/warning stripes.

Work only inside the current folder. Use Blender 5.x from the command line (`blender -b --factory-startup
-P <script>.py`; find blender.exe under C:\Program Files\Blender Foundation\ if it is not on PATH) and Python
(numpy/Pillow) to model, UV, texture and export. Keep your build script in the folder so the asset can be
remade.

## Must deliver (in this folder)
1. `<Name>.glb`: one glTF binary exported with Blender's glTF exporter at its default settings (it writes the file Y-up, as glTF requires; do NOT turn off +Y up), metres, +Z up in Blender, real-world scale (check it with a 1.8 m reference human
   while you work), textures embedded.
2. PBR textures, made procedurally or painted by you (no downloaded textures): BaseColor (sRGB, NO baked
   lighting, NO baked shadows or AO in the colour), Normal (OpenGL / +Y), and ORM packed (R = ambient
   occlusion, G = roughness, B = metallic). 2048x2048 unless the brief says otherwise; one material per
   asset if possible, at most three.
3. Clean, non-overlapping UVs in UV0 (lightmap UV1 not needed). Real modelled shape and bevels: silhouettes
   and edges must read up close, not a box with a picture on it. Normal map for small detail
   (screws, panel seams, weld beads, knurling).
4. Separate named mesh objects for anything that moves or is swapped (names given in the brief); each moving
   part's origin at its real pivot. Everything else joined into the main body object.
5. Triangle budget as given in the brief; no hidden internal faces, no n-gons, consistent outward normals,
   applied transforms (scale 1).
6. Previews rendered from the GLB as re-imported into a fresh Blender scene (Cycles or EEVEE, neutral grey
   studio, soft key light + HDRI-ish sky light, 1600x1200): `preview_front.png`, `preview_side.png`,
   `preview_34.png` (three-quarter from above-front), `preview_close.png` (detail close-up), and
   `preview_scale.png` with a plain 1.8 m grey human silhouette next to the asset. Then
   `contact_sheet.jpg`: all five in one 2x3 grid, quality 85, max 2400 px wide.
7. `README.md`: final size in metres (x, y, z), triangle count, texture list, part names and pivots, the
   axis convention used, and anything not finished.

## Quality bar
Before finishing, look at your own previews critically, as a picky art director would, and fix what looks
fake: flat untextured areas, stretched UVs, floating parts, wrong scale, plastic-looking metal, missing
bevels, baked shadows in the colour. Do at least one improvement pass after the first full render.

## Axis conventions
- Hand weapons: +X out of the muzzle, +Z up, the firing hand's palm on the grip at the origin (0,0,0), the
  weapon's right side towards -Y in Blender. Thrown items: origin at the centre of mass.
- Buildings, turrets and big props: footprint centred on the origin, bottom at z = 0, the front (the side a
  colonist works at, or where the barrel points at rest) facing -Y in Blender. Footprint cells are 1 m.
- Small items lying on the ground: origin at the bottom centre.

---

# PowerConduit (budget 6k tris for Arm, 4k for Body, 1024 textures, 1 material). REALISM AND DETAIL ARE THE PRIORITY.
Game use: the colony's **power conduit**: an electric cable run lying on the ground, laid cell by cell. It must look like
real **flexible galvanised steel conduit** (see reference.png in this folder if it is there): a round tube of
interlocked corrugated/helical steel strip with tight, deep ribs about every 4-5 mm, dull grey zinc finish with
subtle sheen, slightly darker in the grooves, a little dust and a mud splash. NOT a square bar, NOT a smooth tube.
The game builds runs from two pieces you make here:

## Frame (metres, Blender axes, origin at the centre of a 1 m floor cell, z = 0 is the ground)
- `Arm`: ONE straight piece of the ribbed conduit lying on the ground, running along **+X from x = 0.05 to x = 0.50**,
  outer diameter **0.045 m**, centre line at z = 0.024 (its bottom just touches the ground), y = 0. At x = 0.50 (the cell
  edge) it ends in **half a coupling**: a smooth steel ferrule 0.025 m long, slightly bigger (0.052 m), so two arms
  meeting at a cell edge (the next cell's arm is the same piece turned 180 degrees) form one complete coupling. The ribs
  must be real geometry along its silhouette (a ring profile swept along the length), not only a normal map. The game
  places this piece 1-4 times per cell (turned 0/90/180/270 degrees about Z) depending on which neighbours it joins.
- `Body`: the **coupling hub** at the cell centre: a small cast-metal (zinc die-cast, grey) **4-way junction box** about
  0.11 x 0.11 x 0.06 m, centred on the origin and sitting on the ground, with a screwed square lid (4 screws), and on
  each of its four sides (+X, -X, +Y, -Y) a short threaded **conduit gland / connector** (hex nut + collar, about 0.05 m
  wide) that the arms plug into at about 0.05 m from the centre. A tiny embossed lightning-bolt mark on the lid.
Separate objects: `Arm` and `Body`. No animation. Both keep the origin above (do not centre them).
Previews: also render `preview_run.png`: an L-shaped run of four cells made of copies of the two pieces (preview only),
seen from 3 m away and from 0.6 m, so the ribbing can be judged.
