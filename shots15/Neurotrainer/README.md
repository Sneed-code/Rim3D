# Neurotrainer

Neurotrainer is a single-use medical wand for Rim3D. A hinged shield sits open over ten recessed spring electrodes. White medical polymer and a ribbed rubber over-mould surround a clear cartridge containing pale-violet emissive gel. The display uses four status dots.

## Mesh and scale

The assembled bounds in Blender are **0.220000 × 0.090000 × 0.071446 m** in X, Y, Z order. The electrode nose faces −X, +Z points up, and the ground touches Z = 0. The GLB uses the Blender exporter's default glTF conversion to +Y up, with all distances in metres. Both nodes have unit scale.

| Mesh | Triangles | Origin in Blender XYZ metres |
| --- | ---: | --- |
| `Body` | 5,420 | `(0, 0, 0)`, bottom centre of the footprint |
| `Gel` | 508 | `(−0.02505, 0, 0.033)`, centred on the cartridge axis |
| **Total** | **5,928** | **6,000-triangle budget** |

`Body` includes the glass wall, hinge, and shield in a fixed open pose. `Gel` is a separate static mesh with a glTF node translation of `(−0.02505, 0.033, 0)` in XYZ metres. The asset has one non-overlapping UV channel and ships without a rig or animations, as specified.

## Textures

All three 2048 × 2048 maps were painted procedurally for this asset. The GLB embeds the same pixel data as the standalone PNGs. The opaque surfaces, cartridge glass, and neural gel share the atlas.

| File | Encoding and use |
| --- | --- |
| [Neurotrainer_BaseColor.png](Neurotrainer_BaseColor.png) | sRGB pigment and material wear. Lighting and occlusion are separate. |
| [Neurotrainer_Normal.png](Neurotrainer_Normal.png) | Linear tangent-space normal, OpenGL +Y. Includes the grip tread, machining, fastener recesses, scratches, and seams. |
| [Neurotrainer_ORM.png](Neurotrainer_ORM.png) | Linear packed map. Red is ambient occlusion, green is roughness, and blue is metallic. |

The glass uses `KHR_materials_transmission` and `KHR_materials_ior`. The gel has its own emissive factor and partial transmission.

## Previews and review

The five 1600 × 1200 PNGs were rendered in Cycles on an RTX 5080 after importing the exported GLB into a fresh Blender 5.3 Beta scene. The scale image places the asset beside a grey 1.8 m mannequin at the same ground height.

[Front](preview_front.png) · [Side](preview_side.png) · [Three-quarter](preview_34.png) · [Close-up](preview_close.png) · [Scale](preview_scale.png) · [Contact sheet](contact_sheet.jpg)

In the first renders, the bright fill flattened the polymer and hid the status dots, the hinge blended into the housing, and the gel filled too much of the vial. The second pass added contoured hinge arms and visible hinge fasteners, opened the shield farther, and created clear space around the gel menisci. It also strengthened the grip tread and localized wear, reduced display glare, and repositioned the studio lights. The revised export was re-imported and all five views were rendered and reviewed again.

## Unreal Engine 5.8

A headless Interchange import recovered both mesh names, the 22 × 9 × 7.145 cm dimensions, the 5,928 source triangles, and the three material instances. The test kept the meshes separate and disabled **Build Nanite** to retain the full static geometry with the transmissive materials. Import as a scene to carry over the relative gel placement. Interchange generated separate copies of the shared textures for the material instances in the test, while the GLB contains three unique embedded images.

All deliverables in the brief are complete. Unreal verification covered the import and its material assignments. The visual review used the Blender studio renders.

## Rebuild

Run from this folder with system Python, NumPy, Pillow, and Blender 5.x. The script finds the installed Blender 5.3 Beta first. Use `--blender PATH` to select a different Blender 5.x executable.

```powershell
python -B build_neurotrainer.py
python -B source/verify_neurotrainer.py
```

The build writes the GLB, three texture PNGs, five previews, and the contact sheet. Intermediate atlas data and logs go into `.work`.
