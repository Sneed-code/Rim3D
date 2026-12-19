# Frontier Tropical kit: rules for every model batch  [Codex Astra 6.3, medium]

You work alone and nobody will answer questions: make every decision yourself. Each job makes only a few pieces (its
part of a batch) so there is time to make every one of them to final quality: the "FINAL QUALITY" rules appended to
this brief win over everything else. Keep your final report terse.

## What this is
Rim3D is a 3D colony game (RimWorld-like) on a hot, wet tropical frontier world. sneed approved 18 concept pictures of
colony buildings in one style, **"Frontier Tropical Industrial"**, and the game builds them from ONE shared modular kit:
1 m wall pieces, doors, floors, roof parts and furniture props. The player places a building from the game's
"Pre-made" blueprints and colonists build it **piece by piece**; every piece is its own thing with its own hit points,
so it can be shot, blown apart and repaired on its own. Each piece must therefore look finished from every side that
shows once its neighbours are gone, ships **pre-fractured chunks** for when it breaks and a **construction frame** for
while it is being built.

Inputs in this folder: `concepts/NN_name.jpg` (with `concepts/buildings.json`: what each building is for and holds) (the 18 approved pictures: THE look to hit; the batch brief says which
matter most), `layouts/NN_name.json` (each building's game layout: every piece instance with its cell, level, facing,
`size` and Blender transform; the authority on sizes and positions), `plans/NN_name.png` (floor plans, 1 square =
1 m, front at the bottom), and for every batch after FT_Shell `shared_textures/` (the material library FT_Shell made).

## The look (most important; sneed judges it against the concepts)
Photoreal, AAA current-gen (Unreal 5 Nanite), NOT stylised, NOT low-poly:
- raised **concrete plinth** 0.5 m on piers; **sage-green steel portal frames** and posts (RHS, bolted base plates);
  **rendered off-white block** walls with a concrete plinth band at the foot; **weathered off-white corrugated iron
  roofs** with deep eaves, sage rafter tails, quad gutters and **rain tanks**; **teak louvres** and **insect-mesh
  verandas**; ribbed **roller doors**; solar panels; **safety-orange** stencils and trims, yellow bollards and nosings.
- Tropical wear everywhere: rain streaks under every sill and ledge, black mould and green algae low down and in shade,
  **red-dust splash** on the lowest 0.3 m, rust blooms at fixings and laps, sun-faded paint chipped on edges, leaf
  litter in gutters and corners. Furniture is sturdy colony-issue: steel, teak and canvas, a bit worn, practical.
- No text or logos except small generic stencils and numbers. Original design: do not copy any game.
Realism checklist: real bevels on every edge (no razor edges); bolts, rivets, hinges, latches, mesh wires and grates as
geometry where seen within 3 m (normal map beyond); real thickness on sheet metal, glass and fabric; no floating parts;
no flat untextured areas; nothing plastic-looking unless it is plastic; roughness variation (wet glossy, dusty matte);
no baked lighting/AO in base colour; **no visible tiling at 3 m or 30 m**; neighbouring copies of a piece look a little
different (UV offset per piece, A/B variants where the kit has them).

## Textures (high resolution, no pixelation)
- ONE **shared material library** for the whole kit, `textures/`: each material a **4096 x 4096** PNG set
  `T_<Material>_BaseColor.png` (sRGB), `_Normal.png` (OpenGL +Y), `_ORM.png` (R AO, G roughness, B metallic, **A paint
  mask**: white where the player may later repaint, such as trims, door leaves, frames), `_Emissive.png` only for
  glowing materials. Material names start with `FT_`.
- FT_Shell makes the library (about 16 materials, e.g. `FT_Render`, `FT_BlockPaint`, `FT_Concrete`, `FT_SteelSage`,
  `FT_SteelGalv`, `FT_SteelOrange`, `FT_Corrugated`, `FT_Teak`, `FT_Mesh`, `FT_Glass`, `FT_TileWhite`, `FT_Panel`,
  `FT_Rubber`, `FT_Lights`, `FT_Stencils`, `FT_Inside`). Later batches **reuse it** (from `shared_textures/`, by
  material name) and may add **at most 8 new materials** of their own (fabric, mattress, ceramic, screens, wood finish,
  props metal...), named `FT_<Batch>_<Name>`, in their own `textures/`.
- Tileable with world-scale UVs (UVs may run outside 0..1) and/or trim sheets; **texel density at least 1024 px per
  metre** on everything seen from 1-3 m; macro variation baked in. Make every texture yourself (Blender nodes baked to
  images, numpy/Pillow). No downloaded textures.
