# Drone_Skyrider (budget 60k tris, 2048 textures + emissive, at most 2 materials). DETAIL IS THE PRIORITY.
Game use: the **skyrider**, a heavy one-seat **riding drone**: a colonist **sits astride it like a hoverbike** and
flies it (take-off, hover, cruise, banking turns, landing), firing a **turret mounted under its nose**. When nobody
rides it, it sits on its skids. An ORIGINAL design (do not copy any existing game's vehicle). A machine, not a living
thing. Think a rugged military **quad ducted-fan hover-drone with a saddle**, built by frontier colonists from
industrial and salvaged spacer parts.

## Size and shape (real metres; check against the 1.8 m human all the time: a seated adult must FIT)
- About **2.8 m long, 2.4 m wide** across the fan ducts, **1.15 m tall** to the top of the saddle on its skids; 320 kg.
- A long armoured central spine/body (like a heavy motorbike's tank and frame) with **a padded saddle for ONE adult**
  (seat top about **0.95 m above the ground** at rest, seat ~0.55 m long), **two footpegs/foot plates** either side
  below the seat, **handlebar grips** on a short raised yoke in front of the rider with a small slanted instrument
  screen (emissive) and a low smoked windscreen.
- **Four ducted fans** on short armoured outrigger arms at the corners (duct inner diameter ~0.75 m, thick ring with
  bolted lip, stator vanes, a 5-blade fan with a hub cap inside each); the ducts can **tilt** fore/aft ~25 degrees.
- **Front chin turret** under the nose: a compact armoured ball/box mount carrying **twin short machine-gun barrels**
  with perforated shrouds, an ammunition feed chute curving back into the body, a small optic. It turns 120 degrees
  each way and tilts -20 to +15.
- Two landing **skids** underneath (tubular, with rubber pads), battery/turbine pack behind the seat with cooling fins
  and a cargo rack, nav lights (red left, green right, white tail strobe), headlight in the nose, antenna whip.
## Materials and wear
- Faded military olive and sand two-tone over gunmetal frame, black rubber and worn leather-look saddle with cracked
  edges, carbon fan blades with nicked tips, bare steel where boots scuff the footpegs, mud and red dust under the
  ducts, oil streaks, chipped paint, small generic stencils and hazard stripes on the duct lips (no text/logos).
- Emissive: instrument screen, nav lights, headlight, optic. No baked lighting/AO.
## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Body` (everything fixed, joined), `DuctFL`, `DuctFR`, `DuctBL`, `DuctBR` (each fan duct ring + vanes; pivot on its
  tilt axis where it meets the arm, tilt axis = Blender X), `FanFL`, `FanFR`, `FanBL`, `FanBR` (the spinning fan
  inside each duct; origin at the hub, spin axis = the duct's axis, Blender Z at rest), `Turret` (yaw, pivot on its
  vertical axis), `Gun` (pitch, pivot on its trunnion axis, the barrels along -Y), parented Turret -> Gun.
- Empties (sockets, named exactly): `SEAT` (where the rider's pelvis/hips sit, on the saddle), `FOOT_L`, `FOOT_R`
  (on the foot plates), `HAND_L`, `HAND_R` (on the grips), `MUZZLE_L`, `MUZZLE_R` (barrel tips, pointing along the
  barrels), `LIGHT` (headlight). Fans parented to their ducts.
- glTF actions (30 fps) for checking and preview only: `Idle` 2 s loop (fans spinning a whole number of turns,
  gentle hover bob), `TakeOff` 2 s, `Bank` 2 s (ducts tilt forward 25 degrees), `TurretSweep` 3 s loop.
## Axis
Vehicle: footprint centred on the origin, skids' bottom at z = 0, **the nose facing -Y** in Blender, rider facing
-Y. Write `rig.json`: every part's pivot and every empty's position (metres, Blender axes).
## Extra previews
`preview_rider.png` with a plain grey 1.8 m human figure SEATED on it in riding pose (hands on grips, feet on plates)
to prove the fit, `preview_hover.png` hovering 1.5 m up with fans as blurred discs, `preview_turret.png` with the
turret turned and tilted.
