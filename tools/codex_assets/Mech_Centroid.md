# Mech_Centroid (budget 90k tris, 4096 textures, at most 3 materials)
Game use: the **Centroid**, the Remnant's heavy armoured crawler: a long, low, tank-like segmented war machine
that creeps over the ground like a giant armoured caterpillar / centipede and carries a six-barrel rotary
minigun on a turret. Detail and quality are the most important things in this brief.

**Look reference:** `reference.png` in this folder (top, front, side and back views). Open it and study it
before you start (use your image viewing tool). Match its overall design language closely: big overlapping
curved armour shells over a dark under-body, a domed turret head with a short six-barrel minigun on the front
segment, red glowing slits and barrel bores, small square vent/bolt holes on each shell. Where this text and the
picture disagree, this text wins (it is the real size and the parts the game needs). Make it better than the
picture: crisper bevels, real panel seams, wear.

## Size (real metres)
- Length about **5.2 m** nose to tail, width about **1.5 m** at the widest shell.
- Top of the body shells about **1.35 m**; top of the turret dome about **1.75 m** (as tall as a person).
- The belly sits about 0.18 m above the ground; it stands on short legs under the shells.

## Body plan (front to back)
- `Seg01`: the heavy front/head segment (the biggest shell, layered "brow" plates like the reference), with a
  dark sensor face at the very front (a recessed sensor band with red emissive optics) and the turret ring on top.
- `Seg02`..`Seg08`: seven body segments, each a big curved armour shell over a dark ribbed under-body. They get a
  little smaller toward the back. `Seg08` is the rounded tail cap (dark armoured end like the reference, with a
  small vent grille).
- Each segment has **one pair of short, thick, armoured legs** under the shell edges (`SegNN_LegL`, `SegNN_LegR`),
  centipede-like: a hip under the shell, one knee, a broad rubber-padded foot. Mostly hidden under the shells,
  visible from the side and low angles. 16 legs in all.
- **Telescoping overlap (very important, it bends in the game):** every shell's front edge slides UNDER the shell
  in front of it by 12 to 15 cm, and a dark ribbed armoured bellows sleeve joins the under-bodies, so that any two
  neighbouring segments can bend **18 degrees left/right and 10 degrees up/down** at their joint without ever
  showing a gap, a see-through hole or two shells passing through each other. Check this yourself: pose the bones
  at those limits and render a test.
- **Turret**, on top of `Seg01`:
  - `TurretYaw`: the armoured dome head on a turret ring; turns a full **360 degrees** around the vertical axis
    through the ring centre. Nothing on the dome or gun may hit the body shells at any yaw.
  - `GunPitch`: the gun cradle and receiver, pivoting on a horizontal trunnion inside the dome; it tilts from
    **-10 degrees (down) to +30 degrees (up)**, not further. At both limits and every yaw nothing clips.
  - `Barrels`: the six-barrel cluster with its clamp rings, spinning on its own axis (pivot on that axis).
    Barrel bores glow faint red (emissive), heat-blued tips.
  - `Muzzle`: a bone (or empty) at the centre of the barrel tips, pointing along the barrels.
  - Also a short armoured ammo feed chute from the dome down into `Seg01`.

## Materials and wear
- Shells: off-white / bone ceramic-composite armour (like the reference) with a faint warm tint, satin, sun-faded,
  chipped edges showing grey composite underneath, scratches, scorch and bullet strike marks on the front, oil
  streaks running back from the joints, red-brown jungle mud and dust caked low on the sides and legs, grime in
  every seam. Small square bolt holes / vents. A few generic stencilled warning marks are OK (no real logos or words).
- Under-body, bellows, legs, turret ring: dark graphite / gunmetal with real metal response (ORM blue = 1 there),
  worn bright on edges, oily.
- Emissive (separate Emissive texture): red sensor optics, thin red status slits on the dome sides, barrel bores.
- NO baked lighting, shadows or AO in BaseColor. 4096 BaseColor, Normal (OpenGL), ORM, Emissive.

## Rig (built for procedural animation in the game)
The game moves the segments, turret and gun itself in code (the body follows the head's path over bumpy ground,
the turret tracks targets), so the rig must be simple and exact:
- One `Armature`: `Root` (on the ground under the middle of the body) -> `Body` -> `Seg01` -> `Seg02` -> ... -> `Seg08`
  (a chain). Each `SegNN` bone's head sits on the body's centre line at **the joint with the segment in front of it**
  (for `Seg01`: at its own centre), at about 0.6 m height, pointing backwards. `SegNN_LegL/R` are children of their
  segment with the head at the hip; optional `SegNN_FootL/R` children at the ankle. `TurretYaw` is a child of
  `Seg01` (head at the ring centre, pointing straight up), `GunPitch` a child of `TurretYaw` (head on the trunnion
  axis, pointing forward), `Barrels` a child of `GunPitch` (head on the spin axis, pointing forward), `Muzzle` a
  child of `Barrels` at the barrel tips.
- ONE skinned mesh object, every rigid part weighted **100 % to exactly one bone** (shells to their segment, legs
  to their leg/foot bone, dome to `TurretYaw`, cradle to `GunPitch`, barrels to `Barrels`). Only the soft
  bellows sleeves may blend between two neighbouring segment bones. Max 4 influences. No shape keys, constraints or
  drivers in the export.
- Rest pose: straight body, turret facing forward, gun level, standing on its legs with feet on z = 0, facing
  **-Y** in Blender (the front / gun points -Y). Origin and `Root` at the ground under the body centre.
- Also write `rig.json`: for every bone its head position in metres in Blender axes, and the segment spacing
  (distance between neighbouring `SegNN` heads), so the game can lay the segments along a path.

## Actions (fallback clips and preview; in place, 30 fps, seamless loops)
- `Idle` 4 s loop: servo breathing, the turret makes a slow small scan left/right, segments settle slightly.
- `Walk` one cycle, ground speed **0.8 m/s**: a **caterpillar / centipede wave**: the legs step in a ripple that
  runs from the front to the back (each pair a little after the pair in front of it), and each segment rises and
  falls a few centimetres as the wave passes, so the whole body ripples. Feet plant without sliding.
- `Run` one cycle, ground speed **1.8 m/s**: the same wave, faster and bigger.
- `Shoot` 0.8 s: barrels spin up and fire with small recoil of `GunPitch`, back to the Idle pose.
- `Attack` 0.9 s: the front segment rears up and slams down (a ram), starting and ending in the Idle pose.
- `Hit` 0.4 s flinch. `Death` about 1.8 s: the legs give out, segments sag onto the ground one after another,
  the turret droops to its lowest pitch; held on the last frame, nothing below the ground.

## Extra previews (besides the shared ones)
- `preview_bend.png`: the body bent in a curve (each joint about 15 degrees the same way) with the turret turned
  90 degrees to the side and the gun at +30 degrees, three-quarter view from above, to prove there are no gaps or
  clipping.
- `preview_anim.gif` (three-quarter view, 800x600, every action one after another, each labelled in the corner).
- `preview_scale.png` with the 1.8 m human silhouette beside it.
- Re-import the GLB in a fresh Blender and render all previews from that re-import; list bones, actions (frames,
  length), stride per cycle and the segment spacing in README.md.