- `FT_Inside` is what broken pieces show on fracture faces: block cores and mortar, concrete aggregate with bent rebar,
  torn steel edges, splintered timber end grain, foam core for panels.
- Pieces reference materials **by name**; embed the images in the GLBs too (Blender default). The game imports the
  library once by material name.

## Game rules every piece must follow (or it will not fit)
- Units metres, Blender +Z up, glTF via Blender's exporter at default settings (Y-up in the file).
- One cell = 1 x 1 m, one storey = 3 m. **Each piece is modelled in its own local frame, origin at the centre of its
  footprint at floor level (z 0), its front/outside facing -Y.** `size` [x, y] is the footprint in cells along its own
  X and Y. layouts/*.json `blender` (x, y, z, rotZ degrees about +Z) places each instance; z 0 of a ground piece is the
  **plinth top** (0.5 m above the natural ground) except fences, gates, security walls, yards and the beacon pad, which
  stand on the natural ground (their z 0).
- **Walls** (1 x 1 cell): exactly 1.0 m along X (x -0.5..0.5), **0.25 m thick centred (y -0.125..0.125)**, floor to
  3.0 m (z 0..3). Exterior walls continue **down to z -0.5** as the concrete plinth band, flush with the outside face,
  with a drip groove at z 0. Outside details (sills, frames, downpipes, lights, the cooler box) may stand proud up to
  0.30 m outside (-Y), inside details up to 0.15 m. Ends at x = +-0.5 clean so neighbours meet with no gaps or doubled
  faces; the plinth band, girt line (z 2.4) and stains continue across neighbours. **Piers** fill the whole cell
  (0.5 x 0.5 m block pier with the sage RHS post) and finish all four sides, so any corner/tee/cross/end looks right.
- **Doors** (1 x 1 cell, wall rules): the frame is the piece; the leaf is a separate object `<Piece>_Leaf` with its
  origin on its pivot: hinge doors pivot on the left edge seen from outside and swing inward (+Y); slide gates slide
  along +X; roller doors lift (+Z) into the hood. pieces.json `parts` gives the pivot, axis and motion.
- **Upper floors and ceilings**: top surface at z 0, structure down to z -0.25. **Roof kit**: modelled flat in its own
  frame, the game tilts and lays it along each slope.
- **Props**: origin at footprint centre, bottom at z 0, front (where a colonist works, sits or opens it) facing -Y.
  Free 0.05 m all round inside the footprint (no part outside it except overhanging tops of at most 0.1 m).
  Wall props: flat back on the +Y side (the wall), modelled at their real height above the floor; ceiling props: top
  is the fixing plate (the game hangs them under the ceiling, whose underside is 2.75 m above the floor).
- **Separate parts** named in the batch table (`<Piece>_Leaf`, `_Glass`, `_Blades`, `_Fan`, `_Door`, `_Lid`, `_Net`,
  `_Rotor`, `_Head`, ...) are their own objects with their origin on their pivot/axis; glass is 6-20 mm thick, own
  object, material `FT_Glass`.
- **Storage props are EMPTY** (sneed: the game shows the items really stored in them, never baked-in contents): model
  the bare racks, shelves, bins and hooks, and add one empty per slot named `<Piece>_Slot01`, `_Slot02`, ... at the
  middle of the place a stack sits (bottom of the stack), with custom property `size` = [x, y, z] metres of room. The
  batch table gives the slot count. Fridges/lockers/wardrobes/safes have their door or lid as a separate part.
- Every piece **watertight**, consistent outward normals, no n-gons, applied transforms (scale 1), clean UVs.
- **Pre-fractured chunks** for every piece: objects `<Piece>__C01`, `__C02`, ... (double underscore), each closed,
  watertight, non-overlapping, origin at its own centre of mass; together they rebuild the intact piece exactly (same
  outside surface and materials). Break like the real material: block walls crack along mortar into blocks and render
  slabs, concrete into chunky lumps with bent rebar, steel sheet tears and bends along seams, frames snap into lengths,
  timber splits along the grain, glass into a few big shards, fabric parts tear loose with their frame. 6-12 chunks per
  wall/door, 4-6 per floor/roof piece, 4-12 per prop by size. Movable parts (door leaves, lids) get their own chunks
  `<Piece>_Leaf__C01...`. Chunks may total up to 1.6 x the intact triangles.
- **Construction frame** for every piece: `<Piece>__Frame`, what it looks like half built, in the same frame and
  footprint and INSIDE the finished surface (the game hides it once done): walls = the sage steel post + the bottom
  four block courses + mortar tubs; doors = the bare steel frame; floors/steps/ramps = formwork + rebar; roof parts =
  purlins only; props = the bare chassis (bed frame, rack uprights, bench legs and top frame). 10-30 % of the tris.
- **Triangle budgets** (intact piece; Nanite, so spend them on real detail) are in the batch table.

## Blender and rendering
Blender **5.3.1**: `C:\Program Files\Blender Foundation\Blender 5.3\blender.exe -b --factory-startup -P <script>.py`
(check `--version` first; only if a script hits a 5.3 bug use 5.2 for that script and say so in the README). Keep all
build scripts in `scripts/` so the batch can be remade. Build from **shared procedural generators** (one wall generator
with options, one rack generator, one bed generator...) instead of one script per piece. Unreal stays 5.8.3 (you do not
use it). Render previews with Cycles, **GPU (OptiX/CUDA) if available, else CPU**, 64-128 samples, denoise,
1600 x 1200 unless said otherwise; render several previews per Blender session (do not start Blender once per image).

## Deliverables (in this folder)
1. `pieces/<Piece>.glb` for EVERY piece in the batch table: the intact object `<Piece>`, its separate parts, slot
   empties, `__Frame` and all `__Cnn` chunks (chunks and frame may be hidden; they must be in the file).
2. `textures/` (FT_Shell: the library; later batches: only their new materials).
3. `pieces.json`: a list, one entry per piece: `name`, `size`, `bounds` (min/max xyz), `tris`, `materials`, `parts`
   (name, pivot [x, y, z], axis, and for doors/lids a `motion` {`leaf`, `move` hinge_z | slide_x | slide_z, `angle` or
   `distance`}), `sockets` (name `Slot01`..., `at` [x, y, z], `size`), `frame` (name, tris), `chunks` (name,
   `centreOfMass`, `volume_m3`, `mass_kg` by material: block 1900, concrete 2400, steel 7850 by real sheet/tube
   thickness, timber 650, glass 2500, ceramic 2300, fabric/foam 80 kg/m3).
4. Previews from the GLBs re-imported into a fresh scene: per piece `previews/<Piece>.png` (three-quarter, front),
   `<Piece>_broken.png` (chunks pulled slightly apart), `<Piece>_frame.png`; plus the batch's own set previews (batch
   brief). Then `contact_sheet.jpg` LAST (all pieces + set previews, quality 85, at most 2400 px wide).
5. `README.md`: what was made, materials, tris per piece, anything not finished or changed (with the reason).
6. Final message: at most 10 lines (pieces done x/y, failed checks, anything sneed must know).

## Acceptance checks (run them yourself before the final report; list failures in README)
- every piece in the batch table exists in `pieces/` and `pieces.json`, with `__Frame` and at least the minimum chunks;
  every named separate part and every `SlotNN` empty exists;
- bounds inside the footprint rules above (walls exactly 1.0 x 0.25 x 3.0 plus allowed proud details and the plinth
  band); origin at footprint centre, floor at z 0; front faces -Y;
- watertight, no n-gons, scale 1, normals out; chunks rebuild the piece (volume within 3 %);
- no material outside the library + this batch's new ones; every texture 4096 and present;
- previews show no gaps at wall joins, no stretched UVs, no tiling, no floating parts.

## Quality loop (repeat until final; see FINAL QUALITY)
After the first build, put your previews next to the concepts and look as a picky AAA art director: does it read as
the same style and the same buildings, and as a real photographed object? Fix what reads fake or low-res (flat
areas, stretched UVs, tiling, plastic metal, missing bevels, gaps at joins, angular or pinched cushions, repetitive
grain, chunks or frames not matching their piece), write the defects and fixes into `critique.md`, render again, and
repeat while a visible or functional fault remains (passes A, B, C; D and E only for those; cap 5, see FINAL QUALITY). Chunks and frames get the same
care as the intact piece where they show.

## A rejected draft exists (if `v1/` is in this folder)
A first, medium-effort version of this batch was rejected by sneed as a rushed draft (angular cushions, unnatural
pinching, repetitive wood grain, too little fabric and surface detail). It is in `v1/` for reference only: you may read
its scripts and reuse its measurements, sockets and pivots, but rebuild every piece of your part to final quality and
never copy its look.
