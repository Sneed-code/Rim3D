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

# MechCore (budget 12k tris, 2048 textures + emissive, at most 2 materials). DETAIL IS THE PRIORITY.
Game use: the **machine core**, the armoured heart a colonist pulls out of a dead war machine (a hostile robot, not a
living thing) and carries home to shred for steel and plasteel. It lies on the ground as an item and is carried in the
arms, so it must read well both from a top-down colony camera and up close. One model serves every machine size (the
game scales it from about 0.6x for drones to 1.2x for superheavies), so make it generic, not tied to one machine.
ORIGINAL design, no text beyond tiny generic stencils and a hazard stripe.

## Size and shape
- About **0.46 m long (X) x 0.34 m wide (Y) x 0.30 m tall (Z)** lying on its side as it rests on the ground, about
  20 kg of dense machinery. Origin at the bottom centre, bottom at z = 0, the "front" (the core window) facing -Y.
- A heavy **armoured capsule**: a hexagonal or rounded-octagonal shell of thick dark gunmetal plates with chamfered
  edges, bolted bands round it, two folding **carry handles** (fixed, not moving) on top so a person can lift it.
- Through a **protective grille / window** on the front and on top, a glowing **power cell** inside: a cylindrical
  crystal-glass core with violet-blue light, coil windings and a few cooling fins round it.
- One end shows where it was **torn out of the machine**: a ring of sheared bolts, ripped cable stubs and severed
  hydraulic hoses (frayed, with a few hanging 4 to 8 cm), a broken data-connector plug, a scorched edge; the other end
  a neat sealed cap with a recessed latch and a tiny status-lamp cluster.
- Battle wear: scorched paint, scratches and gouges, a bullet dent or two, oil drips, dust in the seams.
- Emissive: the power cell (violet-blue, strong) and the status lamps (small amber). Everything else non-emissive.
- Materials: dark gunmetal and graphite armour, worn black-yellow hazard stripe on one plate, copper windings,
  rubber hoses, heat-blued metal round the cell.
Separate parts: `Body` (everything joined).
Axis: small item lying on the ground: origin at the bottom centre, +Z up, front window facing -Y.

## No animation
This asset has no moving parts and no animation: skip `preview_anim.gif` and say so in README.md. Spend the time on
shape, wear and material quality instead. Add `preview_top.png` (straight down, as the colony camera sees it).
