# Melee_Ikwa

Original static hand-weapon art for Rim3D. The forged iron leaf blade spans 0.284 m. The hardwood shaft carries rawhide and plant-fibre bindings, a forged socket and an iron butt cap. The brief's 1.2 kg is the game design target.

| Measure | Final export |
| --- | --- |
| Size in Blender (X × Y × Z) | 0.9500 × 0.0472 × 0.0936 m |
| Triangles | 4,919 / 5,000 |
| Mesh objects | 1 |
| Materials | 1 |
| UVs | UV0 |

## Parts and axes

| Node | Origin / purpose |
| --- | --- |
| `Body` | (0, 0, 0) m at the grip palm. All visible geometry uses this node. |
| `Tip` | (+0.470, 0, 0) m in `Body` space. Empty at the blade point. |

Blender is in metres with +Z up, +X toward the tip and −Y toward the weapon's right side. The blade lies in the X–Z plane. The default Blender glTF exporter writes +Y up, with the length still along +X. The scale view compares the re-imported asset with a 1.80 m reference.

## Textures

Each texture is a 2048 × 2048 PNG and is also embedded in `Melee_Ikwa.glb`.

| File | Encoding |
| --- | --- |
| `Melee_Ikwa_BaseColor.png` | sRGB surface colour |
| `Melee_Ikwa_Normal.png` | OpenGL tangent-space normals (+Y), linear |
| `Melee_Ikwa_ORM.png` | Linear R ambient occlusion, G roughness, B metallic |

For a manual Unreal material hookup, use sRGB for BaseColor and disable sRGB for Normal and ORM. Flip the green channel on the standalone OpenGL normal map if the import path expects DirectX normals.

## Previews and rebuild

`preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png` and `preview_scale.png` were rendered at 1600 × 1200 from a fresh Blender import of the GLB. `contact_sheet.jpg` collects those five views.

Run `python build_ikwa.py` with NumPy and Pillow installed. The script uses the installed Blender 5.3 Beta by default and also accepts `--blender PATH`.

The review pass added six edge nicks, brought out the forged midrib, darkened the oiled wood, and tightened the bindings against the shaft. The scale preview was reframed with both bases aligned on the studio floor.

Validation checked the triangle budget, UV0 for overlaps, node placement, embedded texture pixels, and a Blender round trip. An Unreal Editor import was outside this asset build.
