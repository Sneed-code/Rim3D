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

# CoolerCompressor (budget 25k tris, 2048 textures, at most 3 materials). REALISM AND DETAIL ARE THE PRIORITY.
Game use: the **outdoor unit of a split-system air conditioner** (condensing unit with the compressor and a big fan),
standing on the ground in the 1 m tile just outside a wall; its indoor unit is in the wall behind it. Original design (no
brand names or logos), weathered by a tropical climate: sun-faded white paint, rust streaks from screws, dirt splash at
the bottom, a leaf or two caught in the fins, an old spider web in a corner.

## Frame (metres, Blender axes, origin at the bottom centre of its own 1 m tile, z = 0 is the ground)
- The wall it serves is behind it, on the **-Y side**: that wall's outside face is at **y = -0.75** (outside this tile;
  the tile edge is y = -0.50). The open air is +Y.
- **Concrete pad**: a cast concrete slab about 0.92 x 0.55 x 0.08 m, centred at y = -0.05, chipped edges.
- **Outdoor unit** on four rubber anti-vibration feet on the pad: a horizontal-discharge condensing unit about **0.84 m wide
  (X) x 0.32 m deep (Y, from about -0.28 to +0.04) x 0.62 m tall**, painted sheet-steel cabinet with pressed panel
  seams and bevelled edges. Its **front faces +Y**: a big round fan opening (about 0.46 m across) with a spiral wire
  **fan guard** grille, the fan blades visible through it. The back and left side show the **condenser coil**: thin
  aluminium fins (normal map + a few modelled frames) behind a protective wire mesh. A side service panel on the right
  (+X) with the two **service valves** (brass caps) where the pipes connect.
- **Line set**: two insulated copper pipes (foam insulation with white tape spiral), a power cable and a grey drain hose
  come out of the service valves, bend and run along the ground in a short grey plastic cover duct to the **tile edge at
  y = -0.50, z about 0.20..0.30, x about +0.20**, ending there in copper flare nuts (they join the indoor unit's pipes
  coming from the wall). A small grey **electrical disconnect box** on a post or bracket beside the unit with a cable.
- Everything inside x -0.5..+0.5 and y -0.5..+0.5, under 0.9 m tall.
- `Fan`: the fan's blades and hub (3 swept blades, black plastic, dusty), its own mesh object, origin at the hub, spins
  about the Y axis. Everything else is `Body`.
Axis: building convention as above (the wall side is -Y, the fan faces +Y).

## Animation (this asset must move)
- `Running` 1 s loop at 30 fps: `Fan` turns 4 full turns (linear, seamless loop).
- `SpinDown` 2 s: `Fan` slows from Running speed to a stop (eased).
- Each action its own glTF animation (NLA tracks), named exactly as above; actions move only `Fan`.
- Render `preview_anim.gif` (three-quarter view of the fan side, 800x600, Running looping) and `preview_back.png`.
  README.md lists the actions; `rig.json` the Fan pivot and axis.
