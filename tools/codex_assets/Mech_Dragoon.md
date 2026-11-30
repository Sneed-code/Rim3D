# Mech_Dragoon (budget 60k tris, 2048 textures, at most 2 materials)
Game use: the **remnant dragoon**, the Remnant machine faction's long-range sniper: a four-legged walking gun
platform that stalks at the edge of a fight and picks targets off with a long **needle rifle** on a turret that
turns all the way round (360 degrees) and tilts. Same faction as the Centroid, trooper and reaper, its own look.
An ORIGINAL design (must not copy any existing game's robot). Detail and quality are the most important things.

## Size and shape (real metres)
- About **1.55 m tall** to the top of the turret, **1.6 m long** and 1.1 m wide across the feet; 110 kg.
- A low, compact **armoured body** slung between **four long insect-like legs** (each leg: hip actuator, thigh
  going up and out, a knee above the body line, a long shin down to a pointed armoured foot with a rubber grip pad;
  hydraulic rams and cable bundles on each). The legs make it look like a big steel spider-goat: alert, nimble.
- On top a **turret ring** (visible bearing race and ring gear) carrying the **turret head**: a wedge-shaped sensor
  pod with a large round **cyan-white main optic**, a smaller rangefinder lens and a laser emitter, and the
  **needle rifle**: a very long, slim barrel (~1.3 m) with a rail-gun-like look: twin parallel accelerator rails
  with coil rings along them, a slim fluted inner barrel, a heat-sink fin pack at the breech, a **needle magazine**
  cassette on the side with visible slim darts, a muzzle with a small flash hider. The rifle sits in a cradle on
  trunnions so it tilts up and down.
- A rear power pack with cooling fins and a short antenna whip, a small tail-like counterweight under it.

## Materials and wear
- Gunmetal and dark grey-blue armour with **pale sand-tan** camouflage plates and a few **red-orange** faction
  stripes (generic marks, no text), black rubber joints, polished steel rams and accelerator rails (blue-heat tint
  near the muzzle). Chipped paint, scorch at the muzzle and fin pack, red-brown jungle mud up the legs, oil
  streaks, dust in seams, a few dents and a bullet scrape on the turret.
- Emissive: the main optic, the laser emitter dot, faint cyan glow lines on the coil rings. No baked lighting/AO.

## Rig (the game turns the turret and tilts the gun itself in code)
- One `Armature`: `Root` (ground under the body centre) -> `Body`; legs `LegFL/FR/BL/BR` (hip) -> `KneeFL/...`
  -> `ShinFL/...` -> `FootFL/...`; `TurretYaw` child of `Body` (head at the ring centre, pointing straight up; it
  must be able to spin a full 360 with nothing hitting the body or legs), `GunPitch` child of `TurretYaw` (head on the
  trunnion axis, pointing forward), `Muzzle` child of `GunPitch` at the barrel tip pointing along the barrel. A
  `Magazine` bone under `GunPitch` is optional.
- ONE skinned mesh, rigid parts 100 % to one bone; max 4 influences; no shape keys/constraints/drivers exported.
- Rest pose: standing on four legs, turret and gun facing forward, gun level, feet on z = 0, facing **-Y** in
  Blender. Origin and `Root` at the ground under the body centre.
- Also write `rig.json`: every bone's head and tail in metres (Blender axes), barrel length.

## Actions (in place, 30 fps; loops seamless)
- `Idle` 4 s loop: servo breathing, small weight shifts between legs, the turret makes a slow scan left/right.
- `Walk` one cycle at **1.3 m/s**: a careful diagonal-pair gait (like a big cat or goat), body level so the gun
  stays steady. `Run` one cycle at **3.2 m/s**: a bounding trot, body still fairly level. Feet plant without sliding.
- `Shoot` 0.7 s: the needle rifle fires with a sharp recoil of `GunPitch` back along the barrel, coil rings flash
  (emissive pulse not needed, just the motion), the magazine cassette clicks, back to the Idle pose.
- `Aim` 1 s loop: body settles low and braced, legs spread, the gun steady.
- `Attack` 0.8 s: a kick/stab with a front leg (it fights close only in an emergency). `Hit` 0.4 s flinch.
- `Death` ~1.8 s: legs splay and give out, the body drops and tips onto its side, turret droops, held on the last
  frame, nothing below the ground.

## Extra previews
- `preview_anim.gif` (three-quarter view, 800x600, every action labelled), `preview_scale.png` next to the 1.8 m
  human silhouette, `preview_turret.png` with the turret turned 90 and 180 degrees and the gun tilted up 30.
- Re-import the GLB in a fresh Blender, render the previews from it, and list bones, actions and stride per cycle
  in README.md.
