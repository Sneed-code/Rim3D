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

# REDO (sneed 2026-12-03): the first breacher was "not detailed enough, not good"
The first version (2026-12-02) read as a stack of soft, pillowy yellow boxes: every plate the same rounded slab with
the same blurry texture, no mechanical structure visible between plates, stubby proportions, a flat front face, and
the claws were the only interesting part. Make it again from scratch, far better, as a hero enemy for a AAA game.
Keep every bone name, action name and speed below exactly (the game already uses them).
- **Hard-surface modelling, not boxes.** Plates with crisp chamfered edges (0.5 to 2 cm bevels), thickness you can see
  at the edges, layered and overlapping like real armour (3 to 4 layers on the shoulders and chest), cut-outs, vents
  with slats, recessed panels, bolted flanges, hinges and access hatches. No plate may look inflated or pillowy.
- **Visible machinery between the plates**: hydraulic rams with polished chrome rods and dirty seals at every big joint
  (shoulders, elbows, knees, ankles), bundles of braided hoses and cables in looping runs, pistons, gear rings and
  bearings at the joints, an exposed spine of vertebra-like actuators down the back, a radiator grille, exhaust stacks.
- **Proportions**: a brutal silhouette: huge shoulders and forearms, a deep chest leaning forward, the head sunk low,
  short thick legs; long arms so it can knuckle-walk. Readable from 30 m as "heavy mining brute".
- **Texturing with real variation**: worn safety-yellow paint with edge wear to bare steel on every edge (from the
  curvature), scratches that follow the plate shapes, dents, grime gathered in crevices (from AO), rust streaks running
  down from bolts, mud and rock dust caked heavier near the ground, oil drips, soot round exhausts, some plates swapped
  for Remnant gunmetal ones. Roughness must vary (polished wear, matte dust, oily patches). Use the full 2048 maps with
  2 materials if that gives more detail (armour, and machinery/claws). Make the normal map carry rivets, weld beads,
  panel seams, knurling and stencils.
- Use the full 60k triangle budget where it shows (claws, drills, joints, head), and check the close-up preview
  critically against a modern AAA game robot before you finish. Do two improvement passes, not one.
- Keep it **one solid mesh** on the bones (rigid skinning); armour plates the game may knock off are fine as part of
  the mesh.

---

# Mech_Tunneler (budget 60k tris, 2048 textures + emissive, at most 2 materials). DETAIL IS THE PRIORITY.
Game use: the **remnant breacher**, a heavy close-combat machine of the Remnant (old autonomous war robots, same faction
as the reaper, dragoon, trooper, scorcher and centroid): a **mining machine turned brute** that walks slowly through
gunfire behind a shimmering energy shield and **tears people apart with two gigantic power claws**. A machine, not a
living thing. An ORIGINAL design (do not copy any existing game's robot). Think: a hunched, enormously heavy
**bipedal mining mech** with a gorilla-like stance, about **2.3 m tall** at the top of its back, 1.7 m wide at the
shoulders, 210 kg, ultra-thick armour.

Shape: two short, massive **legs** (thick armoured thighs, hydraulic knees, wide splayed three-toed feet with heel
spurs), a heavy armoured pelvis; a huge **hunched torso** that leans forward: a thick chest plate like a mining
vehicle's front, layered shoulder armour, and the **head** sunk low between the shoulders: a small armoured dome
with a heavy visor and a cluster of **cold blue-white sensor lights** (one big, three small) and floodlamps. On its
back a **shield projector unit** (a ring of three emitter prongs around a domed generator with blue-glowing coils) and
two small **smoke-pop launcher tubes**. Two long **arms** (it can lean on its knuckles): heavy upper arms with big
shoulder actuators, armoured forearms, and the hands ARE the **power claws**: each a huge three-fingered claw of
hardened steel ~0.7 m long (thick hooked fingers with worn bright edges, a thumb spur), with a **rock-drill bit** in
the middle of each claw (a fluted conical drill ~30 cm, separate bone so the game can spin it).

Materials: industrial **faded safety-yellow and grime-black** armour (a mining machine claimed by the Remnant: some
plates repainted Remnant gunmetal with small orange marks), deep scratches and dents, **rock dust, dried mud and
grit** caked on the claws, forearms and feet, polished worn steel on the claw tips and drill flutes, oil and
hydraulic fluid stains, soot, chipped paint everywhere, small generic stencils. Emissive: the sensor cluster, the
shield emitter coils (blue), small status lamps. No baked lighting.

Bones (humanoid-like layout), beyond the creature rules below: `Root` -> `Pelvis` -> `Spine1` -> `Spine2` -> `Chest` ->
`Neck` -> `Head`; `Chest` -> `ShieldUnit` (the back shield projector, rigid on its own bone, the game knocks it off
when the machine is badly hurt); `Chest` -> `ShoulderL/R` -> `UpperArmL/R` -> `ForearmL/R` -> `ClawL/R` (wrist; the
claw rigid on it) -> `DrillL/R` (the drill bit, spinning about its own long axis) and `ClawTipL/R` (an end bone at the
claw tip, used for hit sweeps); legs `ThighL/R` -> `ShinL/R` -> `FootL/R` -> `ToeL/R`.
Speeds: Walk 0.9 m/s (a heavy, swaying stomp; the ground should feel it), Run 1.9 m/s (a lumbering, leaning charge,
knuckles near the ground). Attack: a **right-claw overhead smash** down and through. Extra actions: `AttackL`: about
1.0 s, a **left-claw sideways rake**; `AttackStab`: about 1.3 s, a **two-claw drill thrust** (both claws punched
forward together, drills spinning); `Charge`: a 1 s loop of a low, head-down lunging charge. Each starts and ends in
the Idle pose.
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
