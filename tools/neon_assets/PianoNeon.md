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

# PianoNeon (budget 90k tris, 2048 textures (4096 for the body allowed), at most 3 materials). WAY MORE DETAIL AND REALISM:
# this replaces a model that looked too simple. REALISM AND DETAIL ARE THE PRIORITY.
Game use: the colony's **grand piano** (a 3x3 cell instrument a colonist sits at and plays), a centrepiece of a nice room.
Original design (no maker's name). Like a real concert grand that has lived a long time on a frontier world: deep
glossy black lacquer with fine scratches, swirl marks, a few chips showing wood underneath at corners, dust in the
corners of the lid, brass fittings slightly tarnished.

## Size and shape (metres, origin at the bottom centre, bottom at z = 0)
- A full concert-size grand: the body about **1.55 m wide (X) x 2.3 m long (Y)**, keyboard at the **-Y end** (where the
  player sits), the curved tail towards +Y; with its bench the whole thing fits inside **2.6 m (X) x 2.9 m (Y)**. Body top
  (lid shut height) about **1.0 m**; the lid is **propped open** on its long lid prop at a realistic angle (the open lid
  may rise higher).
- Real grand piano anatomy, all modelled: the curved rim (bentside) with the correct asymmetric grand shape; three
  turned legs with brass casters; the lyre with three pedals (brass) between the front legs; the keyboard: 88 keys
  (52 white with slight ivory tint and wear on the middle keys, 36 raised black keys), the key slip, the fallboard
  folded back, cheek blocks, a music desk (ornamented fretwork) holding open sheet music (blank staves, no readable
  text). Under the open lid: the **gold cast-iron plate** with its struts and round holes, the **strings** (many,
  modelled as thin cylinders or an alpha-free fine geometry fan, steel treble, copper-wound bass, crossing over), tuning
  pins in rows, the dampers, the soundboard (spruce, light wood grain) visible between strings.
- A matching **piano bench** at the keyboard (padded black leather top with button tufting and creases, wear).
Separate parts: none (one `Body`). Axis: building convention, keyboard (front) facing -Y.
Previews: add `preview_keys.png` (close-up of keyboard and music desk) and `preview_inside.png` (plate and strings).
