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

# Chitinid_Ravager (budget 70k tris, 2048 textures, 2 or 3 materials). DETAIL IS THE PRIORITY.
Game use: the **chitinid ravager**, the heavy ground shock-trooper of an insect hive (with the brood delver, warrior and
the flying razorwing). It **scuttles fast on four walking legs**, rears up and **tears into people with two huge
scythe-claw arms**. A heavy, hunched, armoured brute of an insect: think a cross of a mantis, a soldier ant and a
rhinoceros beetle, with **two stubby vestigial wing-cases** on its back (too small to fly, folded shut, they flare open
when it threatens). Size: **1.5 m tall** at the top of its humped back when standing, **2.3 m long**, 1.3 m wide
across the legs, about 180 kg.

Shape: a **wedge-shaped armoured head** low at the front: a heavy face shield/clypeus with ridges, small deep-set compound
eyes, **big crushing mandibles** (serrated, wet inside), maxillary palps, short club antennae; a **massive humped
thorax** covered in thick overlapping banded plates like overlapping armour bands (a proper look of stacked shells,
each band with a raised ridge and worn edges), spiked flanges on the shoulders; the folded **wing-cases (elytra)** on
the hump with a glimpse of crumpled translucent wing under them; a **short heavy abdomen** of ring plates hanging low
behind. Two **scythe-claw arms** at the front, each: thick armoured upper arm, a forearm plate edged with a row of
hooked spines, and a **long curved blade-claw ~0.75 m** with a polished chipped edge and a groove (worn bright on the
edge, dirty at the base). **Four walking legs** (two each side) with thick spiny femurs, long tibiae and pointed
tarsal spikes that stab into the ground. Hairy setae tufts at the joints. Scarred, dusty, mud on the legs and claws.

Bones, beyond the creature rules below: `Root` -> `Thorax` (body bone) -> `Head` -> `MandibleL/R`, `AntennaL/R`;
`Thorax` -> `ElytronL/R` (wing-cases, pivot at the hinge, they open 60 degrees) -> `WingL/R` (the stub wing under
each); `Thorax` -> `Abdomen1` -> `Abdomen2` -> `Abdomen3`; claw arms `ShoulderL/R` -> `UpperArmL/R` -> `ForearmL/R`
-> `ClawL/R` -> `ClawTipL/R` (end bone, used for hit sweeps); legs `CoxaFL/FR/BL/BR` -> `FemurFL/..` -> `TibiaFL/..`
-> `TarsusFL/..`. 
Speeds: Walk 1.4 m/s (a jerky insect scuttle, legs in a proper alternating gait, body steady), Run 5.0 m/s (a fast
skittering charge, body low, claws held up and forward). `Idle`: 4 s loop: mandibles working, antennae feeling,
claws twitching, body rocking on its legs, elytra shivering once. `Attack`: about 0.9 s, a **right scythe smash**: it
rears up on its back legs, the claw rises high and **hammers down and through**. Extra actions: `AttackL`: about 0.8 s,
a **left scythe sideways rake** at waist height; `AttackStab`: about 1.0 s, a **double scythe impale**: both claws
stab forward and pull back toward the mandibles (a grab) with a mandible bite; `Threat`: 1.5 s: rears up, elytra flare
open, claws spread wide, mandibles gape (it hisses); `Charge`: 1 s loop of a low fast charge, claws forward. `Hit`:
flinch. `Death`: about 1.6 s: it stumbles, falls onto its side, legs curl inward, claws fold; ends lying still on z = 0.
Extra previews: `preview_threat.png` (Threat pose), `preview_claw.png` (close-up of a claw and the head), plus
`preview_colours.png` (see Insect rules).

# Insect rules (sneed 2026-12-04: "really good detail and exo-skeleton like insects")
This is a LIVING insect, so the usual "machine" words in the shared brief do not apply, but build it the way hard-surface
armour is built, because a real insect IS hard armour: an **exoskeleton of separate rigid chitin plates** (sclerites)
with crisp, thick edges you can see, overlapping segment rings on the abdomen, sutures and seams between plates, pits,
fine ridges, keels, spines, hairs (setae) as thin geometry or cards on legs and joints, and **soft pale joint membrane**
visible in the gaps between plates where the body bends (pleated, slightly wet). NO blobby or melted shapes, NO
smooth toy-like surfaces, NO cartoon faces. Study real wasps, hornets, mantises, tiger beetles and ant soldiers:
compound eyes as a dense faceted dome (real facets in the normal map), segmented antennae, mandibles with serrated inner
edges, leg segments (coxa, trochanter, femur, tibia, tarsus with tiny claws) with real joints. Original design, it must
not copy any game's creature: only the general idea "giant hive insect" is wanted.

## Colour per hive (VERY IMPORTANT, the game recolours it)
Different hives have different chitin colours, so the game tints the chitin in the engine. Use exactly these material
slots (names exact):
- `Chitinid_Ravager_Chitin`: every hard plate. Its BaseColor must be painted **light and nearly grey** (value 0.55 to 0.85,
  saturation under 0.15) with all the detail (wear, scratches, darker sutures, dirt in creases) in value, plus the
  dark pattern markings in a near-black. ALSO deliver `T_Chitinid_Ravager_ChitinMask.png` (2048, same UVs, linear): **R = main
  chitin colour area (1 where the hive colour goes), G = marking/pattern area (stripes, bands, spots; second hive
  colour), B = 0**. The game multiplies the grey by the hive's colour A in R and colour B in G. Also render
  `preview_colours.png`: the insect four times side by side tinted (yellow + black, red + black, pale bone + purple,
  green + brown) by multiplying the BaseColor in a quick shader, to prove the tint looks good.
- `Chitinid_Ravager_Soft`: joint membranes, mouthparts' soft inner parts, inside caps: pale yellow-cream, wet (low roughness).
- `Chitinid_Ravager_Wing` (flying insects only): the wings. BaseColor with an **alpha channel** (veins opaque dark, membrane
  alpha about 0.35, slightly iridescent blue-green tint), roughness low, two-sided. Keep wings as separate thin plates
  (2 to 4 mm thick, one-sided cards are fine if marked double-sided).
- Eyes may stay in `Chitinid_Ravager_Chitin` (glossy black/very dark red, low roughness from the ORM). No emissive needed.

## Built to come apart (the game severs parts and throws them when it dies or is hit)
Every leg segment, every wing, the head, the antennae, the mandibles, the stinger and each abdomen segment must be
**weighted 100% to its own bone** (rigid, no blending across the cut except the thin soft membrane ring, which may
blend), so cutting along a bone gives a clean piece. Close each part's open end with a **cap of `Chitinid_Ravager_Soft`
flesh-coloured, slightly yellow-green inner tissue** (a "cross-section": pale ring of chitin, wet yellowish meat
inside), so a severed leg or a broken wing root shows insect insides, not a hole. Its blood is yellow; the game draws
that.

## Rig and actions
### Creature rules (rigged and animated)
These override the building/hand-weapon parts of the shared brief:
- One `Armature` with a clean bone hierarchy (root bone `Root` at the ground under the body centre, then
  `Body`/`Pelvis`, spine/segments, every leg, arm, wing, head and stinger as its own bone chain), and ONE skinned mesh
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

## Inspiration image
`reference.png` in this folder is an inspiration picture sneed picked (a creature from another game). Use it only for the general feel: the silhouette, the bladed talon limbs, the glossy segmented chitin and the colour banding. Do not copy its design; make our own original creature to this brief, with more detail than the picture.
