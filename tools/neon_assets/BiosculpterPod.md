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

# BiosculpterPod (budget 25k tris, 2048 textures, at most 2 materials)
Game use: **biosculpter pod**, a high-tech body-sculpting and healing pod a colonist lies in for days while
nanomachines rework the body; 2 x 3 cells (~1.9 x 2.9 m), ~1.5 m tall. Detail and quality matter most.
Look: a sleek reclining pod like a medical-grade bathtub crossed with a seed: a sculpted white-ceramic and pale
grey-green composite shell on a heavy machined base with recessed cooling vents and cable trunks, a long curved
**transparent canopy** (smoky green-tinted glass with a thin frame) over a padded reclining couch with head
cradle and body contours, inside the canopy a misty **amber-green nutrient fluid glow** along the floor (emissive
strip, its own mesh), a ring of articulated **nanite emitter arms** under the canopy rim (6 slim arms with
glowing tips), a side control column with a curved touch panel of abstract glowing glyphs (no readable text),
three thick hoses to a rear tank with a visible fluid level window, small status lights. Clean medical look but
lived-in: fingerprints on the canopy, scuffs at the step, jungle dust on the base, a repaired panel.

Separate parts (each its own mesh with its pivot at its real hinge): `Body`, `Canopy` (hinged at the back edge,
opens upward ~70 degrees), `Arms` (the six emitter arms, may be one object if they move together; or `Arm1`..`Arm6`
on an armature), `Glow` (the fluid/emissive strip), `Panel`. Empty `Sleep` where the body lies (lying spot).
Axis: building convention, footprint centred, long side along Y, the head end toward +Y, the step/front -Y.

## Animation (in the GLB, 30 fps, named actions)
- `Idle` 6 s loop: canopy closed, the glow breathes slowly, the arms rest.
- `Working` 6 s loop: canopy closed, the emitter arms sweep slowly back and forth over the couch in a wave, glow
  brighter and pulsing.
- `Open` 2 s (one-shot): canopy swings up, arms fold away. `Close` 2 s: the reverse.
Previews also: `preview_anim.gif` (800x600, every action labelled) and `preview_open.png` with the canopy open.
