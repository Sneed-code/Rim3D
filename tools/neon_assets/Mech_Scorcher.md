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

# Mech_Scorcher (budget 40k tris, 2048 textures + emissive). DETAIL IS THE PRIORITY.
Game use: the **remnant scorcher**, a light combat machine of the Remnant (old autonomous war robots, same faction as
the reaper, dragoon and trooper) that scuttles up close and **sprays fire** from a flamethrower. A machine, not a
living thing. An ORIGINAL design (do not copy any existing game's robot). Think: a squat, low, heavy **four-legged**
arsonist robot, like an armoured mechanical tick or crab-dog, about **1.1 m tall** at the top of the tanks, 1.3 m long,
1.0 m wide, ~60 kg.

Shape: **four short powerful legs** (front pair reverse-jointed, used to kick and stamp, rear pair splayed) with wide
three-toed feet; a stocky armoured hull; a low armoured **head** at the front with a horizontal slit of orange-amber
sensor light plus a small targeting lens. On its back **two big pressurised fuel tanks** (cylinders with domed ends,
hazard stripes, a pressure gauge, valve wheels) feeding armoured braided hoses to the weapon. Under the head, on a
small armoured **turret mount**, the **flamethrower**: a thick flamer with a long heat-shielded nozzle, a ring of vent
holes, a small **pilot light** cup at the tip, an ignition coil, heat-shield plates around the nozzle.

Materials: soot-blackened dark olive and gunmetal armour plates, faded orange warning panels, **heavy soot and heat
discolouration** (straw, blue, rainbow) along the flamer and the front plates, scorched and blistered paint, oil and
fuel stains dripping from the tank valves, mud on the feet, dust in seams, chipped edges to bare metal. Emissive: the
visor slit, the lens, the pilot light (blue-white flame core), a faint glow in the ignition coil. No baked lighting.

Bones, beyond the creature rules below: `Body` -> `Head`; `Body` -> `TurretYaw` (the flamer mount, yaw joint, the game
turns it to aim) -> `Flamer` (pitch joint, the game pitches it to aim) -> `Muzzle` (end bone at the nozzle tip, pointing
out of it, where the game spawns the fire); `TankL`, `TankR` (each fuel tank rigid on its own bone, the game knocks them
off when damaged); a leg chain per leg (`ThighFL/FR/BL/BR`, `ShinFL/..`, `FootFL/..`).
Speeds: Walk 1.5 m/s (a scuttling trot), Run 4.5 m/s (a fast skittering charge, flamer held forward). Attack: a
rearing double stamp with the front legs. Extra action `Shoot`: 1.0 s loop of spraying, flamer levelled forward, the whole body bracing and sweeping a little side
to side with recoil judder; and `Aim`: 1 s loop holding the flamer levelled with small servo corrections.
## Creature rules (this one is a rigged, animated creature, not a building)
These override the building/hand-weapon parts of the shared brief:
- One `Armature` with a clean bone hierarchy (root bone `Root` at the ground under the body centre, then
  `Body`/`Pelvis`, spine/segments, every leg, arm, blade, head and gun as its own bone chain), and ONE skinned mesh
  object parented to it (armature modifier). Hard-surface parts may be weighted 100% to a single bone (rigid
  skinning is fine and preferred for armour plates); soft joints (cables, hoses, insect joints) may blend two bones.
  No shape keys, no constraints or drivers left in the export (bake them into the actions), no IK bones needed at
  runtime. Max 4 bone influences per vertex, at most ~80 bones.
- Real size in metres, standing in its rest pose with feet on z = 0, facing **-Y** in Blender (the glTF exporter makes
  that the file's +Z forward; say in README which way it faces). Origin and `Root` at the ground under the body.
- The actions below, each its own glTF animation (Blender actions pushed to NLA tracks, exported by the glTF exporter,
  "Animation > Group by NLA track" default), named exactly as written, 30 fps. Loops must loop seamlessly (first
  frame = last frame pose). Walk/Run are **in place** (the root bone does not travel; the game moves the creature):
  feet plant and push back with no sliding against the speed given, so the game can match it.
  - `Idle`: 4 s loop: breathing/servo sway, a small head or sensor turn, weight shift.
  - `Walk`: one full stride cycle in place, at the walk speed given below.
  - `Run`: one full stride cycle in place, at the run speed given below.
  - `Attack`: about 0.9 s, its melee strike (or the brief's attack), starting and ending in the Idle pose.
  - `Hit`: 0.4 s flinch, back to Idle pose.
  - `Death`: about 1.5 s collapse onto the ground (body ends lying still on z = 0, nothing below the ground), held on
    the last frame.
- Render `preview_anim.gif` (three-quarter view, 800x600, every action one after another, each labelled in the corner)
  and check it: no feet sliding, no parts flying apart, no mesh tearing at joints, death ends on the ground.
- Test the export: re-import the GLB in a fresh Blender, check the armature, skin and all six actions are there and
  play, and render the previews from that re-import. List bones, actions (frames, length) and the walk/run stride
  length per cycle (metres) in README.md.
- Triangle budget as given; 2048 textures (BaseColor, Normal, ORM, plus Emissive for eyes/lights), one material if
  possible.
- Also write `rig.json`: every bone's head and tail in metres (Blender axes).
