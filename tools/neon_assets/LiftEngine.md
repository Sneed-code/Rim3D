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

# LiftEngine (budget 120k tris, 2048 textures + emissive, at most 3 materials). DETAIL AND MOTION ARE THE PRIORITY.
Game use: the **lift engine**, the heart of a late-game **skyhull** (a slab of colony that lifts off and flies; it also
docks at an orbital platform). It bends gravity in a field round itself to lift everything built on the skyhull's deck.
3x3 cells, the most impressive machine in the colony: a dense, believable, serviceable piece of spacer-industrial
engineering with lots of moving parts. ORIGINAL design (no real or game machine copied), no text beyond small
generic stencils and hazard stripes. Worn, colonist-maintained, tropical grime.

## Size and shape
- Footprint **3 x 3 m**, ~**3.0 m tall**. A heavy octagonal **foundation deck** (0.35 m) with grated service plates,
  four corner **coolant stacks** with radiator fins and pipework, thick power cable trunks entering from two sides,
  a maintenance ladder and railing segment, a control panel with guarded switches on the front (-Y).
- Centre: a **gyroscopic field core**: a glowing spherical **core** (0.7 m) held in a cradle of clamps, surrounded by
  **three nested gimbal rings** (2.4 m, 2.0 m, 1.6 m across), each a chunky machined ring with coil windings, sensor
  pods, cable carriers and counterweights, on bearing mounts so each can rotate on its own axis (outer about Z, middle
  about X, inner about Y). Above, a **field emitter crown** on four struts: a ring of eight radial emitter vanes that
  can open (like a flower) and a central spike.
- Small life: two pistons on the clamps, warning beacons on two stacks, coolant pumps with flywheels.
- Emissive: the core (violet-blue, strong), thin glowing seams on the rings, beacon lamps (amber), panel lights.
- Materials: gunmetal and dark graphite steel, copper coil windings, worn yellow-black stripes on hazard edges,
  heat-tinted metal near the core, oil and grime on the deck, sun-faded paint.

## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Base` (deck, stacks, cables, panel, crown struts: everything fixed).
- `RingOuter` (pivot at the core centre, spins about Z), `RingMiddle` (child of RingOuter, spins about X),
  `RingInner` (child of RingMiddle, spins about Y), `Core` (pivot at its centre; pulses: scale 1.0 to 1.04).
- `Vane1` .. `Vane8` (the crown's emitter vanes; each pivot at its hinge on the crown ring, opens 35 degrees outward).
- `Clamp1` .. `Clamp4` (the core cradle clamps; pivot at each clamp hinge, swing back 20 degrees).
- `Pump1`, `Pump2` (flywheels on the coolant pumps; spin about their axle).
- Empties: `CORE` (core centre), `PANEL` (where a colonist stands to work it), `BEACON1`, `BEACON2`.

## Actions (glTF, 30 fps, named exactly)
- `Idle` 6 s loop: rings turn slowly (outer one full turn in 6 s, others slower), core pulses gently, pumps spin.
- `Running` 4 s loop: rings fast (outer 3 turns, middle 2, inner 2.5 in 4 s), vanes open fully, core pulses fast.
- `SpinUp` 4 s: from rest to the Running state (clamps swing back, vanes open, rings accelerate, eased).
- `SpinDown` 5 s: the reverse, ending at rest (clamps closed, vanes shut, rings stopped).
Every loop must loop seamlessly (first frame = last frame).

## Extra previews
`preview_running.png` (vanes open, rings tilted mid-spin), `preview_scale.png` with the 1.8 m human beside it,
`preview_anim.gif` (all actions, labelled). Write `rig.json` with every part's pivot and rotation axis and every empty
(metres, Blender axes). List actions in README.md.
