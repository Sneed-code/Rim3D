# Mech_Militor (budget 45k tris, 2048 textures, at most 2 materials)
Game use: the **remnant trooper**, a small, light combat mech of the Remnant (the same machine faction as the
Centroid) that walks in squads and fires a short, low-powered mini-shotgun. An original design: it must look
clearly different from the Centroid (no bone-white shells, no segments, no red glow) and must NOT look like any
existing game's robot. Detail and quality are the most important things in this brief.

## Size and shape (real metres)
- About **1.2 m tall** (a little over waist height on a 1.8 m human), about 0.75 m wide, 0.6 m deep. 42 kg.
- A compact **two-legged** walker: a squat armoured torso pod (rounded wedge, like a heavy diving helmet
  crossed with a drone) on two **reverse-jointed (digitigrade) legs** with three-toed armoured feet and a small
  rear spur, hydraulic pistons on the shins and thighs, exposed cable bundles at the hips.
- A low **sensor head** set into the front of the torso: a horizontal visor slit with one large round
  **cyan-white optic** and two small ones, under an armoured brow, an antenna stub at the back.
- Right arm: a short arm ending in the **mini-shotgun** built into the forearm (a stubby wide-bore barrel with a
  heat shroud, a drum feed on the side, a muzzle brake). Left arm: a short arm with a three-finger manipulator
  claw (it also bashes with it).
- A backpack power cell with cooling fins and a little exhaust.

## Materials and wear
- Gunmetal and dark olive-grey armour plates with **hazard-orange** edge panels and a few orange stripes
  (generic stencils and unit numbers are OK, no real logos or words), black rubber joints, bare steel pistons.
  Chipped paint showing primer and bright metal on edges, scorch marks around the muzzle, oil leaks at the knees,
  red-brown jungle mud splashed up the legs and feet, dust in every seam.
- Emissive: the cyan optics and two small status LEDs. NO baked lighting, shadows or AO in BaseColor.

## Rig
- One `Armature`: `Root` (ground under the body) -> `Pelvis` -> `Torso` (a waist swivel: the game turns `Torso`
  toward its target, up to 120 degrees each way) -> `Head`, `ArmR` -> `ForearmR` -> `Gun` (the game tilts `Gun`
  from -15 to +40 degrees) -> `Muzzle` (at the barrel tip, pointing along the barrel), `ArmL` -> `ForearmL` ->
  `Claw` -> three finger bones. Legs: `ThighL/R` -> `ShinL/R` -> `AnkleL/R` -> `FootL/R` -> toes.
- ONE skinned mesh, rigid parts weighted 100 % to one bone each; only cables and rubber boots blend two bones.
  Max 4 influences, no shape keys, constraints or drivers in the export.
- Rest pose: standing, arms slightly forward, gun level and pointing forward, feet on z = 0, facing **-Y** in
  Blender. Origin and `Root` at the ground under the body.

## Actions (in place, 30 fps, seamless loops)
- `Idle` 4 s loop: servo breathing, head scans, small weight shift, a twitch of the claw.
- `Walk` one cycle at **1.5 m/s**, `Run` one cycle at **3.8 m/s** (a springy bird-like jog; feet plant without
  sliding, the torso stays fairly level so the gun can aim).
- `Shoot` 0.6 s: the shotgun fires with a hard recoil kick through the arm and torso, a pump-like drum turn,
  back to the Idle pose. `Aim` 1 s loop: gun raised and steady.
- `Attack` 0.8 s: a claw bash / head butt. `Hit` 0.4 s flinch.
- `Death` about 1.5 s: the legs fold and it topples over onto its side, held on the last frame, nothing below the
  ground.

## Extra previews
- `preview_anim.gif` (three-quarter view, 800x600, every action labelled), `preview_scale.png` next to the 1.8 m
  human silhouette, and `preview_pair.png` beside a plain 5.2 m long, 1.35 m high grey box (the Centroid's size).
- Re-import the GLB in a fresh Blender, render the previews from it, and list bones, actions and stride per cycle
  in README.md.
