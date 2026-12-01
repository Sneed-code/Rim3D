# Apparel_Crown

An original high noble’s crown for Rim3D, with eight cast palm-frond points, a repoussé vine band, eight raised emerald-green and deep-red cabochons, 32 rim pearls, and a charcoal velvet cap.

## Mesh and fit

| Property | Value |
|---|---|
| Deliverable | `Apparel_Crown.glb`, with three embedded PNG textures |
| Blender bounds (X × Y × Z) | 0.200862 × 0.244205 × 0.110000 m |
| Triangles | 8,720 of 9,000 |
| Material slots | 1 |
| UVs | 84 unique islands in UV0 |
| Inner rim circumference | 0.5828 m |
| Part | `Crown`, the complete rigid wearable |
| Pivot | Head centre at ear height, `(0, 0, 0)` |
| Blender axes | +Z up, face toward −Y |
| glTF axes | Default Blender export in metres, +Y up and face toward +Z |
| Ground placement | Set the pivot 0.0438 m above the placement surface in Blender space |

The fit previews use the MakeHuman hm08 base mesh scaled to exactly 1.8 m before adding the crown. The scalp is calibrated to 0.569 m around the bearing line. The visible eye line sits about 0.09 m forward of the origin and about 0.12 m above the chin. The crown has one object with identity transforms and no rig.

## Textures

| File | Resolution | Interpretation |
|---|---|---|
| `Apparel_Crown_BaseColor.png` | 2048 × 2048 | sRGB material colour |
| `Apparel_Crown_Normal.png` | 2048 × 2048 | Linear tangent-space normal, OpenGL +Y |
| `Apparel_Crown_ORM.png` | 2048 × 2048 | Linear data with occlusion in R, roughness in G, and metallic in B |

All three maps are procedural. Surface relief, cast dents, tool marks, and fabric grain are in the normal map. Grime affects material colour and roughness. Ambient occlusion occupies the dedicated ORM channel.

## Previews and revision

The final previews were rendered in Cycles from the exported GLB after importing it into an empty Blender 5.3 Beta scene. Each PNG is 1600 × 1200. The head study combines equal-size front and profile panels.

- `preview_front.png`, `preview_side.png`, and `preview_34.png` show the unmounted crown.
- `preview_close.png` shows the frond relief, bezel work, and pearls.
- `preview_scale.png` shows the crown on the 1.8 m mannequin.
- `preview_head.png` shows front and profile close-ups on the same head.
- `contact_sheet.jpg` places the six previews in a 3-column, 2-row grid at 2400 px wide and JPEG quality 85.

The first render set showed washed-out gold, pale fabric, and ridges in the cabochon reflections. The revised asset uses deeper frond engraving, a darker velvet weave, shaped oval cabochons with planar-projected inclusions, and cleaner pearl profiles. Lower studio fill brought back the gold’s form and the green and red stone colours. The final GLB passed checks for triangle winding, UV overlap, and exact pixel matches between its embedded textures and the standalone PNGs.

## Rebuild

Use Blender 5.x, and Python with NumPy and Pillow. The launcher uses the installed Blender 5.3 Beta on the authoring PC and can take another Blender executable through `APPAREL_CROWN_BLENDER`.

```powershell
python source/run_blender.py build_crown.py
python source/run_blender.py source/render_previews.py
python source/finish_previews.py
python source/verify_crown.py
```

The bundled reference mesh under `source/` is the [CC0 MakeHuman hm08 base mesh](https://github.com/makehumancommunity/makehuman/blob/a8bc2d54ff0ac92e78ff71431b1023eda42bf482/makehuman/data/3dobjs/base.obj). It is used to shape and display the fit and is absent from the GLB. [MakeHuman asset license](https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.md)

## Status

All requested files are complete. The delivered GLB was verified in Blender 5.3 Beta. Unreal Engine 5.8 integration remains unverified.
