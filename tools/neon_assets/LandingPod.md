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

# LandingPod (budget 45k tris, 2048 textures + emissive, at most 3 materials). DETAIL IS THE PRIORITY.
Game use: a **small one-person landing pod** (an escape/drop capsule) that falls from orbit, fires its thrusters to
brake, smashes down into the ground and opens so the person inside steps out. The opening scene of the game shows it up
close in a short cinematic, so it must look superb from every side and in close-up. It is a **generic** pod: later the
game reuses it for cargo drops, raiders and other landings, so no faction marks. After landing it is a "damaged pod":
scorched and dented, which colonists take apart for steel, components and copper. Sneed's own original design: do not
copy any game's or film's pod.

## Shape (real metres)
- About **1.8 m across and 2.7 m tall**, roughly 900 kg: a stubby armoured capsule, wider at the bottom, tapering to a
  rounded top. Fits one standing or seated adult (check with the 1.8 m human: their head clears the inside roof).
- **Ablative heat shield** under the base: a shallow dome of dark ceramic tiles, charred black and cracked at the rim,
  with streaks of soot and heat colouring (blue-straw-brown) running up the sides.
- **Four main retro thrusters** low on the body at 90 degrees apart (N/E/S/W), each a bell nozzle on a gimbal mount
  angled down and out, heat-blued inside with a glowing throat; plus **small manoeuvring thruster quads** (RCS) at four
  points round the upper shoulder, and a ring of spent solid-rocket **braking motor ports** around the shield rim.
- **Four short landing legs** folded flush against the lower body (strut, shock absorber piston, round foot pad) that
  swing down and out before touchdown.
- **One big hatch** on the front (-Y), about 0.9 m wide and 1.7 m tall, with a thick armoured edge seal, explosive-bolt
  hinge line along its **bottom edge**: it falls open outwards and down to become a short **ramp** onto the ground. A
  small porthole window in it (dark glass), grab handles, warning stripes round the edge, a manual release T-handle.
- **Interior** (seen when the hatch is open, must be detailed): a padded crash couch / standing harness with straps and
  buckles, a small control panel with a few dim screens and switches, cable bundles, padded walls, an emergency kit
  locker, a red interior light. Floor at about 0.25 m above the ground when landed.
- Outside greebles: armour panels with rivets and recessed seams, a parachute/drogue canister on top (lid blown off,
  empty), a short antenna, grab rungs, vents, stencilled generic codes (no readable words), a beacon light on top.
## Materials and wear
Off-white / pale grey armour paint over dark steel, **heavily worn by re-entry**: scorched and soot-streaked from the
bottom up, paint blistered and peeled near the shield, chipped edges showing bare metal, a few dents and one torn panel,
dust and dirt. Dark gunmetal thrusters with heat-blued bells. Emissive (separate or in one emissive map): thruster
throats (orange-white), the beacon (amber), interior screens and the red interior light.
## Parts and pivots (separate named mesh objects, the rest joined into `Body`)
- `Hatch` (pivot on its bottom hinge line; at rest closed, flush with the hull).
- `LegN`, `LegE`, `LegS`, `LegW` (each pivot at its top hinge on the body; at rest folded up flush).
- `ThrusterN`, `ThrusterE`, `ThrusterS`, `ThrusterW` (each nozzle bell, pivot at its gimbal).
- Empties: `ExhaustN`, `ExhaustE`, `ExhaustS`, `ExhaustW` at each nozzle mouth pointing out of it (where the game puts
  the flame), `RcsN/E/S/W` at the four RCS quads, `Beacon`, `Seat` (the standing/seated person's feet point inside),
  `Exit` (on the ground at the end of the open ramp, where the person steps off).
Axis: building convention: base centred on the origin, the bottom of the heat shield at z = 0 **with the legs folded**,
the hatch facing -Y. (When the legs are down their foot pads reach about 0.15 m below z = 0; the game sinks the pod
into the crater.)

## Animation (this asset must move)
- `LegsDeploy`: the four legs swing down and out to landing position in 0.8 s (ease out, a small bounce at the end),
  holding the last frame. `LegsStow` the reverse.
- `HatchOpen`: 1.6 s: a short jolt (explosive bolts, the hatch kicks out 2 cm), then it falls open outwards about 100
  degrees on its bottom hinge so it lies as a ramp sloping to the ground, with a small bounce; holds the last frame.
- `ThrustGimbal`: a seamless 1 s loop: each thruster bell wobbles a few degrees on its gimbal, slightly out of step
  (steering while braking).
- `Touchdown`: 0.5 s: the legs' shock pistons compress and spring back (legs held deployed), the hatch rattles slightly.
- Put each action in the GLB as its own glTF animation (Blender actions pushed to NLA tracks, exported by the glTF
  exporter), named exactly as above, 24 fps, linear interpolation for loops so they loop seamlessly.
- Every moving part named in the brief must be its own mesh object with its origin at the real pivot, and the actions
  must move only those parts (never the main body).
- Render `preview_anim.gif`: three-quarter view, 800x600, 48-72 frames covering LegsDeploy, Touchdown, HatchOpen one
  after another, looping, so each motion is clearly visible. Check it plays.
- Extra previews: `preview_open.png` (hatch open, legs down, looking into the lit interior from the front) and
  `preview_bottom.png` (from below: the heat shield and thrusters).
- List the actions, their frame ranges, lengths and the frame rate in README.md.
