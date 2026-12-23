# Vehicle workshop kit (Rim3D), shared rules for all three workshop runs

THIS BRIEF OVERRIDES THE GENERIC BRIEF ABOVE WHERE THEY DIFFER (it is a modular building KIT of many small pieces,
not one model). You work alone and nobody will answer questions: make every decision yourself and finish.

## What this is
A 20 x 16 x 9 m **vehicle workshop and repair bay** that the player places from the game's "Pre-made" blueprints. It is
built out of **separate 1 m tile pieces** (walls, doors, deck tiles, roof tiles) plus props. Every piece is its own
building in the game: it can be shot, blown apart and can **collapse** when what holds it up is destroyed. So each
piece must look finished on every side that can be seen once its neighbours are gone, and each piece also ships
**pre-fractured chunks** used when it breaks.

Inputs in this folder: `concept.png` (sneed's concept painting: the look to hit), `spec.md` and `blueprint.pdf` (the
original drawings), and `layout.json` (the GAME layout: where every piece instance goes; it is the authority, it moves
a few things from the drawings so they fit whole 1 m cells). Read all of them first. Look at concept.png closely.

## The look (the most important part; sneed: "ultra detail and realism are key, Cyberpunk-mastered quality")
Photoreal, AAA current-gen, NOT stylised, NOT low-poly. A hard-used frontier vehicle shop on a hot, wet tropical world:
dark weathered **riveted steel** cladding (dark grey-brown, sun-faded, rust bleeding from every rivet and seam, rain
streaks running down from louvres, ledges and bolts, wet dark patches and puddle-darkened bottoms, oil and grime on
the lower 1 m, mud splash), dented and patched panels, weld seams, exposed steel structure inside (I-columns, girts,
cable trays, conduit), worn **yellow-amber** paint on the crane and safety parts (chipped to bare metal), brushed and
corroded pipework, ribbed steel roller doors, blue-grey grimy skylight glass, wood-topped benches, worn tools, warm task
lighting (emissive lamps). No text or logos except small generic stencils and hazard stripes.

Realism checklist: real modelled bevels on every edge (no razor edges), rivets and bolts as real geometry where seen
within 3 m (normal map for the rest), real thickness on sheet metal, panel seams with lap joints, drip edges and
flashing, no floating parts, no flat untextured areas, nothing plastic-looking, roughness variation (wet = glossy,
dusty = matte), no baked lighting or AO in base colour, no visible texture tiling at 3 m or 30 m.

