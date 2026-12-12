# Vehicle_Buggy (budget 140k tris, 2048 textures, at most 3 materials + emissive). REALISM IS THE PRIORITY.
Game use: the **buggy**, a fast open **two-seat off-road buggy / side-by-side quad** a colonist **drives** across the
map (driver plus one passenger who can shoot from the seat). This REPLACES the game's current buggy model, so it must
beat it on detail and on how believable it moves: the steering wheel turns, the front wheels steer on real kingpins,
all four wheels spin, **long-travel independent suspension visibly compresses and rebounds over every bump** (A-arms
swing, coil-overs shorten, wheels move up and down), and it can roll over, crash and be **blown apart**. ORIGINAL
design (no real brand, logo or copied model): a **colony-built tube-frame desert raider** welded from steel pipe and
salvaged panels, rear-mid engine, loud, beaten up. A machine, not a living thing.

## Size and shape (real metres; two seated adults must FIT, check with 1.8 m humans)
- About **3.40 m long, 1.90 m wide, 1.65 m tall** to the roll-cage top; seat cushions 0.55 m above the ground; ground
  clearance 0.35 m; **wheelbase 2.30 m**, track 1.62 m; 650 kg.
- A welded **tubular roll cage** (real round tubes, weld beads at every joint, gussets), a short nose with a **bull bar**
  and winch, a small sheet-metal bonnet with louvres, **two bucket seats** with 4-point harnesses, a **steering wheel**
  on a column with a small dash (emissive gauges, toggles), gear stick, handbrake, pedals, floor pans with grip holes,
  an **engine open to view behind the seats** (cylinders, air filter, belts, radiator and fan), twin **exhausts**, spare
  tyre on the rear deck, two jerry cans, a **light bar** of four lamps on the cage roof, round headlights, red tail
  lamps, side nets, a whip antenna with a flag, mud flaps, a grab bar and gun rest in front of the passenger.
- **Four big knobbly off-road tyres** (0.78 m diameter, 0.28 m wide) with deep real tread blocks modelled; beadlock
  rims with bolts; **brake discs and calipers** behind the rims (calipers stay with the hub, discs spin).
- **Front: double A-arm** suspension (upper and lower arm per side, ball joints, hub carrier/knuckle, tie rod to a
  steering rack). **Rear: trailing arms** with a lower link. **Coil-over shocks** at every corner, springs modelled,
  each shock built from two parts (body and shaft) so it can really shorten.

## Materials and wear
- Faded **matte sand-yellow** cage paint chipped to bare and rusty steel, salvaged panels (one olive, one grey primer),
  torn seats patched with tape, dusty rubber with mud packed in the treads, oily engine, rust on bolts, heat-blued
  exhausts, heavy mud and red dust on the lower half, a cracked lamp lens. Small generic hazard stencils only, no
  text/logos/numbers. No baked lighting/AO in the colour.
- Emissive: headlights, light bar, dash gauges, tail and brake lamps.
- ALSO deliver a burnt/destroyed variant of the main BaseColor and ORM (`T_Vehicle_Buggy_BaseColor_Burnt.png`,
  `T_Vehicle_Buggy_ORM_Burnt.png`): blackened, blistered paint, soot, melted seat foam, same UVs, for the wreck.

## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Body` (cage, seats, engine, everything fixed, joined).
- `SteeringWheel` (rotates about the column axis; pivot on that axis at the wheel centre; 2.5 turns lock to lock is
  shown as +-450 degrees in rig.json).
- Per corner, X in FL, FR, BL, BR: `ArmUpperX` and `ArmLowerX` for the front (pivot on each arm's inner hinge axis to
  the frame, axis along the hinge), `ArmTrailX` for the rear (pivot on its front hinge); `HubX` (knuckle/hub carrier with
  the caliper; front ones steer, pivot on the kingpin axis at the wheel centre height; child of the lower arm is NOT
  required, the game will place it); `WheelX` (tyre + rim + disc; origin at the axle centre, spin axis = Blender X);
  `ShockBodyX` (pivot at its top mount, points at the bottom mount) and `ShockShaftX` (pivot at its bottom mount,
  points at the top mount); `TieRodFL`, `TieRodFR` (pivot at the rack end).
- `Fan` (radiator fan; spins about its own axis).
- Breakable pieces for destruction (separate objects, origin at their centre of mass): `PanelBonnet`, `PanelSideL`,
  `PanelSideR`, `LightBar`, `SpareTyre`, `JerryCan1`, `JerryCan2`, `BullBar`.
- Empties (named exactly): `SEAT` (driver's pelvis, left seat), `SEAT2` (passenger's pelvis, right seat), `FOOT_L`,
  `FOOT_R` (driver's feet on the pedals), `HAND_L`, `HAND_R` (on the steering wheel rim at ten-to-two; children of
  `SteeringWheel`), `FOOT2_L`, `FOOT2_R`, `HAND2_L`, `HAND2_R` (passenger's feet and grab bar), `LIGHT_L`, `LIGHT_R`,
  `LIGHT_BAR`, `EXHAUST_L`, `EXHAUST_R`, `FUEL` (tank cap, fire start), `ENGINE` (engine centre, smoke/fire), and for each
  corner `CONTACT_X` (tyre contact point at rest).

## Suspension numbers (write them in rig.json)
- Travel: front 0.30 m, rear 0.35 m (wheel centre moves up 0.6 of that and down 0.4 from rest); for each corner give
  the arm angles and shock lengths at full bump, rest and full droop, so the game can drive any wheel height by
  interpolating. Steering: max 32 degrees at the wheels.

## Animation (glTF actions, 30 fps; for checking and the preview; the game drives the parts itself)
- `Idle` 2 s loop (engine shake, fan spinning, body rocks 1 cm on the springs), `Drive` 1 s loop (wheels a whole
  number of turns), `Steer` 2 s (steering wheel and front wheels left, right, centre, tie rods following),
  `Suspension` 2 s (each corner in turn compresses to full bump and droops to full droop: arms swing, shocks shorten
  and lengthen, wheels stay on their hubs), `Bump` 1.5 s (front wheels hit a 30 cm bump then the rear, the body pitching),
  `Wreck` 2 s (panels, light bar, spare tyre and cans fly off, one front wheel folds under).

## Axis
Vehicle: centred on the origin, tyre bottoms at z = 0 at rest, **the front facing -Y** in Blender, driver facing -Y.
Write `rig.json`: every part's pivot, axis and limits, every empty's position (metres, Blender axes), wheel radii,
suspension tables.

## Extra previews
`preview_rider.png` with two plain grey 1.8 m human figures SEATED in it (driver hands on the wheel), `preview_steer.png`
(front wheels turned 30 degrees, from above-front), `preview_under.png` (low view: A-arms, shocks, tread),
`preview_suspension.png` (one front corner at full bump and full droop side by side), `preview_wreck.png` (Wreck pose
with burnt textures), `preview_anim.gif` (all actions, labelled).
