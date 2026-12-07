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

# Vehicle_Technical (budget 150k tris, 4096 textures + emissive, at most 3 materials). DETAIL IS THE PRIORITY.
Game use: the **technical**, a battered **4x4 pickup truck with a heavy machine gun on a ring mount in the bed**.
One colonist drives it and works the gun from the cab (the game aims the turret where the driver aims): steering
wheel and front wheels turn, all four wheels spin, the suspension works, the **gun turret traverses 360 degrees and
the barrel elevates**, the barrel recoils when firing. It can roll over and burns when shot to pieces. A machine, not
a living thing. ORIGINAL design (no real brand, badge, grille shape of a real maker, logo or copied model). Think a
**frontier colony light utility truck** up-armoured with welded scrap plate.

## Size and shape (real metres; seated adults must FIT, check with 1.8 m humans)
- About **5.10 m long, 2.00 m wide, 2.70 m tall** to the top of the gun shield; cab roof 1.90 m; ground clearance
  0.30 m; wheelbase 3.00 m; 2400 kg.
- A two-door **cab** with a split windscreen (glass with grime and one crack, alpha or glass material), a welded **bull
  bar** with a winch, slatted scrap-steel **armour plates** bolted over the doors and grille, a roof rack with a light
  bar, a snorkel air intake, side mirrors, step rails, a **cargo bed** with drop side panels, ammo crates, a spare tyre,
  sandbags along the bed sides, jerry cans, a tarp roll.
- In the bed: a **pintle/ring mount** on a raised pedestal with a **heavy machine gun** (12.7 mm class, original design:
  ribbed barrel with a perforated jacket and a conical flash hider, box receiver, spade grips, a hanging ammo box with
  a belt feeding in) behind a **curved gun shield** of welded plate with a viewing slot.
- **Four big off-road tyres** (0.85 m diameter, 0.27 m wide) with deep real tread blocks modelled; steel rims; solid
  front axle with leaf springs and shocks visible underneath; a differential, a drive shaft, exhaust along the side.
## Materials and wear
- Faded **desert tan** paint over old **dark green**, chipped and scratched to primer and rusty steel, mismatched scrap
  plates (bare welded steel, rust streaks, bullet dents), cracked rubber, dusty glass, heavy red mud on the lower half,
  oil and fuel stains, scorched gun barrel tip, worn black gun metal with brass on the belt. Small generic hazard
  stencils only, no text/logos/numbers.
- Emissive: headlights, light bar, dash lights, tail lamps. No baked lighting/AO in the colour.
## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Body` (cab, bed, armour, chassis, everything fixed, joined).
- `SteeringWheel` (rotates about the steering column axis; pivot on that axis at the wheel centre).
- `SteerFL`, `SteerFR` (front hub knuckles; pivot on the kingpin axis; the game turns them +-32 degrees).
- `WheelFL`, `WheelFR`, `WheelBL`, `WheelBR` (tyre + rim; origin at the axle centre, spin axis = Blender X). Front wheels
  parented to their `SteerF*`.
- `Turret` (ring mount top, pedestal head, gun shield, cradle; yaws about Blender Z; pivot at the ring centre).
- `Gun` (child of `Turret`: receiver, grips, ammo box, barrel; pitches about Blender X; pivot at the trunnion;
  elevation -10 to +60 degrees).
- `Barrel` (child of `Gun`: the barrel and flash hider; slides back along the bore for recoil; origin at its breech end).
- Empties (named exactly): `SEAT` (driver's pelvis, left seat), `SEAT2` (passenger, right seat), `HAND_L`, `HAND_R` (on
  the steering wheel; children of `SteeringWheel`), `MUZZLE` (child of `Barrel`, at the flash hider tip; at rest the bore
  points forward, -Y), `LIGHT_L`, `LIGHT_R`,
  `EXHAUST`, `GUNNER` (where a standing gunner's feet would go in the bed, for later).
## Animation (glTF actions, 30 fps, for checking and the preview only; the game drives the parts itself)
- `Idle` 2 s loop (engine shake), `Drive` 1 s loop (wheels a whole number of turns), `Steer` 2 s, `TurretSweep` 4 s
  (turret round 360 degrees with the gun rising to 40 and back), `Fire` 0.6 s (three barrel recoils).
## Axis
Vehicle: centred on the origin, tyre bottoms at z = 0, **the front facing -Y** in Blender, driver facing -Y, the gun
pointing forward (-Y) at rest. Write `rig.json`: every part's pivot and axis, every empty's position (metres, Blender
axes), wheel radii, turret/gun limits.
## Extra previews
`preview_rider.png` with plain grey 1.8 m human figures seated in the cab, `preview_turret.png` (turret turned 90
degrees, gun raised 30), `preview_under.png` (low side view: axles, springs, tread), `preview_anim.gif` (all actions,
labelled).
