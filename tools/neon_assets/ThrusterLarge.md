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

# ThrusterLarge (budget 90k tris, 2048 textures + emissive, at most 3 materials). DETAIL AND MOTION ARE THE PRIORITY.
Game use: the **large thruster**, 2x2 cells, bolted at the edge of a late-game **skyhull** (a flying slab of colony;
it also docks at an orbital platform) to push it across the world map. The game draws its exhaust flame at the nozzle.
A dense, believable chemfuel rocket engine on a gimbal mount with many moving parts. ORIGINAL design (no real engine
copied), no text beyond small generic stencils and hazard stripes. Worn, colonist-maintained, tropical grime.

## Size and shape
- Footprint **2 x 2 m**, ~**1.8 m tall**. A heavy **thrust frame** bolted to the deck at the front (-Y): box girders,
  shock absorbers, fuel and oxidiser feed lines with braided hoses entering from below, a turbopump assembly with a
  visible turbine housing, valves, wiring looms, a service panel.
- The engine lies horizontal, its **bell nozzle** pointing out **+Y** (backwards off the deck edge), mouth 1.4 m
  across, regenerative cooling tubes all over the bell, heat-blued and soot-black inside, **a ring of 12 nozzle
  petals** (an adjustable iris at the mouth) that open and close.
- **Gimbal**: the chamber and nozzle hang in a gimbal ring driven by **two hydraulic actuators** (cylinder + rod as
  separate parts so the rods slide), so the nozzle swings ±8 degrees.
- **Thrust-vector vanes**: four small exhaust vanes on arms just aft of the mouth (they swing in and out).
- Heat shield blanket panels quilted on the frame near the bell.
- Emissive: a deep orange throat glow (subtle at idle), a small amber warning beacon on the frame.
- Materials: bare titanium-grey and heat-blued steel, painted grey frame with yellow-black stripes, quilted silver
  heat blanket, soot, scorch, oil weeping at the hydraulic seals.

## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Base` (thrust frame, feed lines, turbopump housing: everything fixed).
- `GimbalRing` (pivot at the gimbal centre, tilts about X), `Engine` (child of GimbalRing: chamber + bell; tilts
  about Z).
- `ActuatorCylL`, `ActuatorRodL`, `ActuatorCylR`, `ActuatorRodR` (cylinders pivot at their frame mounts, rods slide
  along the cylinder axis and are children of their cylinders).
- `Petal01` .. `Petal12` (children of Engine; each pivot at its hinge on the nozzle rim, opens 15 degrees outward).
- `Vane1` .. `Vane4` (children of Engine; pivot at each arm's root).
- `Turbine` (the turbopump rotor, visible through a slot; spins about its axle).
- Empties: `EXHAUST` (nozzle mouth centre, pointing +Y; child of Engine), `BEACON`, `PANEL`.

## Actions (glTF, 30 fps, named exactly)
- `Idle` 4 s loop: almost still; the turbine turns slowly, the beacon lamp shutter may blink.
- `Firing` 3 s loop: turbine spinning fast, petals open, the engine wobbling gently on the gimbal (±3 degrees, with
  the actuator rods sliding to match), vanes trimming.
- `Gimbal` 4 s loop: a full steering sweep: the nozzle draws a slow circle ±8 degrees, actuators following.
- `Ignite` 2.5 s: petals open, turbine spins up, a small kick on the gimbal. `Shutdown` 3 s: the reverse, back to rest.
Every loop must loop seamlessly (first frame = last frame).

## Extra previews
`preview_firing.png` (petals open, nozzle tilted), `preview_scale.png` with the 1.8 m human beside it,
`preview_anim.gif` (all actions, labelled). Write `rig.json` with every part's pivot and axis and every empty (metres,
Blender axes). List actions in README.md.
