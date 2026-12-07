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

# Vehicle_Motorcycle (budget 80k tris, 2048 textures + emissive, at most 3 materials). DETAIL IS THE PRIORITY.
Game use: the **motorcycle**, a one-rider frontier **dual-sport / dirt bike** a colonist **rides** across the map:
sits astride it, steers with the handlebar, the front fork turns, both wheels spin, both suspensions work over bumps,
the whole bike **leans into turns**, and a **kickstand** swings down when it is parked. It can be crashed and thrown
over. A machine, not a living thing. ORIGINAL design (no real brand, badge, logo or copied model). Think a rugged
**colony-built 450 cc single-cylinder trail bike** assembled from industrial and salvaged parts: tall, light,
practical, beaten up.

## Size and shape (real metres; an adult rider must FIT, check with the 1.8 m human)
- About **2.20 m long, 0.85 m wide at the bars, 1.25 m tall** to the bar tops; seat top **0.92 m** above the ground;
  ground clearance 0.30 m; wheelbase 1.48 m; 135 kg.
- A visible steel **perimeter/cradle frame** and aluminium **swing-arm**, an air-cooled **single-cylinder engine** with
  real fins, a chain final drive with **sprockets and a modelled chain**, a high **exhaust pipe** with a heat shield and
  a silencer on the right, a **fuel tank** with a screw cap and knee dents, a long thin **saddle for ONE rider**, plastic
  **side panels**, a high front **mudguard** and a rear mudguard with a red tail lamp, a round **headlight** in a small
  plate, a tiny instrument dial (emissive), hand guards, mirrors, clutch and brake levers, a twist throttle, footpegs
  with teeth, a gear lever and rear brake pedal, a **rear rack** with a small strapped canvas bag and a jerry bottle,
  a short whip antenna with a scrap of cloth.
- **Front telescopic fork** (two stanchions with fork gaiters/boots) and a **rear mono-shock** with a modelled coil
  spring. **Knobbly off-road tyres** (front 0.70 m diameter, rear 0.68 m, front 0.09 m wide, rear 0.12 m) with real
  modelled tread blocks; **spoked wheels** (spokes modelled, not textured), disc brakes with calipers front and rear.
## Materials and wear
- Faded **rust-orange and off-white** plastics with scratches, chips, sun bleaching, a cracked side panel held with a
  riveted patch and zip ties; black powder-coated frame worn to bare steel where boots rub; dull aluminium swing-arm;
  black rubber (dusty, grey in the treads, mud packed in); a torn seat patched with tape; rust on bolts, chain and the
  exhaust (blued and heat-stained near the head); mud splashes heavy on the lower half and under the guards; oil weep
  on the engine. Small generic hazard stencils only, no text/logos/numbers.
- Emissive: headlight, instrument dial, red tail lamp. No baked lighting/AO in the colour.
## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Body` (frame, engine, tank, seat, panels, rear guard, rack, exhaust, everything fixed, joined).
- `Fork` (the whole steering assembly: triple clamps, handlebar, levers, mirrors, dial, headlight, front guard, fork
  tubes; yaw about the real **tilted steering head axis** (rake about 27 degrees); pivot on that axis at the steering
  head). The game turns it +-35 degrees.
- `ForkLower` (child of `Fork`: the lower fork legs and calipers that slide up the stanchions; pivot at the axle;
  the game slides it along the fork axis for compression).
- `WheelF` (child of `ForkLower`: tyre, rim, spokes, disc; origin at the axle centre, spin axis = Blender X).
- `SwingArm` (the swing-arm with chain guard; pivot on the swing-arm pivot bolt, rotation about Blender X).
- `WheelB` (child of `SwingArm`: tyre, rim, spokes, sprocket, disc; origin at the axle centre, spin axis = Blender X).
- `Shock` (the rear mono-shock; optional; origin at its top mount).
- `Kickstand` (left side stand; pivot at its frame bolt; at rest it is folded UP (0 degrees); the game swings it down
  about 95 degrees to park).
- Empties (named exactly): `SEAT` (rider's pelvis on the saddle), `FOOT_L`, `FOOT_R` (on the footpegs), `HAND_L`,
  `HAND_R` (on the grips; children of `Fork`), `LIGHT` (headlight, pointing forward), `EXHAUST` (the silencer's end),
  `GROUND_LEAN` (on the ground midway between the tyre contact points: the axis the bike leans about).
## Animation (glTF actions, 30 fps, for checking and the preview only; the game drives the parts itself)
- `Idle` 2 s loop (small engine shake of Body only), `Drive` 1 s loop (wheels a whole number of turns, chain implied),
  `Steer` 2 s (fork left 30, right 30, centre), `Suspension` 2 s (fork and swing-arm compress and rebound),
  `Park` 1.5 s (kickstand swings down).
## Axis
Vehicle: centred on the origin, tyre bottoms at z = 0, **the front facing -Y** in Blender, rider facing -Y, standing
upright (not resting on the stand) at rest. Write `rig.json`: every part's pivot and axis (with the fork axis vector),
every empty's position (metres, Blender axes), wheel radii, and the kickstand's down angle at which the bike rests on
it (with how far the bike tilts then).
## Extra previews
`preview_rider.png` with a plain grey 1.8 m human figure SEATED on it (hands on grips, feet on pegs) to prove the fit,
`preview_steer.png` (fork turned 30 degrees), `preview_parked.png` (kickstand down, bike tilted onto it),
`preview_under.png` (low side view: chain, swing-arm, shock, spokes, tread), `preview_anim.gif` (all actions, labelled).
