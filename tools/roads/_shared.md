# Rim3D city streets kit: shared rules (read ALL of it first; you work alone, nobody answers questions, finish it)

You are making part of ONE finished, game-ready, PHOTOREAL **city street kit** (roads, pavements, kerbs, street
furniture) for Rim3D, a realistic 3D colony survival game in Unreal Engine 5.8 (AAA current-gen realism, Nanite and
Lumen on; NOT stylised, NOT low poly, NOT a mobile game). The kit builds the streets of ruined and living cities the
player visits, and the roads and pavements the player builds in their own base.

## Art direction (the owner: "no excuses on quality")
The look is the **gritty, lived-in near-future megacity street of the best modern open-world city games**: dense,
heavy, physically believable infrastructure that has been used hard for decades. Think late-21st-century urban
industrial: chunky brutalist concrete, thick powder-coated steel with chipped paint over primer and bare metal,
oversized bolts and welded brackets, cable conduits and junction boxes strapped on as afterthoughts, stencilled ID
numbers and hazard stripes, layers of peeled stickers and fly-posters, spray-paint tags and scratched graffiti, rust
bleeding from every fixing, oil and soot staining, chewing-gum spots, cigarette butts in corners, sun-bleached and
faded plastics, cracked and patched surfaces. Lights are practical (LED and sodium), with small backlit or LED details
used sparingly (an indicator, a backlit panel, a status lamp). **NOT neon everywhere, NOT glowing outlines, NOT clean
sci-fi.** It must feel like a real street photographed on a grey morning, just a few decades from now.
**Never copy any existing game's, film's or company's assets, logos, fonts or branding.** All text, logos, brands,
street names, ad posters and stickers are your own invention (fictional brands, a fictional city "Port Sallow"), in a
plausible mix of English with some Spanish and Japanese-style words; keep text short and legible where it would be.

## How the game uses the kit (so your pieces fit)
Streets are laid out by the game on a 1 m grid, in any shape: straight runs, curves, T junctions, crossroads, dead ends.
The game generates the large flat surfaces itself (asphalt carriageway and pavement slabs as meshes of any outline,
textured with tiling photo-scanned materials) and places YOUR pieces along and on them:
- **Linear pieces** (kerbs, gutters, rails) are placed end to end and **bent by the game along curves** (Unreal spline
  meshes) and scaled along their length (0.5x to 2x). So they are modelled straight along **+X from x = 0 to x = 1.0**,
  **evenly subdivided along their length (an edge loop at least every 5 cm)**, detail spread evenly, nothing that looks
  wrong when stretched or bent, and both ends cut square so neighbours meet without a gap.
- **Placed pieces** (manholes, drains, street furniture) are dropped where the game decides.
- **Breaking:** the game breaks every model itself (it splits each model into its separate mesh parts and cracks each
  part like its material, steel bends/snaps, concrete chunks, glass shatters). So build every model from its **real
  separate parts as separate closed mesh islands** (pole, bracket, arm, lamp head, lens, door, sign plate, bolts may be
  merged into their part), touching where they are fixed, never one welded blob, and never intersecting more than the
  few mm a real fixing does. **No pre-fractured chunks are needed.**

Frame and grid facts (metres): map cells 1.0 x 1.0. **Road surface level is z = 0. Pavement (sidewalk) top is
z = +0.15** (the kerb upstand). In the cross-section of linear road pieces **the road (carriageway) side is -Y and the
pavement side is +Y**; y = 0 is the line where the road surface meets the face of the kerb. Placed props: origin at the
centre of the footprint at ground level (bottom at z = 0), the **front (the side people use or read) faces -Y**.

## Common technical rules
- Work only inside the current folder. Blender 5.3.1:
  `C:\Program Files\Blender Foundation\Blender 5.3\blender.exe -b --factory-startup -P scripts\<script>.py`
  (check `--version` first; only if a script truly breaks on 5.3.1 use `...\Blender 5.2\blender.exe` and say so).
  Python with numpy/Pillow/scipy. Keep every build script in `scripts/` so the kit can be remade.
- Make every texture yourself (procedural, painted, baked from high-poly): no downloaded textures or models.
- Units metres, Blender +Z up, export with Blender's glTF exporter at default settings (Y-up file, as glTF requires).
- **One GLB per piece**: `pieces/<Piece>.glb` holding the piece as named objects (the part names below where given,
  else sensible names), transforms applied (scale 1), every part watertight with consistent outward normals, no
  n-gons, clean non-overlapping UV0. Origins and frames as each piece's table says.
- Real modelled geometry for anything over ~2 mm deep (bevels on every edge, real bolt heads, weld beads, lips,
  real thickness: sheet steel is 2-4 mm, not zero); normal maps for finer detail. Nanite is on, so dense is fine within
  each budget given.
- Materials: a shared library of **at most 12 materials** for your run, names starting with the prefix your brief gives
  (unique to your run: other runs work at once). Texture sets of **4096 x 4096 PNGs** in `textures/`:
  `T_<Material>_BaseColor.png` (sRGB, NO baked light/AO; alpha = opacity only where the brief says), `_Normal.png`
  (OpenGL +Y), `_ORM.png` (R AO, G roughness, B metallic), `_Emissive.png` only for glowing parts. Trim sheets and
  world-scale tiling UVs; texel density at least 1024 px per metre. GLBs reference materials by name and embed the images.
- Emissive (lamps, LEDs, backlit panels) is always its **own material** on its own mesh part, so the game can switch it.

## Weathering and realism (top priority)
Decades of city use in a warm, wet, polluted coastal city: traffic grime and soot band on the bottom 60 cm of
everything near the road, splash dirt, oil and tyre rubber on kerb faces, rust bleeding below every fixing, paint
chipped at edges and impact points (bumper scrapes at 0.4-0.6 m), sun-faded plastics, water staining and efflorescence
on concrete, moss and dirt in joints, gum and litter in corners, stickers and tags on anything at hand height. All
physically motivated (where water runs, where hands touch, where cars hit), never random noise. Roughness varies
hugely (wet-looking grime, dusty tops, polished hand-worn spots). Look at your own renders as a picky art director:
anything that reads as plastic, tiling, CG noise, stretched UVs, baked light, too clean or too uniform gets fixed.
**Do at least one full improvement pass after your first renders** and write in the README what you changed.

## Previews (Cycles on the CPU, another program uses the GPU; 64-128 samples, denoised, AgX, 1600 x 1200)
Rendered from your GLBs re-imported into a fresh scene: a grey concrete/asphalt ground, overcast sky plus a low
warm sun, a 1.8 m human silhouette for scale where useful. Your brief lists which previews.
`contact_sheet.jpg`: all previews in a grid, quality 85, at most 2400 px wide. `pieces.json`: for every piece
`{ "name", "file", "bounds": [[minx,miny,minz],[maxx,maxy,maxz]], "tris", "parts": [...], "materials": [...],
"emissive": [...] }`. `README.md`: piece list, sizes, triangle counts, textures, method, anything not finished.
**Finish everything**: if time is short, make every piece at full quality before any extra variant.
