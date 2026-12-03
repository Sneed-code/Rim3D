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

# Apparel_PackJumpNeon (budget 20k tris, 2048 textures + emissive, at most 3 materials). DETAIL IS THE PRIORITY.
Game use: the **jump pack**, a back-worn rocket pack. Wearing it, a soldier fires **short bursts of flight**: a
0.5 s spool-up, then the twin nozzles blast **blue flames** and carry them up to ~24 m in a 1-2 s arc, up to five
bursts per 100 units of chemfuel. Worn on the back over clothes and armour; also a ground item. An ORIGINAL design.
Size ~0.58 m tall, 0.46 m wide, 0.26 m deep, a compact but powerful-looking military pack.

Shape: a contoured armoured **fuel cell body** that hugs the upper back (shaped to a human back, concave toward the
wearer), two **chemfuel tanks** in ribbed armour sleeves either side with braided fuel lines and quick-release caps,
a central **turbine/combustion block** with heat-sink fins and a turbine intake grille on top, **two gimballed rocket
nozzles** at the bottom angled 10 degrees outward: proper bell nozzles with heat-blued titanium, a scorched inner liner,
cooling ribs and actuator rods; **shoulder harness straps** (padded, with buckles and a chest cross-strap with a quick
release) and a **waist belt** with a small throttle box and a flip-cover ignition switch; status LEDs (blue = ready);
small vents with soot streaks.

Materials: gunmetal and faded olive armour plates, black webbing, heat-blued nozzles, heavy soot under the nozzles,
chipped paint, scratches, fuel stains at the caps, dust. Emissive: blue status LEDs, a faint blue glow deep inside each
nozzle throat (the pilot flame).

**Flames (very important):** two separate flame meshes, one per nozzle, the jet when it fires: a long **blue jet
flame** ~0.9 m out of each nozzle, built as several nested, slightly twisted spindle/cone shells and crossed ribbons
(like a real rocket exhaust: a white-hot cyan core near the nozzle with shock diamonds, then a wider blue body, fading
to transparent violet at the tip and at every edge). Give the flames their own material named `Apparel_PackJumpNeon_Glow`
with an emissive map holding the colour and its fade to black at every edge (the game draws it additive, so black =
invisible). No geometry for smoke.

Separate parts (each its own named object, origin at its real pivot): `Pack` (everything fixed, joined, incl. the
straps), `NozzleL`, `NozzleR` (each nozzle; pivot at its gimbal joint, so it can tilt), `FlameL`, `FlameR` (each flame,
parented to its nozzle, origin at the nozzle exit, flame pointing along the nozzle's axis away from it). Empties
`ExhaustL`, `ExhaustR` at the nozzle exits.
Axis (back piece): origin at the middle of the wearer's back between the shoulder blades (where the pack touches),
+Z up, the pack's outer side (away from the wearer) facing +Y in Blender (so the wearer faces -Y).

## Animation (named glTF actions on the moving parts, 30 fps)
- `Idle` 1 s loop: flames hidden (scale 0), nozzles still.
- `Ignite` 0.5 s: nozzles twitch, flames grow from scale 0 to full with a flicker.
- `Burn` 1 s loop: flames at full size flickering (scale 0.9-1.1 along their length, small wobble), nozzles vectoring
  a few degrees.
- `Cutoff` 0.4 s: flames shrink to scale 0.
Render `preview_anim.gif` (800x600, three-quarter rear view on the grey 1.8 m human silhouette's back, every action
labelled) and `preview_flames.png` (firing, dark background, so the blue flames read). Previews: the scale picture
shows it on the silhouette's back.
