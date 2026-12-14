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

# Cooler (budget 15k tris, 2048 textures + emissive, at most 3 materials). DETAIL AND MOTION ARE THE PRIORITY.
Game use: the **cooler**, an electric air conditioner built INTO a wall: it pumps heat from the room in front (-Y, the
cold side) to the other side of the wall (+Y, the hot side). It replaces one 1 m wall cell, and the colony's ordinary
walls (0.5 m thick, 3.0 m tall, plain stone or metal) join it on the left and right, so its wall part must line up
with them exactly. Original design, rugged industrial, tropical colony grime.

## Size and shape (metres, Blender axes, origin at the bottom centre of the wall slab)
- **Wall housing**: a slab exactly **1.00 m (X) x 0.50 m (Y, from -0.25 to +0.25) x 3.00 m (Z)**, bottom at z = 0:
  a cast concrete or steel-framed wall section, its left and right faces flat (other walls butt against them), top
  flat. Neutral grey, weathered, with a steel frame round the machine openings.
- **Cold side (-Y)**: an **indoor unit** low down, sticking out of the wall into the room: a box about **0.82 m wide x
  0.34 m deep (Y from -0.59 to -0.25) x 0.66 m tall (z 0.30 to 0.96)**, painted off-white sheet steel with louvred
  outlet vanes on top and front, a round **fan guard** grille on the front with a big fan behind it, a small control
  panel with a temperature dial and two indicator lamps (green power, blue cooling), condensation drip tray under it,
  frost on the vanes. Make the fan blades their own part `FanCold` (pivot at the hub, spins about Y).
- **Hot side (+Y)**: an **exhaust grille** high on the wall's other face (about 0.72 m wide x 0.46 m tall, centred at
  z 1.8, standing out at most 0.06 m from the +Y face), a louvred heat exhaust with heat-darkened, sooty metal round
  it, and behind its grille a second fan `FanHot` (pivot at the hub, spins about Y). Conduit pipes and a power cable
  gland run down the hot face to the floor.
- Emissive: the indicator lamps and a faint blue glow behind the cold vanes.
Separate parts: `Body` (wall, units, grilles: everything fixed), `FanCold`, `FanHot`. Empty `CONTROL` at the control
panel (where a person stands to adjust it).
Axis: building convention, cold side facing -Y, origin at the bottom centre of the wall slab.

## Animation (this asset must move)
- `Running` 1 s loop at 30 fps: `FanCold` turns 2 full turns, `FanHot` 3 full turns (linear, seamless loop: first
  frame = last frame).
- `SpinDown` 2 s: both fans slow from Running speed to a stop (eased).
- Put each action in the GLB as its own glTF animation (Blender actions pushed to NLA tracks, exported by the glTF
  exporter), named exactly as above.
- Every moving part must be its own mesh object with its origin at the real pivot, and the actions must move only
  those parts (never the main body).
- Render `preview_anim.gif`: three-quarter view of the cold side, 800x600, the Running loop a few times, looping.
  Also `preview_back.png` (the hot side). List the actions, their frame ranges, lengths and the frame rate in
  README.md; write `rig.json` with each part's pivot and spin axis.
