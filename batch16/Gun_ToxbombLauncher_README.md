# Gun_ToxbombLauncher

Original Rim3D prop with a hinged breech, folding ladder sight, padded skeleton stock, and a six-round carousel. The surface finish combines weathered olive paint, oxidized gunmetal, worn rubber, and yellow-green residue around the muzzle and carousel.

## Asset specifications

- **File** [Gun_ToxbombLauncher.glb](Gun_ToxbombLauncher.glb) (glTF 2.0 binary)
- **Blender bounds (X × Y × Z)** 0.950000 × 0.203368 × 0.435030 m
- **Triangles** 15,897 of 16,000
- **Material** One shared PBR material, one non-overlapping UV0 atlas, and three embedded 2048 × 2048 maps
- **Axes** Metres. In Blender, +X points out of the muzzle, +Z is up, and −Y is the asset’s right side. The origin is at the firing-hand grip index. The default glTF export is Y-up, so Blender `(x, y, z)` maps to glTF `(x, z, −y)`.

## Parts and attachment points

Coordinates are in metres in the Blender coordinate system. Mesh scales are `(1, 1, 1)`.

| Node | Type | Origin (X, Y, Z) | Function | Triangles |
| --- | --- | --- | --- | ---: |
| `Body` | Mesh | `(0, 0, 0)` | Firing-hand reference and main assembly. The breech and ladder sight are posed on this mesh. | 9,045 |
| `Cylinder` | Mesh | `(0.209, 0, −0.074)` | Six-round carousel. The origin lies on its local X rotation axis. | 6,624 |
| `Trigger` | Mesh | `(0.049, 0, −0.023)` | Trigger bow with a local Y pivot. | 228 |
| `Muzzle` | Empty | `(0.575, 0, 0.104)` | Center of the tube mouth. | |
| `SupportGrip` | Empty | `(0.423, 0, −0.125)` | Palm placement on the front grip. | |

## Textures

The standalone PNGs are byte-identical to the embedded maps. All textures were authored procedurally for this asset.

| File | Space | Channels |
| --- | --- | --- |
| [Gun_ToxbombLauncher_BaseColor.png](Gun_ToxbombLauncher_BaseColor.png) | sRGB | Pigment, wear, residue and markings. |
| [Gun_ToxbombLauncher_Normal.png](Gun_ToxbombLauncher_Normal.png) | Linear | Tangent-space normal, OpenGL +Y. |
| [Gun_ToxbombLauncher_ORM.png](Gun_ToxbombLauncher_ORM.png) | Linear | Red ambient occlusion, green roughness, blue metallic. |

## Review renders

The five 1600 × 1200 PNGs were rendered in Cycles on the RTX 5080 from a fresh import of the delivered GLB. [contact_sheet.jpg](contact_sheet.jpg) collects the five views in a 2400 × 1320 JPEG at quality 85.

- [Front](preview_front.png)
- [Right side](preview_side.png)
- [Three-quarter](preview_34.png)
- [Detail](preview_close.png)
- [Scale with 1.80 m silhouette](preview_scale.png)

The first proof exposed a trigger hidden by the grip, a mount visible inside the muzzle, undifferentiated pale finishes, and an overly coarse metal surface. The revision moved the trigger forward into a revised guard, cleared the muzzle recess, refined the metal relief, strengthened the olive and rubber tones, smoothed the cartridge noses, and adjusted the studio framing.

## Rebuild and validation

Run `python run_blender.py all` in this folder with Blender 5.x and Python with Pillow. The [runner](run_blender.py) uses the installed Blender 5.3 Beta on the build machine. Set `RIM3D_BLENDER` to use another Blender 5.x executable. [build_asset.py](build_asset.py) stores the model, UV, texture, export, and studio render steps.

Blender re-import verified the five nodes, pivots, scale, nondegenerate triangles and material count. A binary geometry audit checked triangle winding and found zero UV0 interior intersections. The file audit verified the texture payloads and image dimensions. Unreal Engine 5.8 integration remains unverified.
