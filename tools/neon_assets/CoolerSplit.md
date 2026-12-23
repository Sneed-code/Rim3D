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

# CoolerSplit (budget 25k tris, 2048 textures + small emissive, at most 3 materials). REALISM AND DETAIL ARE THE PRIORITY.
Game use: the **indoor half of a split-system air conditioner** (like a modern wall-mounted ductless "split system" head
unit), fitted into the TOP THIRD of a 0.5 m thick, 3.0 m tall colony wall like a window. The game draws the wall itself
(with a rectangular opening) around this model: you make ONLY the machine and what fills the opening, never the wall.
Original design (no brand names or logos), clean but lived-in: faint dust on top, a yellowed edge, a fingerprint smudge
by the controls, a little rust on the outdoor-side screws, tropical colony grime.

## Frame (metres, Blender axes, origin at the bottom centre of the 1 m wall cell, z = 0 is the floor)
- The wall occupies x -0.5..+0.5, y -0.25..+0.25, z 0..3.0. The room being cooled is on the **-Y side (cold side)**, the
  outdoors where the heat goes is **+Y (hot side)**.
- The wall's **opening** that this model must fill exactly: **x -0.40..+0.40, y -0.25..+0.25, z 2.00..2.85**. Fill it with
  a steel **wall sleeve / mounting frame** (a 4-sided steel box lining the opening, 2 cm thick sheet, with a backing plate
  and foam insulation visible at its edges), so you can never see through. Nothing of this model may poke into the wall
  outside the opening (the wall's own faces are at y = -0.25 and y = +0.25).
- **Indoor unit** on the cold face: a sleek wall-mounted split AC head unit, **0.96 m wide (x -0.48..+0.48), 0.30 m tall
  (z 2.22..2.52), 0.22 m deep (y -0.47..-0.25)**, so there is a clear gap of wall above it (it does not reach the top) and
  it is as wide as the wall cell. Rounded front, a slightly glossy off-white plastic shell with fine seams, a front
  intake panel with subtle horizontal texture, top intake grille (fine slots with depth), a slim display window with a
  small blue-green temperature readout and a green power lamp (emissive), a little IR receiver dot, the outlet slot along
  the bottom with vertical vanes visible inside it. A narrow gap between the unit's back and the wall face (mounting plate).
- **Louvre**: the long horizontal air flap that closes the outlet slot along the bottom front edge of the indoor unit,
  about 0.86 m long x 0.06 m wide, curved. Its own mesh object named `Louvre`, origin on its hinge line (a line along X
  at the back edge of the flap), so it swings about the X axis: 0 degrees = closed flush with the shell, positive =
  swings open downward/outward into the room.
- **Hot side (+Y face)**: where the sleeve meets the outside face, a weathered steel cover plate with a small louvred
  weather hood, and the **refrigerant line set** coming out of it: two insulated copper pipes (one thicker, both wrapped
  in black foam insulation and white PVC tape spiral, with visible copper flare nuts at the ends), a grey drain hose and
  a power cable, together run in a **grey plastic line-set cover duct** (trunking, about 0.10 x 0.07 m) that goes down
  the +Y wall face from z 2.3 to the floor, held by screwed brackets, sitting on the face (y +0.25..+0.33). At the
  bottom it bends 90 degrees away from the wall and the pipes leave the duct, running along the ground to the cell edge
  at **y = +0.50, z about 0.20..0.30**, where they end in copper flare nuts (the outdoor unit in the next cell connects
  there). A small drip of condensation stain under the drain end.
- No floor plate, no wall.
Separate parts: `Body` (everything fixed) and `Louvre`. Axis: building convention as above (cold side -Y).

## Animation (this asset must move)
- `Running` 2 s loop at 30 fps: `Louvre` swings smoothly between 28 and 42 degrees open (eased sine, seamless loop:
  first frame = last frame, starting at 35 degrees).
- `Close` 1 s: `Louvre` from 35 degrees open to 0 (closed), eased.
- Each action its own glTF animation (Blender actions pushed to NLA tracks), named exactly as above; actions move only
  `Louvre`.
- Render `preview_anim.gif` (three-quarter view of the cold side, 800x600, Running a few times, looping) and also
  `preview_back.png` (the hot side with the line set). Show in `preview_scale.png` the 1.8 m human AND a grey 1 x 0.5 x 3 m
  wall with the 0.8 x 0.85 m opening at z 2.00 (preview only: never export it). List the actions in README.md; write
  `rig.json` with the Louvre pivot and axis.
