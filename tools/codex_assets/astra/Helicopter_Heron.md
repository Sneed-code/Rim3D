# Helicopter_Heron (budget 160k tris, 2048 textures, at most 3 materials + emissive). REALISM IS THE PRIORITY.
Game use: the **Heron**, a medium **utility / transport helicopter** that colonists fly around the map and use to carry
people: 2 pilots up front, **6 passengers** on bench seats in an open cabin, and a **door gunner** on a swing-arm machine
gun mount in the left cabin door. It takes off, flies, lands on wheels, and it can be **shot down and broken up**.
ORIGINAL design (no real aircraft, brand, logo or copied model; take the feel of a rugged 1960s-2020s military utility
helicopter re-built by frontier colonists in 6650). A machine, not a living thing.

## Size and shape (real metres, check with 1.8 m humans)
- Fuselage about **13.0 m long** nose to tail rotor, **2.6 m wide** at the cabin, **3.9 m tall** to the rotor head;
  **main rotor 14.6 m diameter, 4 blades**, mast 3.6 m above the ground; **tail rotor 2.6 m, 2 or 4 blades** on the left
  of the fin; cabin floor 0.75 m above the ground; cabin inside 2.4 m long x 2.2 m wide x 1.5 m tall; 5200 kg.
- Glazed cockpit (real framed panels, cracked in one pane), two pilot seats, cyclic/collective sticks and pedals, an
  instrument panel (emissive gauges/screens), overhead switches; open cabin with two **sliding side doors** (on real
  rails), **6 canvas jump seats** (3 per side facing in, or 2 benches) with harnesses, grab handles, a stretcher hook;
  twin turboshaft engine nacelles on the roof with intakes, exhausts (heat-stained) and access panels; a tail boom with
  a fin and horizontal stabilisers; antennas, a winch over the right door, searchlight under the nose, anti-collision
  beacons, navigation lights (red left, green right), a step under each door; armoured cockpit side panels.
- **Retractable tricycle landing gear**: two main wheels on struts that fold up into side sponsons, a nose wheel that
  folds forward into a bay with doors.
- **Door gunner mount** in the left door: a pintle on a swing arm, carrying an original belt-fed medium machine gun with
  ammo can and brass catcher; it yaws about the pintle and pitches about the trunnion.

## Materials and wear
- Faded matte **olive drab / dark green-grey** paint, chipped to primer and bare aluminium at edges, door rails and the
  steps; oil and exhaust soot streaks down the tail boom; rivet lines everywhere (normal map); worn non-slip floor;
  sun-bleached canvas seats; scratched perspex; patched bullet holes with riveted plates; small generic hazard stencils
  only, no text, logos or numbers.
- Emissive: instrument panel, nav lights, anti-collision beacons, searchlight, cabin dome light.
- ALSO deliver a burnt/destroyed variant of the main BaseColor and ORM (`T_Helicopter_Heron_BaseColor_Burnt.png`,
  `T_Helicopter_Heron_ORM_Burnt.png`): blackened, blistered paint, soot, bare scorched metal, same UVs, for the wreck.

## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Body` (fuselage, cockpit, cabin, fixed interior, joined).
- `TailBoom` (the boom from just behind the cabin, with fin and stabilisers; pivot at its root joint) so the game can
  snap it off when the helicopter is wrecked; `TailRotorHub` is its child.
- `MainRotor` (hub + mast top; spins about the mast axis = Blender Z; pivot on the mast axis at the hub),
  `Blade1`..`Blade4` (children of `MainRotor`, pivot at each blade root, so they can flap/droop and break off);
  `MainRotorBlur` (a separate thin transparent disc for high spin, hidden at rest; its own material with alpha).
- `TailRotorHub` (spins about its own horizontal axis, Blender X; pivot at the hub), blades part of it.
- `DoorL`, `DoorR` (sliding doors; origin at the closed position, they slide along -Y/back along the rail 1.3 m).
- `GearNose`, `GearL`, `GearR` (strut + wheel; pivot at each strut's hinge, they fold up into their bays),
  `GearDoorNose` (bay door, pivot on its hinge).
- `GunMount` (swing arm + pintle, yaws; pivot on the pintle axis), `Gun` (child of `GunMount`, pitches about the
  trunnion; pivot at the trunnion).
- `Searchlight` (yaws/pitches; pivot at its gimbal).
- Empties (named exactly): `SEAT_P` (pilot's pelvis, right front seat), `SEAT_CP` (co-pilot, left front), `SEAT_1`..
  `SEAT_6` (passengers' pelvises), `SEAT_G` (door gunner's pelvis, behind the gun), `HAND_L`, `HAND_R` (pilot's hands on
  the collective and cyclic), `GUN_HAND_L`, `GUN_HAND_R` (gunner's hands on the spade grips; children of `Gun`),
  `MUZZLE` (gun muzzle, pointing along the barrel; child of `Gun`), `EJECT` (brass catcher), `EXHAUST_L`, `EXHAUST_R`,
  `LIGHT_SEARCH` (child of `Searchlight`), `DOOR_L`, `DOOR_R` (where people step in/out on the ground), `ROTOR_TIP`
  (one blade tip at rest), `SMOKE_1`, `SMOKE_2` (engine nacelle, for damage smoke/fire).

## Animation (glTF actions, 30 fps; for checking and the preview; the game drives the parts itself)
- `RotorSpin` 1 s loop (main rotor exactly 5 turns, tail rotor exactly 25 turns, seamless),
- `StartUp` 6 s (rotor from still to full speed, blades droop at rest then lift level),
- `GearUp` 2.5 s (nose door opens, all three struts fold up into bays, door shuts) and `GearDown` (reverse),
- `DoorsOpen` 1.5 s (both doors slide back) and `DoorsClose`,
- `GunTraverse` 3 s (gun mount yaws -60..+60 degrees, gun pitches -45..+15 degrees),
- `Crash` 3 s (tail boom snaps 25 degrees down and twists, blades bend down and two fly off along their swing).

## Axis
Vehicle: centred on the cabin, wheels' bottoms at z = 0 (gear down), **the nose facing -Y** in Blender. Write
`rig.json`: every part's pivot, axis and travel limits, every empty's position (metres, Blender axes), rotor radii,
gear fold angles, door slide vector.

## Extra previews
`preview_riders.png` with plain grey 1.8 m human figures seated in both pilot seats, all 6 cabin seats and the door
gunner behind the gun (proves the fit), `preview_cabin.png` (looking in through the open left door), `preview_gear.png`
(gear up vs down, side by side), `preview_wreck.png` (Crash pose with the burnt textures), `preview_anim.gif` (start-up,
gear up, doors, gun traverse, labelled).
