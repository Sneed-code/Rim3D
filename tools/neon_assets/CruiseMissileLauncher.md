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

# CruiseMissileLauncher (budget 60k tris, 2048 textures + emissive, at most 3 materials). DETAIL IS THE PRIORITY.
Game use: the **cruise missile launcher**, a compact launch platform the colony builds to fire a cruise missile at a far
target. A rugged, industrial frontier-military pad, ORIGINAL design (no real launcher copied, no national markings, no
text beyond small generic stencils and hazard stripes). It is a building, not a vehicle.

## The missile it holds (made separately, the game attaches it)
The missile is **10.0 m tall** standing on its tail, a booster 1.05 m wide at the bottom, the body 0.9 m wide, wings
folded flat. It stands **upright** on the launcher's mount ring. Add a plain grey 10 m x 1.0 m cylinder stand-in with a
cone top on the `MISSILE` empty in the previews only (NOT in the exported GLB) so the fit shows.

## Size and shape
- Footprint **4 x 4 m** (4 x 4 cells), building convention. A heavy steel **base deck** 0.6 m high with anti-slip
  plates, four hydraulic levelling jacks with round foot pads at the corners, a **flame trench / blast deflector** under
  the centre (a steel grate over a scorched curved deflector duct opening towards +Y, black with soot), a **launch mount
  ring** in the middle (1.3 m across) with four hold-down clamps.
- An **erector tower** at the back (+Y side): a lattice steel strongback **10.5 m tall** that stands beside the missile,
  hinged at its foot so it can lie down flat (for loading) and stand upright; on it **three pairs of clamp arms**
  (at ~2.5 m, ~5.5 m and ~8.5 m) that wrap round the missile and **swing open** at launch; cable trays, an **umbilical
  arm** that plugs into the missile and swings away, a maintenance ladder with safety cage, a red **aircraft warning
  lamp** at the top, floodlights.
- At the front corner a **control cabinet** with a heavy cable to the deck, a small hooded console with switches and an
  emissive status screen, a siren horn, a yellow-black striped railing round the deck edge, fire extinguisher, a coiled
  hose.
- Materials: olive-drab and grey industrial paint, sun-faded, chipped to bare and rusted steel on edges and walk plates,
  heavy soot and heat discolouring round the deflector and the mount ring, hydraulic oil stains, tropical mildew and
  mud splashes on the lower parts.

## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Base` (deck, jacks, deflector, mount ring, cabinet, railing; everything fixed).
- `Erector` (the whole strongback tower; pivot on its foot hinge axis, Blender X axis; upright at rest = 0 degrees,
  lying flat towards +Y = 90 degrees).
- `ClampL1`, `ClampR1`, `ClampL2`, `ClampR2`, `ClampL3`, `ClampR3` (children of `Erector`; pivot at each arm's hinge,
  they swing open 100 degrees).
- `Umbilical` (child of `Erector`; pivot at its root hinge).
- `Hatch` (optional: a flap over the deflector opening, pivot on its hinge).
- Empties: `MISSILE` (centre of the mount ring top, +Z up: where the missile's MOUNT goes), `EXHAUST_OUT` (the
  deflector's mouth, pointing out +Y), `BEACON` (warning lamp), `CONSOLE` (where a colonist stands to work it).
- Emissive: warning lamp (red), console screen (green/amber), floodlights.

## Actions (glTF, 30 fps, named exactly)
- `Idle` 4 s loop: nothing big moves; the beacon may blink via a tiny lamp shutter or just leave it static.
- `Raise` 6 s: the erector rises from lying flat (90) to upright (0), hydraulic and heavy (ease in/out).
- `Lower` 6 s: the reverse.
- `Launch` 2.5 s: from upright with clamps closed: the umbilical swings away, then all clamp arms swing open together
  (ends open). `Reset` 2 s: clamps close again.

## Extra previews
`preview_lowered.png` (erector lying flat), `preview_launch.png` (clamps open, stand-in missile in place),
`preview_scale.png` with the 1.8 m human beside it, `preview_anim.gif` (all actions, labelled). Write `rig.json` with
every part's pivot and hinge axis and every empty (metres, Blender axes). List actions in README.md.
