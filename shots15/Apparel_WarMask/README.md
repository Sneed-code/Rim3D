# Apparel_WarMask

A carved hardwood face mask with worn red ochre and white clay paint, open eye and mouth sockets, carved teeth, bone tusks and beads, and fibre ties that lash barred feathers to the temples. The hairline and ears remain exposed.

## Runtime asset

| Property | Value |
| --- | --- |
| File | `Apparel_WarMask.glb` |
| Dimensions, Blender X × Y × Z | 0.186044 × 0.292333 × 0.236520 m, including the tied rear cord |
| Triangle count | 4,883 |
| Mesh | `Mask`, with all fixed details joined into one mesh object |
| Origin and attachment pivot | `(0, 0, 0)`, at the centre of the head at ear height |
| Transform | Scale `(1, 1, 1)`, with garment dimensions in metres |
| Axes | Blender +Z up and −Y forward. Blender's default glTF export converts to +Y up and +Z forward. |
| Material and UVs | One PBR material and one verified non-overlapping UV0 atlas |
| Rig | None |

The fit was checked on the MakeHuman base scaled to 1.80 m. The head circumference is about 57 cm at the upper forehead. The eye surface is about 9 cm forward of the ear line. The shell's inner clearance at the sampled forehead, cheek, and jaw points is about 4–14 mm, with more room in the carved nose recess. The final mesh had zero triangle intersections with the reference skin. The back tie is sculpted in its worn position. For ground placement, apply a placement transform to the same head pivot.

## Textures

All three textures are 2048 × 2048 PNGs. The GLB embeds the same pixel data as the standalone files.

| File | Interpretation |
| --- | --- |
| `Apparel_WarMask_BaseColor.png` | sRGB pigment and material colour, free of baked lighting, shadows, and ambient occlusion |
| `Apparel_WarMask_Normal.png` | Linear tangent-space normal, OpenGL +Y |
| `Apparel_WarMask_ORM.png` | Linear packed map. R is ambient occlusion, G is roughness, and B is metallic. B is zero for these materials. |

## Previews

`preview_front.png`, `preview_side.png`, `preview_34.png`, and `preview_close.png` show the re-imported GLB in a neutral gray studio. `preview_scale.png` shows it worn on the 1.80 m gray MakeHuman mannequin. `preview_head.png` pairs the front and side fit views. Each PNG is 1600 × 1200. `contact_sheet.jpg` puts the five standard views and the head panel in a 2388 × 1206 grid at JPEG quality 85.

## Review and rebuild

The first full render showed hooked feather tips, pinching at the outer eye corners, a rear tie intersecting the head, and a cropped side fit panel. The improvement pass corrected feather curvature and shading, refined the eye rims and shell triangulation, rerouted the rear tie, and reframed the fit panel. It also strengthened wood grain and pigment wear and removed 79 fully buried attachment triangles. The finished GLB was re-imported into a fresh Blender scene and all angles were rendered in Cycles on the RTX 5080.

Run `python run_build.py all` with NumPy and Pillow installed in system Python. The runner defaults to the installed Blender 5.3 Beta and accepts `--blender PATH` for another Blender 5.x executable. It rebuilds the mesh, paints the atlases, exports the GLB, renders the previews, and checks the binary and images. Run `python validate_asset.py` to check the existing delivery.

The mask geometry and textures are original and procedural. `makehuman_reference.obj` is the CC0 MakeHuman base used only for fitting and studio previews. [Pinned MakeHuman reference](https://github.com/makehumancommunity/makehuman/blob/a8bc2d54ff0ac92e78ff71431b1023eda42bf482/makehuman/data/3dobjs/base.obj) · [MakeHuman asset license](https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.md)

All files requested in the brief are complete. Verification covered GLB structure, mesh and texture data, fit, and the Blender round trip. UE import and runtime behaviour remain unverified.
