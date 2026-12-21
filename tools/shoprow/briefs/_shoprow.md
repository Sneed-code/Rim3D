# Shop Row kit: rules for every SR_ job  [Codex Astra 6.3 HIGH]

## What the kit is for
Thalassa is a sprawl-world megacity on a hot, wet tropical coast (750 years of layers, run down, crowded, lived in).
The commonest building in its old districts (Harbourside, the Stacks) is the **shop row tenement**: 2 to 5 storeys,
6-16 m wide, shops with roller shutters on the ground floor, small flats above, rendered concrete block painted in
faded pastels, flat roofs with tanks and aerials, AC units, cables and pipes everywhere. Think real run-down tropical
Asian/Latin American shophouse streets (Hong Kong tong lau, Bangkok shophouses, Havana, Manila), NOT neon cyberpunk,
NOT any game. The game builds thousands of these from this kit with a seeded generator, so the pieces must snap
together on a strict grid, look right in any combination, and never show repetition.

## The grid (every piece obeys it exactly)
- Units metres. Blender +Z up, the building's **outside faces -Y**. One cell = 1 m. One storey = **3.0 m** (floor to floor).
- **Wall pieces** fill one cell of one storey: x -0.5..0.5, z 0..3.0, wall body y -0.125..+0.125 (0.25 m thick;
  outside face at y = -0.125, inside face at y = +0.125). Things on the face (sills, frames, mouldings, pipes) may
  stand proud of the outside face by up to 0.15 m (y down to -0.275) but never past x +-0.5, so neighbours meet with
  no gap and no overlap. Ends at x = +-0.5 are cut clean and flat (the next piece continues the surface; render and
  courses line up across the joint: block courses 0.2 m, starting at z 0).
- **Attachments** (gutters, downpipes, sills, AC units, signs, balconies, cables, grilles): origin on the wall's
  outside face plane (their y = 0 is the face; the piece sits at y < 0, out from the wall), at the point named in the
  job. The generator places them on wall faces at y = -0.125 of the wall.
- **Floor and roof pieces**: one cell x -0.5..0.5, y -0.5..0.5; their top face at z = 0 (they hang below it).
- **Free-standing props**: origin at footprint centre, bottom z 0.
- Origins exactly as stated; transforms applied; scale 1. List each piece's bounding box in `manifest.json`.

## Shared materials (the kit's budget trick: few textures, used by every piece)
Job SR_1 makes the kit's **material library** `SR_Library.blend` + `textures/`; every later SR_ job loads it
(`SR_Library.blend` is copied into its folder) and uses these materials unchanged on all its wall-like surfaces, adding
its own material only for things the library lacks (AC unit plastic, sign paint, wheelie-bin plastic...), at most 2 new
materials per job, 2048 px.
| Material | Map size | What |
|---|---|---|
| `SR_Render` | 4096 tiling every 2 m | cement render over block: painted surface, tint-masked |
| `SR_Block` | 4096 tiling every 2 m | raw grey concrete block, 0.4 x 0.2 m courses, mortar (where render has fallen off, party walls, backs) |
| `SR_Concrete` | 4096 tiling every 2 m | board-formed / precast grey-beige concrete (slab edges, piers, parapet copings, balconies) |
| `SR_Trim` | 4096 **trim sheet** | horizontal strips (each the full width, tiling along U): painted steel tube, flat steel bar, aluminium window section, steel grille bars, galvanised sheet, corrugated sheet, rusty sheet, terrazzo/tile step, PVC pipe, cast-iron pipe, cable bundle, timber board, rubber seal, bird-mess concrete edge; mouldings and small parts UV onto the matching strip |
| `SR_Glass` | 1024 | dirty glass (not tint-masked) |
| `SR_Decal` | 2048 atlas | stains to lay as separate thin decal cards or mesh-attached (rain streaks, AC drip, rust bleed, soot, black mould, damp line, poster scraps, blank sign-paper rectangles) |
Every material has `T_<Mat>_BaseColor.png`, `_Normal.png`, `_ORM.png` and one **mask** `T_<Mat>_Mask.png`:
- **R = tint**: white where paint takes the game's colour (painted render, painted steel, shutters, frames); the
  BaseColor there is a mid-light neutral grey-white with the paint's own variation, so the game multiplies a colour in.
- **G = grime**: where dirt, rain streaks and mould gather (under sills, below edges, near the foot).
- **B = edge wear**: chipped and worn edges, scratches, where hands touch.
- **A = wet** (the game's wet rule): white where rain wets the surface, black on glass/under cover.
The game also scales grime by a per-building amount (0 clean .. 1 filthy) and picks the tint from a palette, so the
same pieces look like many different buildings. Paint the BaseColor at about **grime 0.5**; masks carry the rest.

## UVs
UV0: the materials above at true scale (1024+ px per metre on render, block and concrete). UV1: a unique 0..1
layout per piece (non-overlapping) for the game's lightmap-free mask overlays. Walls in world-scale UV0 so
neighbouring cells continue the texture without seams (UV0 u = piece x + cell offset is NOT needed: the 2 m tiling
plus macro variation in the material hides it; do make UV0 seamless across x = +-0.5 for the same material).

## Variants
Common pieces come in 3 looks `_A`, `_B`, `_C` (same outline, different detail: cracks, patches, fallen render,
repairs, different fittings), so a run of 10 cells never shows a repeat. Variants must be clearly different at 10 m.

## Breakage and HP
Every piece ships pre-fractured chunks (`<Piece>__C01` ...) as the shared rules say. The game gives each piece its own
hit points; a broken piece is swapped for its chunks. Wall pieces 6-12 chunks (render and block break along courses
with render flakes, concrete into lumps with bent rebar), attachments 2-6.

## Each job delivers (beside the shared Deliver rules)
- ONE file `<Job>.glb` holding every piece and chunk as its own object, named exactly as listed.
- `manifest.json` per piece: bbox, origin rule, materials, sockets, moving parts, chunks, tris.
- `contact_sheet.jpg` showing each piece alone AND **an assembly test**: the job's pieces snapped together on the grid
  with the SR_1 walls (a 4 x 2 storey patch of facade or the right small scene), proving no gaps or overlaps.
