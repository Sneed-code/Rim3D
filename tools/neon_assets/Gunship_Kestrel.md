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

# Gunship_Kestrel (budget 150k tris, 4096 textures + emissive, at most 3 materials). DETAIL IS THE PRIORITY.
Game use: the **kestrel gunship**, a two-seat armoured VTOL attack aircraft. It takes off vertically from a pad, tilts
its two **ring-ducted fans** forward to cruise, banks into gun runs and orbits over a fight, firing a **chin cannon** and
**rocket pods**, then comes back and lands on its gear. An ORIGINAL design (no logo, no name of any existing game's
craft), with this look: a **sleek, slim, predatory fuselage with a long pointed nose**, and on short stub wings either
side **two large circular ring nacelles (ducted fans in thick armoured rings)**, the rings being the signature shape,
plus a slim **tail boom** ending in canted twin fins. Aggressive, sharp-edged, attack-helicopter-like proportions.

## Size (real metres; check with the 1.8 m human; it must look real-scale: hatches, steps and canopy fit people)
- **13.5 m long** nose to tail, **11.5 m wide** across the outer edges of the rings, **3.9 m tall** on its gear.
- Ring nacelles: **outer diameter 3.6 m**, ring wall 0.35 m thick, 1.1 m deep (chord), centred about 4.0 m out from
  the centre line on stub wings; each holds a **7-blade fan** with a big hub spinner and fixed stator vanes behind.
- **Tandem two-seat cockpit** (gunner front, pilot behind, raised) under a stepped faceted canopy (tinted glass,
  armoured frame), boarding step and grab handle under the canopy, a sensor/targeting ball under the nose.
- **Chin cannon**: a 30 mm three-barrel rotary cannon in a turret under the nose (turns 110 degrees each way, tilts
  -60 to +10), ammo chute back into the belly.
- Under each stub wing between body and ring: a **rocket pod** (19 tubes, visible rocket tips) and a pylon.
- Two turbine engine housings along the upper fuselage behind the cockpit with intakes and hot exhausts (heat-stained);
  tail boom with antennae, a tail strobe, canted twin fins with rudders, a small ventral fin.
- **Retractable tricycle landing gear**: nose gear and two main gears with wheels, struts, oleos, doors.
- Panel lines, rivets, access hatches, maintenance stencils (generic, no text), formation light strips.
## Materials and wear
Military dark slate grey with a lighter belly and **faded hazard-red accent bands** on the rings and fins (generic
marks, no logos or text), gunmetal intakes, heat-blued exhausts, black anti-glare panel before the canopy, chipped
leading edges, oil streaks behind access panels, exhaust soot on the boom, red dust on the gear and belly, sun-faded top.
Emissive: nav lights (red left, green right, white tail), formation strips, cockpit instruments faintly, the sensor
ball lens, a faint blue engine glow deep in each turbine exhaust.
## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Body` (all fixed parts joined: fuselage, wings, pods, fins, canopy).
- `NacelleL`, `NacelleR`: each whole ring (ring, stators, the pylon end), pivot ON its tilt axis (Blender X, through
  the stub wing tip). Rest pose = rings horizontal like hover (fan axes vertical, Blender Z). They tilt forward up to
  85 degrees for cruise.
- `FanL`, `FanR`: each fan + spinner, parented to its nacelle, origin at the hub, spin axis = the nacelle's axis.
- `GearNose`, `GearL`, `GearR` (each strut + wheel + its doors, pivot on its retraction hinge; rest = extended).
- `ChinTurret` (yaw, pivot on its vertical axis) -> `ChinGun` (pitch, pivot on the trunnion, barrels along -Y) ->
  `Barrels` (spin, origin on the barrel axis).
- Empties named exactly: `MUZZLE` (cannon tip, along the barrels), `ROCKET_L`, `ROCKET_R` (pod fronts, pointing
  forward), `EXHAUST_L`, `EXHAUST_R` (turbine exhausts), `FAN_L`, `FAN_R` (fan centres, for the down-wash),
  `SEAT_GUNNER`, `SEAT_PILOT` (pelvis of each seat).
## Animation (named glTF actions on the parts, 30 fps; for checking and the preview; the game drives the parts itself)
- `Idle` 2 s loop: fans spinning a whole number of turns.
- `TakeOff` 3 s: fans spin, gear retracts at the end.
- `Transition` 3 s: nacelles tilt from 0 (hover) to 85 degrees (cruise).
- `Land` 3 s: nacelles back to 0, gear extends.
- `Fire` 1 s: chin turret swings and the barrels spin.
## Axis
Vehicle: centred on the origin, wheels' bottom at z = 0, **the nose facing -Y** in Blender. Write `rig.json`: every
part's pivot and every empty's position (metres, Blender axes) and the tilt/hinge axes.
## Extra previews
`preview_anim.gif` (800x600, three-quarter view, every action labelled), `preview_flight.png` (gear up, nacelles at 85
degrees, banking 20 degrees, fans blurred), `preview_scale.png` with two 1.8 m human silhouettes by the boarding step.
