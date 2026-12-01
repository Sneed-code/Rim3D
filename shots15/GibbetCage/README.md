# GibbetCage

A one-cell environment prop for Rim3D. A weathered timber frame suspends an empty, body-shaped cage of riveted iron straps above a rough stone footing.

## Size and geometry

| Measurement | Result |
| --- | --- |
| Blender bounds, X × Y × Z | 0.545 × 0.873 × 2.601 m |
| Occupancy | 1 × 1 m cell centred on the frame origin |
| Cage basket height | Approx. 1.96 m from bottom strap to crown |
| Triangles | 7,960 total |
| UVs | One non-overlapping atlas in UV0 with five-pixel chart dilation |
| Materials | One shared material |

In Blender, +Z is up and −Y is forward. The resting plane is Z = 0. The default Blender glTF export writes +Y up and +Z forward, in metres.

| Mesh | Triangles | Blender pivot in metres | glTF pivot in metres |
| --- | ---: | --- | --- |
| `Frame` | 1,986 | (0, 0, 0) at ground level and cell centre | (0, 0, 0) |
| `Cage` | 5,974 | (0, −0.228, 2.432) at the supporting hook | (0, 2.432, 0.228) |

The lower chain links move with the cage. The upper eye is part of the frame. Both meshes have unit scale. The cage is ready for object-level sway animation around its hook pivot.

## Textures

The GLB embeds all three 2048 × 2048 textures. The standalone PNGs contain the same pixels.

| File | Import |
| --- | --- |
| `GibbetCage_BaseColor.png` | sRGB, unlit surface colour |
| `GibbetCage_Normal.png` | Linear tangent-space normal, OpenGL +Y. Flip green if importing the PNG into an Unreal material that expects DirectX normals. |
| `GibbetCage_ORM.png` | Linear packed data. R = ambient occlusion, G = roughness, B = metallic. |

## Files and verification

- `GibbetCage.glb` is the game asset. `GibbetCage.blend` is the editable Blender 5.3 Beta scene with packed textures.
- Five 1600 × 1200 studio previews were rendered in Cycles from a fresh GLB import. The scale view includes a 1.8 m reference figure. `contact_sheet.jpg` collects all five in a 2-column × 3-row grid at 2000 × 2250 and JPEG quality 85.
- After reviewing the first five renders, I moved the brace away from the suspension chain, sharpened the timber wear and iron pitting, bevelled the prominent cage straps, added droppings to the upward beam face, and smoothed the reference figure. I then rebuilt and reviewed all five views.
- Verified triangle counts, bounds, pivots, normals, UV non-overlap, embedded texture pixels, and preview dimensions. Unreal Editor import remains untested. The brief calls for no rig.

## Rebuild

Run `python make_gibbet.py all` from this folder with Pillow installed. The runner uses the installed Blender 5.3 Beta and invokes `build_gibbet.py` for modelling, UV packing, texturing, export, and fresh-import renders.
