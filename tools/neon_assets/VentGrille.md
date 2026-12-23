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

# VentGrille (budget 12k tris, 2048 textures, at most 2 materials). REALISM AND DETAIL ARE THE PRIORITY.
Game use: a plain **through-wall air vent** high up in a colony wall that lets air (and heat) pass between two rooms,
like a real ventilation hole: a steel-lined hole with a louvred grille on each face. It sits in the TOP THIRD of a
0.5 m thick, 3.0 m tall wall, like a window. The game draws the wall around it, so you make ONLY the vent, never the
wall. Original design, practical colony build: galvanised and painted steel, dust on the louvres, a cobweb, light
rust at screw heads, a dark grime streak under each grille where air flows.

## Frame (metres, Blender axes, origin at the bottom centre of the 1 m wall cell, z = 0 is the floor)
- The wall occupies x -0.5..+0.5, y -0.25..+0.25, z 0..3.0; its faces are y = -0.25 and y = +0.25.
- The wall's **opening** to fill: **x -0.40..+0.40, y -0.25..+0.25, z 2.00..2.85**. Line it with a steel **sleeve** (4 sides,
  2 cm sheet), so the hole has a clean steel inside.
- On **each face** (both -Y and +Y the same, so it looks right from either room): a **louvred grille** in a flanged frame,
  about 0.86 m wide x 0.91 m tall x 0.04 m proud of the face (y -0.29..-0.25 and +0.25..+0.29), centred on the opening,
  with 8-10 angled louvre blades (modelled, real depth, angled down so you can't see straight through), a fine insect
  mesh behind the blades, screws in the four corners. Through the blades you glimpse the dark sleeve and the other
  grille.
Single object `Body`. No animation. Axis: building convention as above.
Show in `preview_scale.png` the 1.8 m human AND a grey 1 x 0.5 x 3 m wall with the 0.8 x 0.85 m opening at z 2.00 (preview
only, never export it).
