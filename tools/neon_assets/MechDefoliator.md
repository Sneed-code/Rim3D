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

# MechDefoliator (budget 24k tris, 2048 textures)
Game use: MechDefoliator, a hostile mechanoid cluster building that kills every plant around it (it sprays
a defoliant mist in a wide ring). 2 x 2 cell footprint, ~2.8 m tall. A squat armoured four-legged
machine-made housing on a reinforced pad; on top a tall central mast with a rotating sprayer head carrying
four nozzle arms; ribbed chemical tanks with sickly yellow-green sight glasses on two sides; hoses and pipes
between tanks and mast; a pump block with a piston at the front. Machine-made (NOT colonist-built): dark
gunmetal and olive-grey armour plates, precise seams, hazard chevrons, chemical staining and corrosion
streaks running down from the nozzles, dead brown plant matter stuck around the feet, dust and scuffs.
Menacing, alien-industrial, same family as the game's mechanoids.
Separate parts: `Base` (housing, tanks, pipes), `Head` (the sprayer head with the four nozzle arms, pivot =
vertical axis through the origin at the head's height), `Piston` (the pump rod, pivot at its bottom, it
slides along its own axis). Empty `Nozzle1`..`Nozzle4` at the four nozzle tips (the game emits mist there).
Emissive map: the yellow-green sight glasses and small status lights.
Axis: building convention, front (pump block) facing -Y.

## Animation (this asset must move)
Put three actions in the GLB (Blender NLA tracks, exported by the glTF exporter as animations), 30 fps:
- `Idle`: `Head` turns 360 degrees about its vertical axis in 10 s at a steady speed, looping seamlessly
  (linear, last key = first key + 360 degrees); `Piston` strokes 12 cm up and back every 1.5 s, looping.
- `Spray` (loop, 4 s): `Head` turns faster (360 degrees in 4 s, seamless), `Piston` strokes every 0.5 s,
  nozzle arms (separate child objects of `Head`: `Arm1`..`Arm4`, pivots at their roots) tilt down 15 degrees.
- `Shutdown` (2 s, once): `Head` slows to a stop, `Piston` sinks to its lowest point, arms fold up 30 degrees.
Render `preview_anim.gif`: three-quarter view, 800x600, looping, 4 s Idle then 4 s Spray (one frame every
0.2 s). Check it plays. List the actions, lengths and frame rate in README.md.
