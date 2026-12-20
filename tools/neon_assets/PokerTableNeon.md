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

# PokerTableNeon (budget 60k tris, 2048 textures, at most 3 materials). WAY MORE DETAIL AND REALISM: this replaces a
# model that looked too simple. REALISM AND DETAIL ARE THE PRIORITY.
Game use: a **poker table** in a colony rec room where up to four colonists sit and play cards (2x2 cells).
Original design, no logos. Lived in: worn felt with a faint stain and a cigarette burn, scuffed armrest leather,
nicked wood edges, a sticky ring from a glass.

## Size and shape (metres, origin at the bottom centre, bottom at z = 0)
- An octagonal or rounded-square card table about **1.8 m x 1.8 m, playing surface at 0.76-0.78 m**.
- **Top**: deep green woven felt playing field (real cloth texture with fibre and pile direction), sunk a little below a
  padded **leather racetrack armrest** all round (rolled edge, stitched seams, creases), then a polished hardwood
  rail/rim (mahogany or teak) with an inlaid lighter wood strip; four recessed **cup holders** (stainless steel rings)
  and four **chip trays** sunk into the rail at the seats.
- **Base**: a heavy pedestal or four turned/tapered hardwood legs with a stretcher and brass feet; the underside apron
  with real joinery.
- **Game in progress** on the felt: a scattered deck of playing cards (a few face up showing simple pips only, no
  letters), two hands face down, neat stacks of clay **poker chips** in several colours with edge spots (some stacks
  leaning), a small pot of chips in the middle, a dealer button, a whisky tumbler with a little liquid (opaque tinted
  is fine) on one cup holder, an ashtray with a stub.
- No chairs (the game places them).
Separate parts: none (one `Body`). Axis: building convention, front facing -Y.
