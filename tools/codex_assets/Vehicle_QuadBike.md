# Vehicle_QuadBike (budget 70k tris, 2048 textures + emissive, at most 3 materials). DETAIL IS THE PRIORITY.
Game use: the **quad bike**, a one-seat all-terrain vehicle a colonist **rides** across the map: sits astride it,
steers with the handlebar, the front wheels turn, all four wheels spin and the suspension works over bumps. It can
**flip over** on a hard turn or a slope, throwing the rider off. A vehicle, not a living thing. ORIGINAL design (no
real brand, logo or copied model). Think a rugged **frontier utility ATV** built in the colony era from industrial and
salvaged parts: chunky, practical, beaten up.

## Size and shape (real metres; a seated adult must FIT, check with the 1.8 m human)
- About **2.05 m long, 1.20 m wide, 1.15 m tall** to the top of the handlebar; seat top **0.88 m** above the ground;
  ground clearance 0.27 m; wheelbase 1.30 m; 290 kg.
- Tubular steel **frame** visible under bodywork, plastic/composite **fenders** over all four wheels, a fuel tank
  under a padded **saddle for ONE adult** (~0.65 m long), **footrests/foot wells** either side with grip plates, a
  **handlebar** on a steering column with hand grips, brake levers, a thumb throttle, mirrors, a small instrument pod
  (emissive dial) and a headlight pair in a front grille. **Front and rear cargo racks** of welded tube (a jerry can
  strapped on the rear rack, a rolled tarp with straps on the front), a tow hitch, a skid plate, exhaust pipe with heat
  shield on one side, a radiator grille, a winch on the front bumper with a hook, a whip antenna with a small flag.
- **Four fat knobbly off-road tyres** (front 0.62 m diameter, rear 0.66 m, ~0.25 m wide) with deep real tread blocks
  modelled (not only normal map), steel rims with bolts; independent front suspension with **visible A-arms and coil-over
  shocks** (springs modelled), rear swing-arm with a shock.
## Materials and wear
- Faded **sand-tan and dusty olive** composite bodywork with scratches, chips, sun bleaching and a few cracked/repaired
  spots (zip-tie patch, riveted plate), powder-coated black frame worn to bare steel where boots rub, black rubber
  (dusty, grey in the treads, mud packed in), torn seat cover patched with tape, rust on bolts and the exhaust, mud
  splashes heavy on the lower half and under the fenders, oil drips. Small generic hazard stencils only, no text/logos.
- Emissive: headlights, instrument dial, a red rear lamp. No baked lighting/AO.
## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Body` (frame, bodywork, seat, racks, everything fixed, joined).
- `Handlebar` (bars, grips, levers, mirrors, instrument pod; yaw about the steering column axis, which may be tilted
  like a real one; pivot on that axis).
- `SteerFL`, `SteerFR` (each front wheel's hub carrier/knuckle; pivot on the kingpin axis; the game turns them +-35
  degrees with the handlebar).
- `WheelFL`, `WheelFR`, `WheelBL`, `WheelBR` (tyre + rim; origin at the axle centre, spin axis = Blender X).
  Front wheels parented to their `SteerF*`.
- `ShockFL`, `ShockFR`, `ShockB` (optional: the coil-overs, for compressing).
- Empties (named exactly): `SEAT` (rider's pelvis on the saddle), `FOOT_L`, `FOOT_R` (on the foot wells), `HAND_L`,
  `HAND_R` (on the grips), `LIGHT_L`, `LIGHT_R` (headlights, pointing forward), `EXHAUST` (the pipe's end).
- glTF actions (30 fps) for checking and preview only: `Idle` 2 s loop (engine shake), `Drive` 1 s loop (wheels a
  whole number of turns), `Steer` 2 s (handlebar and front wheels left, right, centre).
## Axis
Vehicle: centred on the origin, tyre bottoms at z = 0, **the front facing -Y** in Blender, rider facing -Y. Write
`rig.json`: every part's pivot and axis, and every empty's position (metres, Blender axes), plus wheel radii.
## Extra previews
`preview_rider.png` with a plain grey 1.8 m human figure SEATED on it (hands on grips, feet in the wells) to prove the
fit, `preview_steer.png` with the bars and front wheels turned 30 degrees, `preview_under.png` from low at the side
showing suspension, A-arms and tread.
