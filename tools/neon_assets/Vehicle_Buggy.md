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

# Vehicle_Buggy (budget 120k tris, 2048 textures + emissive, at most 3 materials). DETAIL IS THE PRIORITY.
Game use: the **buggy**, a fast open **two-seat dune buggy / sand rail** a colonist **drives** across the map (one
driver, one passenger seat): steering wheel turns, the front wheels steer, all four wheels spin, long-travel
suspension works over bumps, it can roll over on a hard turn. A machine, not a living thing. ORIGINAL design (no real
brand, logo or copied model). Think a **colony-built tube-frame desert raider** welded from steel pipe and salvaged
panels, rear-engined, loud, beaten up.

## Size and shape (real metres; two seated adults must FIT, check with 1.8 m humans)
- About **3.40 m long, 1.90 m wide, 1.65 m tall** to the roll-cage top; seat cushions 0.55 m above the ground; ground
  clearance 0.35 m; wheelbase 2.30 m; 650 kg.
- A welded **tubular roll cage** (real round tubes with weld beads at every joint, gussets), a short nose with a
  **front bumper / bull bar**, a winch, a small sheet-metal bonnet with louvres, **two bucket seats** side by side with
  4-point harnesses, a **steering wheel** on a column with a small dash (two emissive gauges, toggle switches), a gear
  stick and handbrake, floor pans with grip holes, a **rear-mounted engine** open to view (cylinders, air filter, belts,
  radiator with a fan behind the seats), twin **exhaust pipes** out the back, a spare tyre strapped on the rear deck,
  two jerry cans, a **light bar** of four lamps on the cage roof, round headlights, red tail lamps, side nets in the
  window openings, a whip antenna with a flag, mud flaps.
- **Four big knobbly off-road tyres** (0.78 m diameter, 0.28 m wide) with deep real tread blocks modelled; beadlock
  steel rims with bolts; **double A-arm front suspension with long coil-over shocks** (springs modelled) and a rear
  **trailing-arm** suspension with coil-overs; front hub carriers that steer.
## Materials and wear
- Faded **matte sand-yellow** cage paint chipped to bare and rusty steel, a mix of salvaged panels (one olive, one
  grey primer), torn seat covers patched with tape, dusty black rubber with mud packed in the treads, oily engine,
  rust on bolts, heat-blued exhausts, heavy mud and red dust on the lower half, sun-bleached plastics, a cracked lamp
  lens. Small generic hazard stencils only, no text/logos/numbers.
- Emissive: headlights, light bar, dash gauges, tail lamps. No baked lighting/AO in the colour.
## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Body` (cage, seats, engine, everything fixed, joined).
- `SteeringWheel` (wheel and hub; rotates about the steering column axis, pivot on that axis at the wheel centre).
- `SteerFL`, `SteerFR` (each front hub carrier; pivot on the kingpin axis; the game turns them +-32 degrees).
- `WheelFL`, `WheelFR`, `WheelBL`, `WheelBR` (tyre + rim; origin at the axle centre, spin axis = Blender X). Front wheels
  parented to their `SteerF*`.
- `ShockFL`, `ShockFR`, `ShockBL`, `ShockBR` (optional coil-overs, for compressing).
- `Fan` (the radiator fan behind the seats; spins about its own axis).
- Empties (named exactly): `SEAT` (driver's pelvis, left seat), `SEAT2` (passenger's pelvis, right seat), `FOOT_L`,
  `FOOT_R` (driver's feet on the pedals), `HAND_L`, `HAND_R` (on the steering wheel rim at ten-to-two; children of
  `SteeringWheel`), `LIGHT_L`, `LIGHT_R` (headlights, pointing forward), `EXHAUST_L`, `EXHAUST_R` (pipe ends).
## Animation (glTF actions, 30 fps, for checking and the preview only; the game drives the parts itself)
- `Idle` 2 s loop (engine shake, fan spinning), `Drive` 1 s loop (wheels a whole number of turns), `Steer` 2 s
  (steering wheel and front wheels left, right, centre), `Suspension` 2 s (all four corners compress and rebound).
## Axis
Vehicle: centred on the origin, tyre bottoms at z = 0, **the front facing -Y** in Blender, driver facing -Y. Write
`rig.json`: every part's pivot and axis, every empty's position (metres, Blender axes), plus wheel radii.
## Extra previews
`preview_rider.png` with two plain grey 1.8 m human figures SEATED in it (driver hands on the wheel) to prove the fit,
`preview_steer.png` (front wheels turned 30 degrees), `preview_under.png` (low side view: suspension, A-arms, tread),
`preview_anim.gif` (all actions, labelled).
