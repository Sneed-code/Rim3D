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

# Chitinid_Razorwing (budget 70k tris, 2048 textures, 3 materials). DETAIL IS THE PRIORITY.
Game use: the **chitinid razorwing**, the flying soldier of an insect hive (with the ground brood delver, warrior and
the new ravager). A **giant predatory hornet-mantis**: it **hovers and darts** around its prey about 1.5 m up, slashes
viciously with two **long raptorial talon-forelegs**, and stabs with a **long curved stinger** that pumps **acid**.
Size: body **1.25 m long** (head to stinger tip; stinger alone ~0.35 m), **wingspan 2.0 m** (four wings: long front pair
~0.95 m each, shorter hind pair ~0.6 m, hooked together like a real wasp's), about 14 kg, thorax ~0.28 m thick.

Shape: a **triangular armoured head** with big wrap-around compound eyes, three small ocelli on top, short hooked
serrated **mandibles**, short elbowed antennae; a heavy **thorax** packed with flight muscle under thick ridged plates,
spiked shoulder flanges where the forelegs hang; a narrow **wasp waist** (petiole); a long, tapered, **segmented
abdomen** of 6 overlapping ring plates, curving slightly down, with lateral spines and spiracle holes, ending in a
**sheath and a long, curved, glossy black stinger** (polished, with a fine barbed edge and a tiny dark wet pore at the
tip where acid comes out). Two **raptorial talon-forelegs** (like a mantis but meaner): long femur with a double row of
saw-teeth, a tibia that folds against it like a jackknife, ending in a **curved hooked talon blade ~0.3 m** with a
bright worn edge. Two pairs of thin **walking legs** (middle and hind) with spiny tibiae and tarsal claws, tucked up and
dangling below in flight. Hairy fringes on the legs. Chitin plates thick at edges, scratched, dusty, a few old healed
cracks.

Bones, beyond the creature rules below: `Root` (ground) -> `Thorax` (the body bone; at rest the insect hovers with the
thorax centre **1.5 m above the ground**, legs dangling; ALL actions except Death keep it in the air) -> `Head` ->
`MandibleL/R`, `AntennaL/R` (2 bones each); `Thorax` -> `Petiole` -> `Abdomen1` .. `Abdomen5` -> `Stinger` (rigid)
-> `StingerTip` (end bone at the tip, pointing out along it: the game sweeps hits and spits acid from here); `Thorax`
-> `WingFL`, `WingFR`, `WingBL`, `WingBR` (each wing rigid on its bone, pivot at the wing root, so the game can flap or
tear it off); talon forelegs `CoxaTL/R` -> `FemurTL/R` -> `TibiaTL/R` -> `TalonL/R` -> `TalonTipL/R` (end bone);
walking legs `CoxaML/MR/HL/HR` -> `FemurML/..` -> `TibiaML/..` -> `TarsusML/..`.

Wings: in every action the four wings **beat** (a real figure-of-eight stroke: front and hind pair move together,
pitch flips at each end of the stroke) at **one full beat every 4 frames** (7.5 per second at 30 fps, readable, not a
blur), amplitude about 110 degrees; the game may speed them up. In Death they stop and fold or crumple.
Speeds (flight is in place, the game moves it): `Walk` = slow hovering cruise at 2.5 m/s (body tilted 15 degrees nose
down, legs trailing), `Run` = fast darting flight at 7 m/s (tilted 35 degrees, abdomen streamlined back, forelegs
folded tight). `Idle`: 4 s hover loop with bobbing (+-8 cm), small yaw looks, antennae twitching, abdomen pulsing,
talons flexing. `Attack`: about 0.8 s, the **talon slash**: it rears back, both talon-forelegs unfold and **slash down
and across in a scissor** (left then right, 0.15 s apart), then fold back. Extra actions: `AttackL`: about 0.7 s, a
single wide **left talon swipe** sideways; `AttackStab`: about 1.1 s, the **acid sting**: it pitches up, the abdomen
**curls forward under the body like a scorpion's tail** until the stinger points ahead at chest height of a 1.8 m man
about 1 m in front, jabs forward twice and pulses (the game squirts acid at the tip), then uncurls; `Charge`: 1 s loop
of a fast, low, diving lunge with talons out. `Hit`: knocked back in the air and recovering. `Death`: about 1.6 s:
wings stop, it **drops out of the air**, hits the ground on its side, legs curl inward (dead-bug pose), abdomen twitches
once; ends lying still on z = 0.
Extra previews: `preview_attack.png` (the sting pose, stinger forward), `preview_talons.png` (close-up of a talon and a
head), plus `preview_colours.png` (see Insect rules).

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
- `Chitinid_Razorwing_Chitin`: every hard plate. Its BaseColor must be painted **light and nearly grey** (value 0.55 to 0.85,
  saturation under 0.15) with all the detail (wear, scratches, darker sutures, dirt in creases) in value, plus the
  dark pattern markings in a near-black. ALSO deliver `T_Chitinid_Razorwing_ChitinMask.png` (2048, same UVs, linear): **R = main
  chitin colour area (1 where the hive colour goes), G = marking/pattern area (stripes, bands, spots; second hive
  colour), B = 0**. The game multiplies the grey by the hive's colour A in R and colour B in G. Also render
  `preview_colours.png`: the insect four times side by side tinted (yellow + black, red + black, pale bone + purple,
  green + brown) by multiplying the BaseColor in a quick shader, to prove the tint looks good.
- `Chitinid_Razorwing_Soft`: joint membranes, mouthparts' soft inner parts, inside caps: pale yellow-cream, wet (low roughness).
- `Chitinid_Razorwing_Wing` (flying insects only): the wings. BaseColor with an **alpha channel** (veins opaque dark, membrane
  alpha about 0.35, slightly iridescent blue-green tint), roughness low, two-sided. Keep wings as separate thin plates
  (2 to 4 mm thick, one-sided cards are fine if marked double-sided).
- Eyes may stay in `Chitinid_Razorwing_Chitin` (glossy black/very dark red, low roughness from the ORM). No emissive needed.

## Built to come apart (the game severs parts and throws them when it dies or is hit)
Every leg segment, every wing, the head, the antennae, the mandibles, the stinger and each abdomen segment must be
**weighted 100% to its own bone** (rigid, no blending across the cut except the thin soft membrane ring, which may
blend), so cutting along a bone gives a clean piece. Close each part's open end with a **cap of `Chitinid_Razorwing_Soft`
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
