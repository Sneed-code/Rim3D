# Apparel_PsychicFoilHelmet

A handmade psychic shielding cap for Rim3D. Hammered foil is riveted over a padded fabric liner. The cap has twin copper crown loops, two wire-mesh panels, repair tape, short leads, a rolled frayed binding, and an adjustable webbing strap modeled in its worn position.

## Mesh and fit

| Property | Delivered value |
| --- | --- |
| Blender size X × Y × Z | 0.206156 × 0.244260 × 0.273619 m, including the strap |
| Geometry | 3,912 triangles, 3,333 exported glTF vertices |
| Material | One, with a non-overlapping UV0 atlas |
| Mesh part | `Helmet`, a single rigid mesh with the chin strap and hardware attached |
| Pivot | At (0, 0, 0), centred in the head at ear height |
| Blender axes | Z up, front −Y, metres, scale (1, 1, 1) |
| GLB axes | Default Blender glTF Y-up conversion, front +Z, metres |
| Rig | None |

The cap was fitted to a 1.80 m MakeHuman base reference with a 57.6 cm head circumference measured at brow height. The final Blender BVH check found no surface intersections with the reference at the worn position. Use the same ear-height pivot for attachment or offset the mesh using the ground-item placement transform. The reference mesh is used in the worn previews only. [MakeHuman base mesh](https://github.com/makehumancommunity/makehuman/blob/master/makehuman/data/3dobjs/base.obj) · [CC0 asset license](https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.md#c-the-license-for-the-bundled-assets)

## Files

- `Apparel_PsychicFoilHelmet.glb` — Binary glTF with all three maps embedded.
- `Apparel_PsychicFoilHelmet_BaseColor.png` — sRGB colour, with separate lighting and occlusion.
- `Apparel_PsychicFoilHelmet_Normal.png` — OpenGL tangent-space normal, +Y.
- `Apparel_PsychicFoilHelmet_ORM.png` — Linear packed map with ambient occlusion in R, roughness in G, and metallic in B.

The three 2048 × 2048 textures were generated procedurally for this helmet. They match the embedded maps pixel for pixel.

| Preview | View |
| --- | --- |
| `preview_front.png` | Front silhouette and strap |
| `preview_side.png` | Profile, mesh panel, and buckle |
| `preview_34.png` | Three-quarter above-front view |
| `preview_close.png` | Foil folds, copper, wire mesh, and stitching |
| `preview_scale.png` | Helmet on the full 1.80 m grey reference |
| `preview_head.png` | Helmet on the reference head |
| `contact_sheet.jpg` | Six views in a 2-row × 3-column grid, 2400 × 1264 px, JPEG quality 85 |

All six 1600 × 1200 previews were rendered in Cycles after reimporting the GLB into a fresh Blender 5.3 Beta scene.

## Review and verification

The initial views exposed harsh highlights, an overly sharp strap join under the chin, compact framing, and small liner contacts with the reference. The revision softened the studio highlights, added grime and burnish along the foil overlaps, rounded the continuous strap, and adjusted the cap and liner for clearance. It added coil retainers, remapped worn fastener slots, and seated the leads against the fasteners and crown loops. The final GLB passed the triangle budget, face winding, UV0 overlap, and embedded texture checks.

All brief deliverables are present. Import and attachment inside the Unreal project remain unverified.

## Rebuild

Run from this folder with Python, NumPy, Pillow, and Blender 5.3 Beta. The launcher uses the installed Blender by default. Set `RIM3D_BLENDER` to override it. For the two worn previews, set `MAKEHUMAN_BASE_OBJ` if the MakeHuman base OBJ is in a different location from the shared model library path in `render_previews.py`.

```powershell
python make_textures.py
python run_blender.py build_helmet.py
python run_blender.py render_previews.py
python make_textures.py --sheet .
python verify_asset.py
```
