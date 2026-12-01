# Mech_Reaper (budget 60k tris, 2048 textures, at most 2 materials)
Game use: the **remnant reaper**, the Remnant machine faction's melee hunter: a fast, deadly predator robot that
sprints at its prey and cuts it apart with two long **blade arms**. Same faction as the Centroid and the remnant
trooper, but its own design. An ORIGINAL design: it must NOT copy any existing game's robot (no exact copy of any
known "scythe-arm" mech). Think: a lean, hunched, terrifyingly fast hunting machine, part praying mantis, part
greyhound, part surgical tool. Detail and quality are the most important things in this brief.

## Size and shape (real metres)
- About **1.95 m tall** standing upright (head top), 0.7 m wide at the shoulders, very slim; 100 kg.
- **Two long digitigrade (reverse-jointed) legs** built for sprinting: long thin shins with exposed hydraulic
  rams, carbon-black muscle-like cable bundles, splayed three-claw feet with a rear spur. Narrow armoured pelvis.
- A **slim armoured spine/torso** leaning forward (hunched ~25 degrees at rest), with a visible articulated
  spine column at the back, a small armoured power heart behind a vented chest plate, cooling fins down the back.
- A small, low, **predatory head** on a long neck: a narrow wedge skull with no face, a **thin horizontal slit of
  red-orange sensor light** across the front (emissive, plus two tiny secondary optics), side sensor fins like
  swept-back ears, a jaw-like intake below.
- Two arms: short upper arms with big shoulder actuators, and the **forearms ARE the blades**: each forearm ends
  in a long curved **monomolecular blade ~0.9 m long** (a scythe-like curve, single edge on the inside, a bright
  polished bevelled edge line, a darker heat-blued spine, a small serrated hook near the tip), hinged at the wrist
  so the blade can fold back along the forearm or swing out. Small three-finger manipulator claws tucked under each
  wrist.

## Materials and wear
- Dark graphite-grey and gunmetal armour plates, matte black under-structure, **bone-white accent plates** on the
  skull and shoulders (fading, chipped), thin **red-orange warning stripes** and faction marks (generic, no text).
  Bare polished steel on the blades with a mirror edge and fine scratch lines; dried dark-red blood and plant sap
  streaks on the blades, mud splashed up the legs, scorch marks, oil weeping at the knees, dust in seams.
- Emissive: the sensor slit, the two optics, a faint glow in the chest vent. NO baked lighting/AO in BaseColor.

## Rig (humanoid layout so the game can blend its own motion; also usable for humanoid retargeting)
- One `Armature`: `Root` (ground under the body) -> `Pelvis` -> `Spine1` -> `Spine2` -> `Chest` -> `Neck` ->
  `Head`; `Chest` -> `ShoulderL/R` -> `UpperArmL/R` -> `ForearmL/R` -> `BladeL/R` (wrist hinge; the blade is
  rigid on it) -> `BladeTipL/R` (an end bone at the blade tip, used by the game for hit sweeps); `ForearmL/R` ->
  `ClawL/R`. Legs: `ThighL/R` -> `ShinL/R` -> `AnkleL/R` -> `FootL/R` -> `ToeL/R`.
- ONE skinned mesh; rigid plates 100 % to one bone each, only cables/soft sleeves blend two bones; max 4
  influences; no shape keys, constraints or drivers in the export.
- Rest pose: standing hunched, blades folded half out to the front-sides, feet on z = 0, facing **-Y** in Blender.
  Origin and `Root` at the ground under the body.
- Also write `rig.json`: every bone's head and tail in metres (Blender axes), and each blade's length.

## Actions (in place, 30 fps; loops seamless). It must feel FAST, snappy and predatory, never robotic-slow.
- `Idle` 4 s loop: a twitchy hunter: head snaps to look around in quick small jerks, blades flex open and closed,
  weight shifts, servo breathing.
- `Walk` one cycle at **1.6 m/s**: a stalking, low, deliberate prowl, blades held ready.
- `Run` one cycle at **4.7 m/s**: an explosive forward-leaning sprint, long strides, blades swept back like
  wings, head low and level. Feet plant without sliding at that speed.
- `Attack` 0.6 s: a fast diagonal slash with the right blade (wind-up 0.2 s, hit at ~0.28 s), back to Idle.
- `AttackL` 0.6 s: the mirror slash with the left blade.
- `AttackStab` 0.7 s: both blades lunge forward and stab together (hit at ~0.35 s), body thrusting forward in place.
- `Charge` 0.8 s: a leaping lunge pose: crouch, spring, blades raised over the head and brought down (hit ~0.5 s).
- `Hit` 0.4 s flinch with a sharp jerk. `Death` ~1.6 s: sparks out, legs buckle, collapses forward onto its
  blades and rolls to one side, held on the last frame, nothing below the ground.

## Extra previews
- `preview_anim.gif` (three-quarter view, 800x600, every action labelled), `preview_scale.png` next to the 1.8 m
  human silhouette, `preview_blades.png` close-up of a blade edge and wrist hinge.
- Re-import the GLB in a fresh Blender, render the previews from it, and list bones, actions, hit times and stride
  per cycle in README.md.
