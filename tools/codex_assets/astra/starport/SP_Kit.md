# SP_Kit: the star port kit for Rim3D  [Codex Astra 6.3, ONE run, all pieces]

THIS BRIEF OVERRIDES THE GENERIC BRIEF ABOVE WHERE THEY DIFFER: it is a modular building KIT of many pieces, not one
model, and its deliverables are listed at the end of this brief. You work alone and nobody will answer questions: make
every decision yourself and finish the whole kit in this one run. A complete kit at slightly lower detail beats a
perfect half.

## What this is
A **star port**: a landing pad for the game's flying machines with a sci-fi **control and fabrication building** along
its east side, where colonists build and repair aircraft. The player places it from the game's "Pre-made" blueprints;
colonists then build it piece by piece. It is built out of **separate pieces** (2 x 2 m pad slabs, 1 m kerb pieces,
1 m wall and door pieces, 1 m roof tiles) plus props. Every piece is its own building in the game: it can be shot and
blown apart, so each piece must look finished on every side that shows once its neighbours are gone, and each piece
ships **pre-fractured chunks** for when it breaks and a **construction-stage frame** for while it is being built.

Inputs in this folder: `concept.png` (sneed's picture: THE look to hit, look at it closely and often) and `layout.json`
(the game layout: every piece instance, its cell, level, facing and Blender transform; it is the authority on sizes and
positions). Read both first.

**Overall size: 25 m (x, west-east) x 18 m (y, south-north).** It is bigger than the picture's proportions suggest
because the game's biggest flyers must fit the pad: the Heron helicopter has a **14.6 m rotor** (13 m long) and the
Kestrel gunship is **13.5 x 11.5 m**. So the pad is **16 x 16 m**, and the ring marking (12.4 m across its outer edge)
sits inside it. Keep the picture's look, layout and proportions of parts; only the pad is scaled up to fit.

## The look (the most important part; sneed: "exceptional realistic look all over", "critical it captures the image")
Photoreal, AAA current-gen (Unreal 5 Nanite), NOT stylised, NOT low-poly, as in concept.png, on a hot, wet tropical
world:
- **Pad**: dark weathered concrete slabs (grey-brown), stained by rain, oil, tyre/skid marks and dark wet patches,
  moss and dirt in the joints, leaf litter specks; slab joints as real chamfered gaps with dark sealant. A **dark
  steel edge angle** frames the pad with **warm amber inset lights** (emissive) every 2 m. **Markings**: worn,
  chipped, sun-faded **off-white paint** (paint is a real separate thin layer, 2 mm, with chipped edges showing
  concrete) as in the picture: four arcs of a ring and a cross of four bars in the middle (exact geometry below).
- **Kerb/apron edge**: lighter grey concrete kerb (the raised rim of the slab in the picture), chamfered, chipped
  corners, water stains and moss at the base, steel drain grates, small square **lamp boxes with warm lights** on the
  corners (as the picture's four corner lights) and smaller kerb lights along the edges.
- **Control building**: dark gunmetal and graphite sci-fi steel cladding in heavy, chamfered panels (thick angled
  frames round the windows and door, like the picture), worn **yellow-amber** paint on edge trims and frames chipped to
  bare metal, hazard stripes on the door frame, exposed brushed/corroded **pipes and conduits** running along the
  facade, rivets and bolts, rust bleeding from seams, rain streaks down from every ledge, grime band on the lowest
  0.8 m. **Big glass windows** on the pad side (blue-grey, slightly grimy, reflective) with the control room's
  **glowing blue-green screens** behind them. Warm strip lights under the eaves (emissive). A heavy sci-fi **door**
  with a porthole window, a dark mat grate in front of it.
- **Roof**: steel roof plates with a chunky fascia/parapet, a **radar** (rotating slotted antenna on a round
  pedestal), a **satellite dish**, an **antenna mast cluster**, a **radome** (white dome), a **twin-fan AC unit**,
  warning beacons.
- **Props**: rugged olive-green military crates with steel corners and latches, a grey hard case, gas bottles in a
  rack, consoles with screens, chairs, server racks, the fabrication bench (see below).
No text or logos except small generic stencils, numbers and hazard stripes. Original design: do not copy any game.

Realism checklist: real modelled bevels on every edge (no razor edges), rivets, bolts, latches and grate bars as real
geometry where seen within 3 m (normal map for the rest), real thickness on sheet metal and glass, panel seams, drip
edges, no floating parts, no flat untextured areas, nothing plastic-looking, roughness variation (wet = glossy, dusty
= matte), no baked lighting or AO in base colour, **no visible texture tiling at 3 m or 30 m**, every slab and wall
looking a little different (UV offsets, stain variation, real geometry chips).

## Textures (high resolution, no pixelation)
- A **shared material library** for the whole kit: at most 14 materials, each a texture set of **4096 x 4096** PNGs in
  `textures/`: `T_<Material>_BaseColor.png` (sRGB), `_Normal.png` (OpenGL +Y), `_ORM.png` (R AO, G roughness, B
  metallic), plus `_Emissive.png` only for glowing materials. Material names start with `SP_` (e.g. `SP_PadConcrete`,
  `SP_KerbConcrete`, `SP_Paint`, `SP_Clad`, `SP_CladRust`, `SP_Trim`, `SP_Glass`, `SP_Screens`, `SP_Lights`,
  `SP_Pipes`, `SP_PropsMetal`, `SP_CrateGreen`, `SP_Inside`).
- Tileable textures with world-scale UVs (UVs may run outside 0..1) and/or trim sheets; **texel density at least
  1024 px per metre** on everything seen from 1 to 3 m; macro variation baked into the textures so 2 x 2 m slabs and
  1 m walls never show a repeat; different UV offsets per piece.
- Make every texture yourself (Blender nodes baked to images, numpy/Pillow). No downloaded textures.
- Pieces reference materials **by name**; embed the images in the GLBs too (Blender's default). The game imports the
  textures once from `textures/` by material name.
- `SP_Inside` is what broken pieces show on their fracture faces: concrete aggregate with bent rebar ends for
  concrete pieces (a second set of fracture faces may use `SP_Clad`'s back for torn steel), torn steel edge + mineral
  wool insulation + rusty inner frame for walls.

## Game rules every piece must follow (or it will not fit)
- Units metres, Blender +Z up, glTF exported with Blender's exporter at default settings (Y-up in the file).
- One cell = 1 x 1 m. One storey = 3 m. Level 0 is the ground (z 0), level 1 the control building's roof (z 3).
- **Each piece is modelled in its own local frame, origin at the centre of its footprint at ground/floor level
  (z = 0), its front / outside facing -Y.** layout.json's `blender` transform (x, y, z, rotZ about +Z, degrees) puts
  each instance in place; `size` is the footprint in cells along the piece's own X and Y.
- **Pad slabs `SP_Pad_*`** (2 x 2 cells, x and y -1..1): walking surface at **z = 0.06** (flat), the slab body down to
  z -0.30 (buried; the game's ground is z 0), chamfered 1 cm top edges, half of a 12 mm joint gap on each side (so
  neighbours make one 12 mm joint). Each `SP_Pad_ab` is the north-east quarter slab (a, b) of the pad (a, b = 0..3 out
  from the pad's middle; layout.json `slabs` gives each slab's `padXY` = its centre in metres from the pad's middle
  and its `features`). The other three quarters use the same pieces turned 90/180/270 degrees about the pad's middle,
  so **cut each slab's share of the markings and edge trim out of ONE global pattern** in pad coordinates (origin =
  pad middle, +X east, +Y north) and then move it to the slab's local frame (subtract padXY). Pattern
  (`layout.json` `markings`): ring centre-line radius 6.0 m, width 0.40 m, four arcs from 13 to 77, 103 to 167, 193
  to 257 and 283 to 347 degrees (anticlockwise from +X); cross: four bars 0.30 m wide on the +-X and +-Y axes, each
  from 0.55 m to 2.35 m out; edge: on the pad's outer rim (|x| or |y| = 8 m) a dark steel angle 0.25 m wide flush
  with the slab top, with one amber inset light (about 0.25 x 0.10 m lens, emissive) in the middle of each slab's
  outer side. Paint is 2 mm thick on top of the slab. Seen together the 64 slabs must show the picture's markings
  exactly, with no seams in the paint across slab joints. `SP_Pad_Plain_A` is an unmarked slab. Vary the stains per
  slab (each piece gets its own UV offset / stain mask), and keep the stains continuous-looking (no stain cut off
  hard at a joint).
- **Kerbs `SP_K_*`** (1 x 1 cell): the raised concrete rim of the port. Outer half of the cell (y -0.5..0): a kerb
  block whose top is at **z 0.30** with a chamfered outer edge, dropping on the outside (y = -0.5) to z -0.05 so it
  reads as the edge of a raised slab; inner half (y 0..0.5): a ramp from the kerb top down to z 0.06 (walkable).
  Ends at x = +-0.5 clean so neighbours meet. `SP_K_Edge` plain, `SP_K_Drain` with a steel slot-drain grate in the
  ramp, `SP_K_Light` with a small low square lamp box (warm light) on the kerb top, `SP_K_Corner` the outer corner
  (outside faces -Y and -X; same profile on both) with the picture's corner lamp post (concrete plinth 0.35 m square,
  0.45 m tall, steel lamp housing with a warm emissive lens).
- **Apron pieces** (1 x 1, on the game's concrete floor, top at z 0.06 at most): `SP_A_Drain` a 1 m steel trench
  drain grate set in a concrete strip; `SP_A_Mat` the dark steel grate door mat with a yellow-black hazard border
  (as in front of the picture's door).
- **Walls `SP_W_*`**: exactly **1.0 m along X (x -0.5..0.5), 3.0 m tall (z 0..3), 0.5 m thick centred
  (y -0.25..0.25)**; the outside face at y = -0.25. Exterior details (trims, pipes, conduits, frames, lights) may stand
  proud of the outside by up to 0.30 m; interior details (studs, cable trays, wall screens) up to 0.20 m inside. Ends
  at x = +-0.5 clean so neighbours meet with no gaps; the chamfered heavy panel rhythm, eave light strip (z 2.6-2.8)
  and base grime band must continue across neighbours. Inside faces: light grey painted steel panels.
  - `SP_W_Plain_A`, `SP_W_Plain_B` (weathered, rust-streaked): clad wall, B with a different panel layout.
  - `SP_W_Louvre`: a wall with a louvred vent box. `SP_W_Pipes`: wall with vertical/horizontal pipe runs and a valve.
  - `SP_W_Window`: the control room's floor-to-ceiling glass bay as in the picture: heavy angled frame posts at the
    ends (amber-trimmed), glass 20 mm thick from z 0.5 to 2.7 as a **separate object `SP_W_Window_Glass`** (the game
    draws glass apart), low sill panel below, header with the warm strip light above.
  - `SP_W_Corner`: outer corner; it occupies its cell like a wall but its OUTSIDE faces are -Y and -X (it joins a
    wall running along X to its +X side and one running along Y to its +Y side), with the picture's thick chamfered
    corner column.
  - `SP_W_Tee`: an outside wall (outside -Y) with an inside partition joining from +Y (inside face clean for it).
  - `SP_W_Inner`: the partition between the control room and the shop: both faces inside finish.
  - `SP_W_Jamb`: the wall either side of the roller doors: heavy door frame post with hazard stripes.
- **Doors** (1 x 1 cell, 3 m tall, same wall rules): the frame is the piece; the leaf is a separate object
  `<Piece>_Leaf` with its origin at its pivot. `SP_D_Main`: the picture's heavy sci-fi outer door: a deep angled frame
  with amber trim and a light over it, a light-grey steel **hinged** leaf 0.95 x 2.3 m with a porthole window and
  handle, pivot on its left edge as seen from outside, swings inward (+Y). `SP_D_Inner`: a lighter interior hinged door
  0.9 x 2.2 m. `SP_D_Roller`: a 1 m-wide segment of a ribbed steel **roller door** (the shop's two-cell door to the
  pad), leaf 2.6 m tall that lifts straight up into the header (its pivot at its bottom centre; give `move` `slide_z`
  and `distance` 2.6 in pieces.json).
- **Roof tiles `SP_F_*`** (level 1, 1 x 1, laid on top of the walls): top surface at z = 0.0 of the tile frame (the
  game places it at z 3), structure down to z -0.20 (it sits on the walls). `SP_F_Roof` steel roof plate with seams and
  a little dirt and water pooling; `SP_F_RoofEdge` the same with the chunky fascia/parapet on its outside (-Y) edge
  (0.35 m tall, overhanging the wall below by 0.10 m, eave light strip under it); `SP_F_RoofCorner` with the parapet on
  -Y and -X.
- **Props** (origin at footprint centre, bottom at z 0, front = the side a colonist works at, facing -Y):
  - `SP_P_FabBench` 3 x 1: the **aircraft fabrication bench** where flying machines are built and mended: a heavy
    steel work table 3 m long with a vice, a robotic arm, a tool board with hanging tools, a small screen, a
    welding set, parts bins, a work lamp (emissive). Height 0.95 m table, 2.2 m with the tool board at the back.
  - `SP_P_Console` 2 x 1: a control desk with three or four glowing screens (blue-green UI-like glow, no real text),
    keyboards, switches; front (-Y) is where the operator sits.
  - `SP_P_Chair` 1 x 1: an operator chair; its front (-Y) is the way the sitter faces.
  - `SP_P_ServerRack` 1 x 1 (2.1 m tall) with blinking-status LEDs (emissive), cables.
  - `SP_P_PartsRack` 1 x 1 (2.2 m): steel shelving with aircraft parts, boxes, a fan blade, cable reels.
  - `SP_P_GasBottles` 1 x 1: a rack with three tall gas bottles (as beside the picture's door), chain, regulator.
  - `SP_P_CrateLarge` 1 x 1: the picture's stacked olive-green military crates (about 0.9 x 0.7 x 1.1 m stack).
  - `SP_P_CrateSmall` 1 x 1: a grey ribbed hard case with latches and a yellow small case on it.
  - Roof props (stand on the roof at z 0 of their own frame): `SP_P_Radar` 2 x 2 (round pedestal 1.2 m, a 2.4 m
    slotted radar antenna on top, as the picture) with the antenna as **separate object `SP_P_Radar_Rotor`**, origin
    on its turning axis (it spins about +Z); `SP_P_Dish` 2 x 2 (a 1.8 m satellite dish on a yoke, tilted up);
    `SP_P_Antennas` 1 x 1 (a mast cluster up to 4.5 m with whip antennas, small dishes, a red light on top);
    `SP_P_ACUnit` 2 x 2 (the picture's twin-fan AC unit, 1.0 m tall) with each fan rotor a separate object
    `SP_P_ACUnit_Fan1`, `SP_P_ACUnit_Fan2` (origin on its axis, spins about +Z); `SP_P_Dome` 1 x 1 (a 0.8 m white
    radome on a base); `SP_P_Beacon` 1 x 1 (a small warning beacon post with an amber emissive lens).
- Every piece **watertight**, consistent outward normals, no n-gons, applied transforms (scale 1), clean UVs.
- **Pre-fractured chunks**: for every piece (except `SP_A_Mat` and roof tiles, which may have 4 simple ones) also
  build its broken version: objects `<Piece>__C01`, `<Piece>__C02`, ... (double underscore), each a closed,
  watertight, non-overlapping chunk whose origin is its own centre of mass; together they rebuild the intact piece
  exactly (same outside surface, same materials). Fracture like the real material: concrete cracks into chunky lumps
  with exposed aggregate and bent rebar (`SP_Inside`), steel sheet tears and bends along seams, structural frames snap
  into lengths, glass breaks into a few big shards, crates split along planks/edges. 5 to 12 chunks per slab, kerb or
  wall, 6 to 14 per prop. Chunks may total up to 1.6 x the intact piece's triangles. Doors: chunk the frame; the leaf
  gets its own chunks `<Piece>_Leaf__C01...`.
- **Construction stage frame**: for every piece also build `<Piece>__Frame`: what the piece looks like half built,
  in the same local frame and footprint: slabs = timber formwork edges + a steel rebar mat (no concrete yet); kerbs =
  formwork + rebar; walls/doors/roof tiles = the bare steel stud/channel frame and posts (no cladding, no glass, no
  leaf); props = the bare chassis/frame (bench legs and top frame, console frame, rack uprights, radar pedestal,
  crate pallet). The game shows `__Frame` first and then raises the finished piece around it as work goes on, so
  `__Frame` must sit INSIDE the finished piece's outer surface (it is hidden once done). 10-30 % of the piece's tris.
- Triangle budgets (intact piece; the game uses Nanite, so spend them on real detail): slab 20k, kerb 8k, wall 30k,
  window wall 30k, door 35k, roof tile 6k, bench 120k, console 60k, radar 60k, other props 15-50k.
- Materials: emissive parts get their own material (`SP_Lights`, `SP_Screens`), glass `SP_Glass` (the game makes it
  see-through by name).

## Blender
Use **Blender 5.3.1**: `C:\Program Files\Blender Foundation\Blender 5.3\blender.exe -b --factory-startup -P
<script>.py`. Check `--version` says 5.3.1 first; only if a script breaks on a 5.3 bug use Blender 5.2 for that script
and say so in the README. Keep all build scripts in `scripts/` so the kit can be remade. Build the pieces from shared
procedural generators (one generator for all slabs driven by the marking pattern, one for walls with options, and so
on) rather than 51 hand-made scripts. Render previews with **Cycles on the CPU** (another program uses the GPU), 64
to 128 samples with denoising, 1600 x 1200 unless said otherwise.

## Deliverables (in this folder)
1. `pieces/<Piece>.glb` for EVERY piece name in layout.json `pieces` (51): the intact piece object named `<Piece>`,
   its separate parts (`_Leaf`, `_Glass`, `_Rotor`, `_Fan1/2`), its `__Frame`, and all its `__Cnn` chunks (chunks
   and frame may be hidden; they must be in the file). All share the piece's origin frame.
2. `textures/` as above.
3. `pieces.json`: a list, one entry per piece: `name`, `size` (cells [x, y]), `bounds` (min/max xyz), `tris`,
   `materials`, `parts` (name, pivot [x, y, z], axis, and for doors a `motion` {`leaf`, `move` hinge_z | slide_z,
   `angle` or `distance`}), `frame` (its name and tris), `chunks` (name, `centreOfMass`, `volume_m3`, `mass_kg`
   by main material: concrete 2400, steel 7850 (hollow sheet parts by their real sheet thickness), glass 2500, wood
   600 kg/m3), `notes`.
4. Previews (from the GLBs re-imported into a fresh scene): per piece `previews/<Piece>.png` (three-quarter,
   outside), `previews/<Piece>_broken.png` (chunks pulled slightly apart), `previews/<Piece>_frame.png`; and the
   assembly previews, the WHOLE port assembled from layout.json instances, on a grass ground plane, warm late
   afternoon sun + sky: `previews/port_concept_angle.png` (**the same camera angle and framing as concept.png**, 2400 x
   2200; put it beside concept.png and compare), `previews/port_front.png`, `previews/port_pad_low.png` (low from the
   pad's south-west corner towards the building), `previews/port_control_room.png` (inside the control room looking
   out over the pad through the glass), `previews/port_shop.png` (inside the shop at the bench), `previews/port_top.png`
   (straight down, orthographic, shows the markings line up across all 64 slabs), `previews/port_night.png` (dusk,
   lights on), `previews/port_fit.png` (top view with a 14.6 m circle and a 13.5 x 11.5 m box centred on the pad in
   thin red lines: both must sit inside the slabs), `previews/port_building.png` (a third of the pieces as `__Frame`,
   a third finished, a third missing, as if under construction), `previews/port_broken.png` (a few walls, slabs and
   the radar shown as chunks fallen apart). Then `contact_sheet.jpg` LAST (the port previews + a selection of pieces,
   quality 85, max 2400 px wide).
5. `README.md`: what was made, materials, triangle counts per piece, and anything not finished or changed from this
   brief (with the reason).

## Quality loop (do it; sneed judges the result against concept.png)
After the first full set of previews, put `port_concept_angle.png` next to `concept.png` and look as a picky art
director: does it read as the same place (dark stained pad with crisp worn markings and amber edge lights, pale kerb
rim with corner lamps, the chunky dark sci-fi building with amber trims, big glowing control-room windows, pipes,
the door, crates, the roof radar/dish/antennas/AC)? Fix what reads fake or low-res (flat areas, stretched UVs, tiling,
plastic metal, missing bevels, gaps at joints and corners, paint not lining up across slabs, chunks or frames that do
not match their piece). Do at least one improvement pass, then render the previews again.
