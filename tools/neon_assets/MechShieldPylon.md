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

# MechShieldPylon (budget 18k tris, 2048 textures)
Game use: MechShieldPylon, the low shield generator that a hostile mechanoid cluster drops: it projects a
round bullet-stopping energy dome over the cluster. 1 x 1 cell footprint, ~2.4 m tall. A heavy armoured
hexagonal plinth bolted to the ground with splayed anchor feet, a tapering pylon spine, and on top a
ring-shaped emitter crown: three curved emitter vanes around a glowing core sphere. Machine-made
(NOT colonist-built): dark gunmetal and charcoal armour plates with precise panel seams, cyan-white
energy conduits running up the spine, small vent grilles, heat-blued metal near the core, warning chevrons,
dust and scorch at the base. Menacing, alien-industrial, clearly of the same family as the game's mechanoids.
Separate parts: `Base` (plinth + spine), `Crown` (the vane ring, pivot = vertical axis through the origin at
the crown's height, so it can spin), `Core` (the glowing sphere, pivot at its centre). Empty `ShieldOrigin` at
the core centre (where the game draws the dome). Emissive map: cyan conduits and core.
Axis: building convention, front (maintenance hatch) facing -Y.

## Animation (this asset must move)
Put three actions in the GLB (Blender NLA tracks, exported by the glTF exporter as animations), 30 fps:
- `Idle`: `Crown` turns a full 360 degrees about its vertical axis in 8 s at a steady speed, looping
  seamlessly (linear, last key = first key + 360 degrees); `Core` pulses scale 1.0 -> 1.08 -> 1.0 every 2 s.
- `PowerUp` (2.5 s, plays once): the three vanes fold out from folded-down (pointing up along the spine) to
  open, `Crown` spins up from still, `Core` grows from 0.2 to 1.0 scale. For this the vanes must be separate
  child objects of `Crown`: `Vane1`, `Vane2`, `Vane3`, each with its pivot at its hinge.
- `Overload` (3 s, plays once, when the shield breaks): `Core` flickers (rapid scale 1.0/1.25/0.7 jitter),
  `Crown` spins fast then shudders to a stop, vanes droop 25 degrees.
Render `preview_anim.gif`: three-quarter view, 800x600, looping, showing PowerUp then 4 s of Idle (one frame
every 0.2 s). Check it plays. List the actions, lengths and frame rate in README.md.