## Textures (high resolution, no pixelation)
- Use a **shared material library**: at most 10 materials for your run, each a texture set of **4096 x 4096** PNGs
  `textures/T_<Material>_BaseColor.png` (sRGB), `_Normal.png` (OpenGL +Y), `_ORM.png` (R AO, G roughness, B metallic),
  plus `_Emissive.png` only for glowing materials. Material names start with `WS_` and are UNIQUE TO YOUR RUN (prefix
  them with your run's letter as given below, e.g. `WS_S_Clad`), because three runs work at once.
- Tileable textures with world-scale UVs (UVs may run outside 0..1 and repeat), and/or trim sheets. **Texel density at
  least 1024 px per metre** on everything a player sees from 1 to 3 m. Break up repetition: macro variation baked into
  the textures, several cladding states as separate materials (clean-ish, rust-streaked, wet-stained, grime band at the
  bottom), different UV offsets per piece, and real geometry differences between variants.
- Make the textures procedurally (Blender nodes baked to images, numpy/Pillow). No downloaded textures.
- The piece GLBs reference these materials **by name**; embed the images in the GLBs too (Blender's default) so each GLB
  is viewable on its own. The game imports the textures once from `textures/` by material name.
- One material per run is `WS_<L>_Inside`: what a broken piece shows on its fracture faces (torn steel edge, mineral
  wool insulation, rusty inner frame; concrete aggregate for concrete; for glass, see the decks run).

## Game rules every piece must follow (or it will not fit)
- Units metres, Blender +Z up, glTF exported with Blender's exporter at default settings (Y-up in the file).
- One cell = 1 m x 1 m. One storey = 3 m. Levels: 0 ground (z 0), 1 (z 3), 2 (z 6), 3 the roof (z 9).
- **Each piece is modelled in its own local frame, origin at the centre of its footprint at floor level (z = 0), its
  front / outside facing -Y.** Rotations in layout.json (`blender.rotZ`, about +Z) turn it into place.
- Walls: exactly **1.0 m long along X (x -0.5..0.5), 3.0 m tall (z 0..3), 0.5 m thick centred (y -0.25..0.25)**; the
  outside face is at y = -0.25. Exterior details (rivet heads, louvre hoods, pipes, flashing) may stand proud of the
  outside face by up to 0.2 m; interior details (girts, columns, cable trays) up to 0.25 m inside. **Every wall has a
  steel ledger angle on its inside face at z -0.2..0, 0.25 m deep** (decks rest on it; on the ground it is buried).
  Ends at x = +-0.5 are clean so neighbours meet without gaps or overlaps; level-to-level seams at z 0 / z 3 get a
  flashing lap so a stack of three reads as one 9 m wall. Corner and tee pieces join the bands of their neighbours
  exactly (see the shell run).
- Floor and roof tiles: exactly the 1 x 1 m cell (x, y -0.5..0.5), walking surface at z = 0, structure below
  (z down to -0.35 at most). Railings are separate pieces the game adds along open edges.
- Every piece **watertight**, consistent outward normals, no n-gons, applied transforms (scale 1), clean UVs.
- Moving parts are separate objects named exactly as given, origin at their pivot.
- **Pre-fractured chunks**: for every piece also build its broken version: objects `<Piece>__C01`, `<Piece>__C02`, ...
  (double underscore), each a closed, watertight, non-overlapping chunk whose origin is its own centre of mass; together
  they rebuild the intact piece exactly (same outside surface, same materials). Fracture like the real material: steel
  sheet tears and bends along seams and rivet lines (crumpled, torn edges, not clean Voronoi slices), structural steel
  snaps into beam lengths, wood splits along the grain, concrete cracks into chunky lumps with exposed aggregate and bent
  rebar, glass into a few shards. Fracture faces use `WS_<L>_Inside`. 6 to 16 chunks per wall or prop, 4 to 8 per floor
  tile. Chunks may total up to 1.6 x the intact piece's triangles.
- Triangle budgets (intact piece; the game uses Nanite, so spend them on real detail): wall 25k, door 30k, floor/roof
  tile 8k, railing segment 4k, props as listed.

## Blender
Use **Blender 5.3.1**: `C:\Program Files\Blender Foundation\Blender 5.3\blender.exe -b --factory-startup -P <script>.py`.
Check `--version` says 5.3.1 first. Only if a script genuinely breaks on 5.3.1 because of a 5.3 bug, use Blender 5.2
(`...\Blender 5.2\blender.exe`) for that script and say so in the README. Keep all build scripts in `scripts/` so the
kit can be remade. Render previews with **Cycles on the CPU** (another program uses the GPU), 64 to 128 samples with
denoising, 1600 x 1200 unless said otherwise.

## Deliverables (in this folder)
1. `pieces/<Piece>.glb` for every piece of your run: the intact piece object named `<Piece>`, its moving parts, its
   empties, and all its `<Piece>__Cnn` chunks (the chunks hidden is fine; they must be in the file). The intact object
   and the chunks share the same origin frame (chunks sit where they were in the intact piece).
2. `textures/` as above.
3. `pieces.json`: one entry per piece: `name`, `size` (footprint in cells [x, y]), `bounds` (min/max xyz, metres),
   `tris`, `materials` (names), `parts` (name, pivot, axis, motion as described), `empties` (name, position), `chunks`
   (name, centre of mass, volume m3, mass kg using steel 7850, concrete 2400, wood 600, glass 2500 kg/m3 by its main
   material, hollow sheet parts by their real sheet thickness), `notes`.
4. Previews (re-imported from the GLBs into a fresh scene): `previews/<Piece>.png` (three-quarter view, outside),
   `previews/<Piece>_in.png` (from the inside / back), `previews/<Piece>_broken.png` (chunks exploded apart slightly),
   and the run's assembly previews listed below; then `contact_sheet.jpg` (a grid of the most important previews,
   quality 85, max 2400 px wide) LAST, when everything else is done.
5. `README.md`: what was made, materials, triangle counts, anything not finished or changed from this brief.

## Quality loop
After the first full set of previews, look at them as a picky art director comparing with concept.png, and fix what
reads fake or low-res (flat areas, stretched UVs, tiling, plastic metal, missing bevels, seams between neighbours,
gaps at corners, chunks that do not match the piece). Do at least one improvement pass. Finish everything: a complete
kit at slightly lower detail beats a perfect half.
