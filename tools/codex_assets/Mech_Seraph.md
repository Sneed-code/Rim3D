# Mech_Seraph (budget 60k tris, 2048 textures + emissive, at most 2 materials). DETAIL IS THE PRIORITY.
Game use: the **remnant seraph**, a hovering war machine of the Remnant (old autonomous war robots, same faction as the
reaper, dragoon, trooper, scorcher, centroid and breacher). It **floats about 1.6 m above the ground**, slowly turning,
and its single **central scope** (a big optic and emitter) **orbits all the way round the sphere's centre on a ring
track** to aim, firing **pulse lasers**; it also projects a **magnetic field** around itself (four field fins open out
and crackle). A machine. **Sneed's own original design**: do not copy any game's drone or robot.

## Shape (real metres)
- A **sphere 1.3 m across**, about 260 kg, made of **white ceramic-composite armour panels** like a premium spacecraft:
  pristine glossy-satin white with thin dark panel gaps, recessed seams, small black hex vent grilles, tiny engraved
  serial-like stencils (no readable text), a few panels in pale grey, and fine **cool cyan light lines** in some seams.
- An **equatorial ring track** (a thick dark-metal band with a precision rail groove) that runs round the sphere's
  middle; riding on it, the **Scope**: a heavy armoured housing that bulges out ~0.3 m with a big **multi-element lens**
  (glass with layered rings, iris blades inside, cyan-white emissive core) and a short **pulse-laser emitter barrel**
  under it with cooling fins and a focusing ring. The Scope travels 360 degrees round the ring (yaw) and tilts -40 to
  +40 degrees (pitch) in its cradle.
- **Four field fins** (curved white blades with dark inner faces carrying coil windings and emitter studs) set flush
  into the upper sphere at 90 degrees apart; they **swing open 50 degrees** outward when the magnetic field is on.
- Underneath: a **hover drive**: a dark ring of three small anti-grav emitters with a soft blue glow and heat-shimmer
  louvres, small vectoring vents round the lower half; on top: a sensor crown (small antenna spikes, a status ring).
- Fine sci-fi greebles where the panels part: exposed machinery, cable runs, actuators of the fins.
## Materials and wear
White ceramic armour (glossy, slight clearcoat, faint scuffs and a few scorch streaks and small chips showing dark
composite under), dark gunmetal ring and machinery, black glass. Emissive: lens core, seam light lines, hover emitters,
fin coils (cyan-blue). Lightly worn: it is old but well kept; dust only in crevices. No baked lighting.
## Rig (creature-style rigged machine; see the rules below)
Bones: `Root` (on the ground under the centre) -> `Body` (the sphere, centre **1.6 m above the ground** at rest) ->
`ScopeYaw` (pivot at the sphere's centre, vertical axis; the Scope housing + its ring carriage rigid on it; the game
turns it all the way round) -> `ScopePitch` (the tilt cradle pivot) -> `Muzzle` (end bone at the emitter's mouth,
pointing out of it, where the game starts the laser); `Body` -> `FinN`, `FinE`, `FinS`, `FinW` (each fin rigid on its
bone, pivot at its hinge), `Body` -> `Crown`, `Body` -> `HoverRing` (underside drive, rigid). Facing **-Y** with the
Scope at rest pointing -Y. All plates 100% on one bone (it is rigid; the game knocks the fins and crown off when badly
hurt).
Actions (30 fps): `Idle` 4 s loop (gentle float bob +-5 cm, slow sway, the scope scanning left/right 30 degrees, lens
iris breathing), `Walk` 2 s loop (drifting forward at 1.6 m/s: tilted 8 degrees forward, in place), `Run` 1 s loop (fast
glide at 3.5 m/s, tilted 15 degrees), `Shoot` about 0.6 s (a pulse: the lens flares, the emitter recoils 3 cm and the
sphere rocks back 3 degrees), `FieldOn` about 1.2 s (the four fins swing open 50 degrees and stay; held on its last
frame) and `FieldOff` (reverse), `Attack` (it rams: 0.9 s lunge forward and back), `Hit` 0.4 s jolt, `Death` about 1.8 s
(the hover fails: it sputters, drops, hits the ground and rolls a little, fins snapping half shut; ends resting on
z = 0 with the sphere's bottom on the ground).
Render `preview_anim.gif` (all actions labelled), and extra previews `preview_field.png` (fins open), `preview_scope.png`
(close-up of the scope and lens) and `preview_scale.png` with the 1.8 m human beside it hovering.
## Creature rules (rigged machine)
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
