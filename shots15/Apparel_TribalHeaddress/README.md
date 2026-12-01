# Apparel_TribalHeaddress

Rim3D ceremonial headwear with a leather welt, woven plant-fibre crown, bone, seed and clay beadwork, carved bone toggles, and twelve opaque feather vanes. The two hanging bead strands sit just ahead of the ears.

## Mesh and fit

| Property | Value |
| --- | --- |
| Runtime asset | `Apparel_TribalHeaddress.glb` |
| Blender bounds (X × Y × Z) | 0.5004 × 0.2743 × 0.4052 m |
| Triangle count | 6,926 of 7,000 |
| Mesh object | `Headdress` |
| Origin | (0, 0, 0), centre of the head at ear height |
| Blender axes | +X to the wearer's left, −Y forward, +Z up |
| glTF axes | Default Blender exporter conversion, +Z forward, +Y up |
| Fit | Approximately 0.585 m inner band circumference, checked on a MakeHuman base reference scaled to 1.80 m |
| Feather rise | Approximately 0.30 m above the brow band centreline |
| Material and UVs | One opaque material, one non-overlapping UV0 set |
| Rig and moving parts | Static, one mesh object with unit scale |

The ground-item placement uses the same ear-height pivot as the wearable.

## Textures

All maps are original procedural 2048 × 2048 RGB PNGs, supplied loose and embedded in the GLB.

| File | Encoding and use |
| --- | --- |
| `Apparel_TribalHeaddress_BaseColor.png` | sRGB material colour with pigment variation and wear |
| `Apparel_TribalHeaddress_Normal.png` | Linear tangent-space normal, OpenGL +Y |
| `Apparel_TribalHeaddress_ORM.png` | Linear, R ambient occlusion, G roughness, B metallic |

## Previews

- `preview_front.png`, `preview_side.png`, `preview_34.png` and `preview_close.png` show the isolated asset.
- `preview_scale.png` shows the headdress on the grey 1.80 m reference. `preview_head.png` pairs front and side fit views.
- `contact_sheet.jpg` presents the five main views in two rows of three cells at 2400 × 1200, JPEG quality 85.

Each PNG is 1600 × 1200. The scenes use the re-imported GLB in Blender 5.3 Beta with Cycles and OptiX on the RTX 5080.

## Review and rebuild

The first render showed angular artifacts where the feather surfaces crossed, scalp clipping behind the band, and washed-out colours. The improvement pass aligned the front and rear vane triangulation, separated adjacent feathers in depth, eased the back of the band, and reshaped the crown. It also added stitches and quill lashings, sharpened the feather damage and weave detail, and adjusted the pigments and studio exposure.

The final GLB was checked for UV overlap, outward winding, the triangle budget, and pixel matches between embedded and loose texture maps. The final fit was inspected from the front and side. Unreal Engine import and gameplay attachment were outside this Blender verification.

Run `python run_pipeline.py` in this folder to regenerate the GLB, maps, and previews. It uses Blender 5.3 Beta (override with `--blender PATH`) and Python with Pillow. `build_headdress.py` builds the mesh and exports the GLB, `paint_atlas.py` generates the maps using Blender's NumPy, and `render_previews.py` and `compose_previews.py` render and assemble the previews.

The MakeHuman base mesh in `source/makehuman_base.obj` is used for fit and preview renders under CC0 1.0. [Pinned MakeHuman source](https://github.com/makehumancommunity/makehuman/blob/a8bc2d54ff0ac92e78ff71431b1023eda42bf482/makehuman/data/3dobjs/base.obj) · [MakeHuman asset license](https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.md#c-the-license-for-the-bundled-assets)
