# WallKit_Steel

Modular riveted wall parts for Rim3D. The GLB contains nine independent mesh nodes, a single material and all three atlas images. No ground plane, camera, figure or assembled walls are in the asset. Each mesh has unit scale, a nominal-centre pivot and a display translation along X. Discard that translation when instancing.

[Contact sheet](contact_sheet.jpg) · [Parts](preview_pieces.png) · [Front](preview_wall.png) · [High three-quarter](preview_wall_34.png) · [Inside](preview_inside.png) · [600 mm detail](preview_close.png) · [End and corner](preview_end.png)

## Parts

Dimensions below use Blender X × Y × Z in metres. X follows the run, Y goes through it and Z points up. The outer sheet surface faces −Y. The GLB uses standard glTF Y up. `kit.json` contains the measured bounds before rounding for display. Use **nominal** dimensions to lay out walls. Actual bounds include bent corners, welds, rivet crowns and the projecting anchor shoe.

| Mesh | Nominal | Actual | Triangles | Limit |
|---|---|---|---:|---:|
| Sheet_1_A | 1 × .02 × 3 | .99960 × .03144 × 2.99922 | 33,142 | 40,000 |
| Sheet_1_B | 1 × .02 × 3 | .99951 × .03037 × 2.99925 | 30,156 | 40,000 |
| Sheet_2_A | 2 × .02 × 3 | 1.99944 × .03189 × 2.99919 | 50,616 | 60,000 |
| Sheet_2_B | 2 × .02 × 3 | 1.99954 × .03091 × 2.99924 | 52,138 | 60,000 |
| Sheet_3_A | 3 × .02 × 3 | 2.99958 × .03191 × 2.99924 | 72,726 | 80,000 |
| Sheet_3_B | 3 × .02 × 3 | 2.99961 × .03118 × 2.99923 | 69,940 | 80,000 |
| Post | .05 × .05 × 3 | .12000 × .08400 × 3 | 3,264 | 6,000 |
| Rail | 1 × .05 × .05 | 1 × .05443 × .05 | 992 | 3,000 |
| CornerAngle | .08 × .08 × 3 | .08564 × .08560 × 3 | 3,932 | 8,000 |

## Assembly

- The example uses a free-standing 1 m B panel, two 2 m panels (A then B) and a single 3 m A return. The steel-specific L layout supersedes the masonry T. The 250 mm collision envelope remains a game-side setting.
- With the outer plate plane at Y = 0, put the sheet centre at +10 mm and the frame centres at +45 mm. The nominal plate is 20 mm thick. Place the 3 m pieces at 1.5 m above each floor. Repeat floors at 3 m.
- Use 1 m post centres and a common post behind a butt joint. Inset the free-end post axis by 25 mm and allow one shared post at the corner. Fit each rail between post faces, scaling along X only. Rail centre heights are 50, 1000, 2000 and 2950 mm. The mesh retains four tails when scaled, so one rail per bay preserves the intended pitch.
- The angle has 80 mm legs and a 6 mm web. Viewed from above its outer heel is at (+40,+40) mm and the legs run toward −X and −Y. The demo turns the angle −90° around Z for a right-hand return. See `run()` in `render.py` for the exact clearances.
- Fasteners, patches and the plate or section they belong to form one named object. Attached details use closed shells seated against or slightly into the parent surface. They are intended for render meshes and piece-level destruction. The peened tails on a shared post represent a common fastener line between the two edge rows.

## Surface

All textures were synthesized locally. `WallKit_Steel` uses three 4096 × 4096 PNGs embedded byte-for-byte in the GLB and also included loose.

| Map | Interpretation |
|---|---|
| WallKit_Steel_BaseColor.png | sRGB pigment and metal colour, without baked lighting or AO |
| WallKit_Steel_Normal.png | Linear tangent-space OpenGL +Y, derived from relief heights in mm |
| WallKit_Steel_ORM.png | Linear R ambient occlusion, G roughness, B metallic |

Preserve **repeat addressing**, UV0 and the linear **COLOR_0** multiplier. Full-precision UVs are recommended. The atlas uses 2,016 pixels per metre on plate faces. A 3 m plate alone has 18 m² of broad faces. At 2,000 px/m a 4K texture can hold only 4.19 m² of unique surface. Whole-tile UV offsets keep charts disjoint within each mesh while allowing the material to reuse texels. The UVs extend outside 0–1 and are unsuitable as a unique lightmap unwrap. Some fine motifs recur. The vertex colours carry panel-specific rain tracks, heat marks, sun fading and differences in tone.

A panels retain olive finish and oxide-red primer. B panels and the inner skins show broken blue-grey scale. Separate height, pigment, roughness and exposed-metal masks give polished scores, pitting, scratches, handling marks and flaky oxides different responses to light. Rain starts at the fixing grid. A waterline, mineral traces, green films and darker wet scale collect at the foot. Rolled crowns, peened tails, rounded tube walls (4.5 mm), bolt washers, nuts, cut-edge variation, turned corners, impact dimples, weld ripples and droplets are geometry. Three panels carry a welded doubler.

## Rebuild and checks

From this folder on Windows, use Python with NumPy, OpenCV and Pillow and the installed Blender 5.3.1. The following command regenerates the named outputs in place.

```powershell
python -B run.py patina build render sheet verify
```

`layout.py` defines atlas regions and fixing heights. The runner redirects job output to `_work`, suppresses helper windows and runs each Blender stage with `-b --factory-startup -P`. Only the render stage uses OptiX. It starts with an empty scene and imports the finished binary. Cycles uses AgX, a warm sun and sky fill. The end view pairs two rendered details, one of the termination and one of the angle. The JPEG combines all six images in two columns and three rows at quality 85.

`build.py` checks manifold edges, face area and budgets before export. `verify.py` reads the GLB buffers independently, compares the embedded PNGs with the source maps, checks bounds, triangle counts, vertex attributes, edge pairing, signed shell volumes and UV triangle intersections, and checks the image dimensions. The asset was tested through Blender re-import and Cycles. Unreal import, collision setup and in-game destruction were not tested here.

## Review pass

The first complete set showed conspicuous orange repeats, rail streaks displaced from several heads and poor separation between frame and skin. The revision limits the larger rust blooms to water sources and edges, removes distortion around the rivets, adds local runoff at mesh level, reduces the harsh relief on scale and raises the neutral sky fill. The original contact proof and close-up are in `_work/first_pass.jpg` and `_work/first_close.png`.

