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

# Gun_TechShotgun (budget 30k tris, 2048 textures + emissive, at most 2 materials). DETAIL IS THE PRIORITY.
Game use: the **tech shotgun**, a hand-held ultratech charge shotgun carried two-handed by a colonist. The player holds
the trigger and it **charges like a railgun for 1.2 s** (its capacitor cells glow brighter and brighter, arcs crawl
along the rails), then fires one huge charged spray of buckshot slugs, then must cool down. Think a heavy, long,
brutal rail-assisted combat shotgun, photoreal, the quality of a modern AAA shooter's hero weapon.

**Look reference: `reference.png` in this folder** (sneed's picture). Follow its overall design closely but make it your
own original model: a long, dark gunmetal shotgun, **two stacked large-bore barrels side by side at the muzzle in a
blocky squared shroud** (two big round bores visible from the front), a long squared barrel housing, and the defining
feature: **a row of three chunky boxy capacitor/charge cells clamped on top and three down each side of the receiver**
(six to nine cells in all), each cell a machined block with a dark glass window, bolts, a small clip latch and a thin
**glowing blue charge strip** between cell and receiver; cable runs between the cells; a receiver with machined
cut-outs; a slim black polymer skeleton stock with a cheek rest and rubber butt pad; a pistol grip with a guard; a
forward vertical-ish handguard area for the support hand (flat, ribbed, under the barrel housing, about 0.35 m in front
of the trigger). ~1.15 m long overall, ~0.2 m tall with cells, ~4.5 kg.

Materials: matte black and dark gunmetal with machined edges worn to bright steel, fine scratches, finger grease on
the grips, dust in the cuts, heat discolouration (straw to blue) round the muzzle and on the rails just behind it,
carbon soot in the bores. Emissive map: the blue charge strips and cell windows (pale electric blue, not rainbow),
painted so the game can push its brightness up while charging.

Separate parts (each its own named mesh object, origin at its pivot):
- `Body` (everything not listed below).
- `Cells`: all the capacitor cells' **glowing parts only** (windows + strips) as one object on its own emissive
  material, so the game can drive its glow separately from the body (it must sit exactly in place on `Body`).
- Empties: `Muzzle` (between the two bores at the barrel tip, +X out), `RailStart` and `RailEnd` (the back and front
  of the charge cells along the top, where the game draws crawling arcs while charging), `SupportGrip` (the support
  hand's palm on the handguard).
Axis: hand-weapon convention (palm on the pistol grip at the origin, +X out of the muzzle, +Z up, right side towards -Y).
Extra preview: `preview_charged.png` with the emissive parts at 5x brightness (how it looks fully charged).

## No animation
This asset has no moving parts and no animation: skip `preview_anim.gif` and say so in README.md. Spend the time on shape,
wear and material quality instead.
