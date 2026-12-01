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

# Melee_ZeushammerHeavy (budget 30k tris, 2048 textures + emissive, at most 2 materials)
Game use: the **zeushammer**, an ultratech two-handed war hammer that stores a crackling electrical charge and
dumps it into whatever it hits. The player swings it in both hands in big, brutal blows and executes enemies
with it (a swing that knocks the head off). Detail and quality matter most: this is a hero weapon seen close up.

**Proportions (deliberately exaggerated, sneed's ask):** the head is HUGE and chunky, slightly cartoonish in
size like a fantasy thunder hammer, but every surface is still realistic, detailed PBR (not toon-shaded, not
low-poly). Overall length ~1.30 m. Haft ~1.05 m long, ~4 cm thick. Head ~0.52 m long (across the haft, along
Blender Z), ~0.30 m deep (along X, away from the haft) and ~0.30 m wide (Y): a massive blocky double-faced
head, much bigger than a real sledgehammer.

Look:
- **Head**: a dark gunmetal and blackened-steel block core with chamfered, heavily bevelled edges, wrapped in
  thick **copper capacitor coils** in deep recessed bands, two flat octagonal **striking faces** (one at each end,
  pointing +Z and -Z) with battered, scorched rims and concentric electrode rings, chunky armour plates bolted
  over the sides with big hex bolts, heat-sink fins on the top (+X) edge, a glowing **charge core**: glass
  windows on both broad sides through which a pale electric-blue plasma core glows (emissive), thin blue
  emissive lines in the electrode rings, a small charge gauge strip with light segments. Scorch marks and
  heat-tint (straw to blue) around the faces, chipped paint on the plates, dirt in the crevices.
- **Haft**: a thick ribbed alloy shaft with exposed armoured power cables spiralling from a battery collar
  under the head down to a **power cell pommel** (a heavy cylindrical cell with a blue status ring, emissive)
  at the bottom; two long **grip zones** wrapped in worn black rubber/leather with finger grease, one near the
  pommel and one about 35 cm above it; a flared collar where the haft enters the head with reinforcing straps.
- Emissive map: only the plasma core windows, electrode rings, gauge segments and pommel ring, pale
  electric blue-white (no rainbow). Keep the rest non-emissive.

Separate parts: `Body` (everything, one mesh). Empty `Head` at the centre of the hammer head, empty
`FaceTop` at the centre of the +Z striking face and `FaceBottom` at the centre of the -Z striking face,
empty `Pommel` at the bottom of the pommel, empty `OffHand` at the centre of the lower grip zone.
Axis: hand-weapon convention: +X along the haft toward the head, +Z up. The **main hand's palm on the upper
grip zone at the origin (0,0,0)**; the lower grip (the other hand) at about X = -0.35 m; the pommel ends at
about X = -0.42 m; the head's centre at about X = +0.72 m; the striking faces point +Z and -Z (so the
blow lands with a face, the head long across the haft). The weapon's right side toward -Y.

## No animation
This asset has no moving parts and no animation: skip `preview_anim.gif` and say so in README.md. Spend the
time on shape, wear and material quality instead. In `preview_scale.png` show it next to the 1.8 m human
silhouette held upright (the head should come to about chest height when the pommel touches the ground).
