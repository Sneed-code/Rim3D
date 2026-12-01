# Apparel_Blindfold

A worn off-white cotton blindfold for Rim3D. The band is 60 mm wide across the face and gathers over the ears and into the back knot. It has two uneven tails, folded and stitched edges, and a few loose threads at each cut end. The base colour is suitable for an in-game stuff tint.

## Mesh and fit

| Property | Value |
| --- | --- |
| Worn bounds (Blender X × Y × Z) | 0.1795 × 0.2651 × 0.1563 m |
| Ground bounds (Blender X × Y × Z) | 0.2501 × 0.2885 × 0.0246 m |
| Triangle count | 1,856 |
| Mesh object | `Blindfold` |
| Origin and pivot | Head centre at ear height, local (0, 0, 0) |
| Blender axes | +Z up, face toward −Y, metres |
| GLB axes | Default Blender glTF export, +Y up, face toward +Z, metres |
| Material and UVs | `Cotton`, one non-overlapping UV0 set |
| Rig | None |

The asset defaults to the worn shape. Set `Ground_Loose_Loop` to 1 for the flat drop pose, with its base at Z = 0 in Blender. The two poses share the same pivot and material.

Fitted to the MakeHuman HM08 base scaled to 1.80 m, with a measured head perimeter of 57.8 cm just above the ears. Median clearance from the inner band vertices to the head is 5.5 mm. The fabric bridges the eye sockets and nasal bridge, where clearance varies. The final worn mesh had zero triangle intersections with the reference head.

## Texture files

All three procedural maps are 1024 × 1024 PNGs and are embedded in `Apparel_Blindfold.glb`.

| File | Use |
| --- | --- |
| `Apparel_Blindfold_BaseColor.png` | sRGB cotton colour, fibre variation and wear. Lighting, shadows and ambient occlusion are excluded from this map. |
| `Apparel_Blindfold_Normal.png` | Linear OpenGL +Y tangent-space normal. Use the appropriate green-channel convention for the destination engine. |
| `Apparel_Blindfold_ORM.png` | Linear packed map with occlusion in red, roughness in green and metallic in blue. |

## Previews and review

The 1600 × 1200 previews were rendered in Cycles on the RTX 5080 from a fresh GLB import. `preview_front.png`, `preview_side.png`, `preview_34.png` and `preview_close.png` show the garment. `preview_scale.png` shows the full 1.80 m grey figure wearing it. `preview_head.png` shows front and side head fit. `contact_sheet.jpg` contains all six previews in a two-row, three-column grid, at 2400 × 1360 and JPEG quality 85.

The first worn render showed fabric dipping into the eye sockets, a sharp rise over the ears, and a knot that looked too open. The revision bridges the face with a smoother curve, eases and tapers the band over the ears, tightens the knot wrap, and adds fibre fray and more visible wear. The ground loop was also flattened after reviewing its re-import.

The delivery includes the finished asset and both poses. Verification covered GLB structure, UV overlap, texture embedding, geometry fit and Blender re-import. Unreal project import and runtime integration were outside the brief.

## Rebuild and inspect

Open `Apparel_Blindfold.blend` with the Blender 5.3 Beta Open handler for editable geometry, packed textures and the pose slider.

From this folder, run `python -B run_build.py` with NumPy and Pillow installed. This launches the installed Blender 5.3 Beta headlessly, paints the maps, exports the mesh, re-imports it for renders, and assembles both presentation plates. Set `BLENDER_EXE` to override the Blender path. The build sources are `run_build.py`, `build_blindfold.py`, `paint_cloth.py` and `cloth_atlas.py`.

The reference-only `makehuman_hm08_reference.npz` contains the body vertex positions and faces from the CC0 MakeHuman HM08 base mesh. The mannequin appears in the fit renders. The shipped GLB and Blender scene contain the authored cotton asset. [Source mesh](https://github.com/makehumancommunity/makehuman/blob/master/makehuman/data/3dobjs/base.obj) · [MakeHuman asset license](https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.md#c-the-license-for-the-bundled-assets)
