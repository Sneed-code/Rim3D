# Apparel_HatTop

An original graphite silk-plush top hat with a tall crown, a curled and bound brim, a stitched silk band, and a recessed satin lining with a sweatband. The neutral exterior supports material tinting in Rim3D.

| Metric | Final value |
| --- | --- |
| Blender bounds (X × Y × Z) | 0.2980 × 0.3260 × 0.1636 m |
| Inner opening (X × Y) | 0.170 × 0.200 m |
| Crown height above the brim | Approximately 0.155 m |
| Triangle count | 3,920 of 4,000 |
| Materials | 1 |
| UV layout | One non-overlapping UV0 atlas |

`Apparel_HatTop.glb` contains one mesh object named `Hat`. Its pivot is the center of the wearer's head at ear height, with translation and rotation zero and scale one. The Blender scene uses metres with +Z up and −Y facing the wearer’s front. The default glTF conversion places up along +Y and front along +Z. In Blender coordinates the lowest point is 0.0875 m above the head pivot. Offset the pivot down by that amount when placing the hat on a floor.

## Textures

All three 2048 × 2048 PNGs are procedural and embedded in the GLB. Base color contains cloth, stitching, and dust reflectance. Occlusion is stored separately in ORM.

| File | Encoding |
| --- | --- |
| `Apparel_HatTop_BaseColor.png` | sRGB |
| `Apparel_HatTop_Normal.png` | Linear tangent-space OpenGL (+Y) |
| `Apparel_HatTop_ORM.png` | Linear packed texture. R = ambient occlusion, G = roughness, B = metallic. The fabrics are dielectric. |

## Previews and review

The six 1600 × 1200 previews were rendered in Cycles after re-importing the GLB into an empty Blender scene. `preview_front.png`, `preview_side.png`, and `preview_34.png` show the silhouette. `preview_close.png` pairs the band and stitchwork with a view into the lining. `preview_scale.png` shows the hat on a 1.8 m grey mannequin. `preview_head.png` pairs front and side fit views. `contact_sheet.jpg` contains all six in two rows and three columns at 2314 × 1172, JPEG quality 85.

The first review showed silvery highlights and an overly uniform crown. The final pass softened the specular response, broke up the nap with irregular fiber variation and localized dust, refined the crown dents, and made the ribbon stitching more visible. I reviewed the final silhouette, close-up construction, and head fit from the re-imported asset.

## Rebuild and verification

Run `python -B build_asset.py` from this folder with NumPy, Pillow, and Blender 5.x. The script calls `hat_blender.py` in two clean headless Blender processes. Pass `--blender PATH` to use a different Blender executable or `--review` to render a lower-resolution comparison in `.review`.

Verified the watertight triangulated shell, outward winding, UV0, default glTF axes and scale, and all three embedded texture images against the loose PNGs. Head fit used a procedural mannequin based on the brief's measurements. Fit against the actual MakeHuman mesh and import into the Rim3D Unreal project remain unverified.
