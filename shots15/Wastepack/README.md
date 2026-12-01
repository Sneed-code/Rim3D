# Wastepack

A sealed bundle of industrial waste for Rim3D. Two ratchet straps cinch the lumpy plastic wrap. A generic corrosive-material panel identifies the contents, and a small olive-green stain spreads from the lower heat-welded seam.

## Asset

| Property | Value |
| --- | --- |
| File | `Wastepack.glb` |
| Dimensions in Blender X × Y × Z | 0.551 × 0.408 × 0.346 m |
| Triangle count | 2,912 |
| Mesh object | `Pack` |
| Pivot | Bottom centre at (0, 0, 0). The pack, straps and buckles are fixed in one mesh. |
| Units and orientation | Metres. Blender uses +Z up and −Y forward. The default glTF export uses +Y up and +Z forward. |
| UVs and materials | One non-overlapping UV0 and one opaque PBR material. |
| Rig | None |

## Texture maps

All maps are procedurally authored at 2048 × 2048 and embedded in the GLB. The PNGs are also supplied separately.

| File | Interpretation |
| --- | --- |
| `Wastepack_BaseColor.png` | sRGB pigment, printed markings, wear and dirt. Scene lighting, shadows and AO are excluded. |
| `Wastepack_Normal.png` | Linear tangent-space normal, OpenGL +Y. |
| `Wastepack_ORM.png` | Linear packed map. Red is ambient occlusion, green is roughness, and blue is metallic. |

## Studio renders

| File | View |
| --- | --- |
| `preview_front.png` | Front, showing the hazard panel and both ratchets. |
| `preview_side.png` | Right side, showing the wrapped silhouette and continuous seam. |
| `preview_34.png` | Elevated front three-quarter. |
| `preview_close.png` | Close-up of the right ratchet, weld and leak. |
| `preview_scale.png` | Pack beside a 1.80 m grey human reference. |
| `contact_sheet.jpg` | All five views in a two-row, three-column grid, 2400 px wide at JPEG quality 85. |

All five 1600 × 1200 previews were rendered in Cycles after re-importing the GLB into a fresh Blender scene. The preview studio and human reference are excluded from the asset.

## Review and rebuild

The first render pass showed straps cutting into the wrap, broken edges on the warning panel and a washed-out safety yellow. The revised straps follow the triangulated shell and have turned-down edges. The warning graphics, weld and stain follow the shell UVs, and continuous surface variation reduces visible UV joins. The revised studio lighting preserves the colour contrast between the webbing and wrap.

Run `python launch_build.py` using Python with NumPy and Pillow and an installed Blender 5.x. Set `WASTEPACK_BLENDER` to the executable path if Blender is installed elsewhere. The launcher regenerates the maps, GLB and previews, checks the exported geometry and embedded textures, and assembles the contact sheet.

All requested files are complete. The GLB passed a Blender export and re-import check. Unreal Engine 5.8 import and in-engine lighting were outside this verification.
