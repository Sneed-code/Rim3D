# Apparel_Gunlink

An original Rim3D targeting headset with a swept rear band, a gold-inlaid ivory ceramic earpiece, dark chrome hinge hardware, and an amethyst-coated monocle with a violet indicator. The headset is in its deployed position.

| Property | Final asset |
| --- | --- |
| Blender bounds, X × Y × Z | 0.173923 × 0.203136 × 0.102887 m |
| glTF bounds, X × Y × Z | 0.173923 × 0.102887 × 0.203136 m |
| Mesh and pivot | `Gunlink`, origin `(0, 0, 0)` at the center of the head at ear height |
| Geometry | 5,800 triangles, one closed outward shell, unit scale |
| UVs | One non-overlapping `UV0` atlas |
| Materials | Alloy and ceramic, coated optic, violet indicator |

Blender uses metres with **+Z up**, **−Y toward the face**, and **−X on the wearer’s right**. The default Blender glTF exporter converts those axes to **+Y up**, **+Z toward the face**, and **−X on the wearer’s right**. The hinge joints are modeled into the static mesh. Ground pickup placement uses the same head-origin pivot.

The fit was checked against the MakeHuman base mesh scaled to 1.80 m. Its head measures 0.587 m around a horizontal section 45 mm above the ear line, and its eye centers are about 89 mm forward of that line. The deployed optic has approximately 4.8 mm minimum front-axis clearance in the Blender fit check. The measured depth is 20.3 cm because the deployed monocle clears the brow and the rear band follows the skull. The nominal brief depth was 17 cm.

## Delivery

- [Apparel_Gunlink.glb](Apparel_Gunlink.glb) is the game asset with three embedded textures.
- [Apparel_Gunlink.blend](Apparel_Gunlink.blend) is the editable native file with packed textures. In Codex, select the file and choose **Open in → Blender 5.3 Beta**.
- [Contact sheet](contact_sheet.jpg) is a 2-column by 3-row grid, 2,200 px wide, saved at JPEG quality 85.
- [Front](preview_front.png), [side](preview_side.png), [three-quarter](preview_34.png), [detail](preview_close.png), [1.80 m scale](preview_scale.png), and [front and side head fit](preview_head.png) were rendered from a fresh GLB import in Cycles on the RTX 5080. Each preview is 1,600 × 1,200 px.

| Texture | Encoding | Contents |
| --- | --- | --- |
| [Apparel_Gunlink_BaseColor.png](Apparel_Gunlink_BaseColor.png) | 2048 × 2048, sRGB | Procedural color and wear with no baked lighting, shadows, or AO |
| [Apparel_Gunlink_Normal.png](Apparel_Gunlink_Normal.png) | 2048 × 2048, linear | OpenGL +Y tangent-space relief for engraving, screw slots, seams, knurling, and scratches |
| [Apparel_Gunlink_ORM.png](Apparel_Gunlink_ORM.png) | 2048 × 2048, linear | Red ambient occlusion, green roughness, blue metallic |

The optic uses `KHR_materials_transmission` and `KHR_materials_ior`. The dot uses a glTF emissive factor. All brief files are present. Unreal Engine 5.8 import and material appearance remain unverified.

## Review and rebuild

The first full render revealed that the brow clipped the bezel, the studio exposure hid the engraving, and the band had irregular curvature. The final pass moved the optic forward, smoothed the band, reseated its pod joint, and increased engraved relief and wear detail. The assembled exterior was welded to remove internal mating faces. The final GLB passed triangle budget, winding, UV overlap, texture integrity, and fresh Blender import checks.

Run from this folder with Python, NumPy, Pillow, and Blender 5.x. `GUNLINK_BLENDER` can override the installed Blender 5.3 Beta executable path used by the headless launcher.

```powershell
python source/run_blender.py build layout 2
python source/textures.py 2
python source/run_blender.py build export 2
python source/run_blender.py preview 2
python source/contact_sheet.py
python source/validate.py
```

`source/makehuman_base.obj` is the preview and fit reference. The MakeHuman project released its base mesh under CC0 1.0. [Pinned source OBJ](https://github.com/makehumancommunity/makehuman/blob/a8bc2d54ff0ac92e78ff71431b1023eda42bf482/makehuman/data/3dobjs/base.obj) · [MakeHuman asset license](https://github.com/makehumancommunity/makehuman/blob/a8bc2d54ff0ac92e78ff71431b1023eda42bf482/LICENSE.ASSETS.md)
