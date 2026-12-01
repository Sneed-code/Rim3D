# Apparel_GasMask

A worn olive-polymer half-face respirator for Rim3D, with a wraparound clear eye shield, a dark rubber face seal, a single screw-in canister on the wearer’s left, a front speaking diaphragm and a four-point black webbing harness.

## Geometry and fit

| Property | Value |
| --- | --- |
| Blender bounds (X × Y × Z) | 0.1814 × 0.2694 × 0.2038 m |
| Face assembly depth | 0.1229 m, including the filter and excluding the wraparound harness |
| Triangle count | 6,878 of 7,000 |
| UVs | One non-overlapping UV0 atlas |
| Materials | `Respirator` and `Clear polycarbonate` |
| Mesh and pivot | `Mask` at (0, 0, 0), centred in the head at ear height, unit scale |
| Blender axes | +Z up, −Y forward |
| GLB axes | +Y up, +Z forward, Blender default glTF export |

The 13 cm depth target was applied to the face assembly. The full bounds include the straps and rear cradle on the fitted head. The unrigged mesh follows the single-part specification. The canister, buckles and harness are part of `Mask`. For the ground-item pose, rotate and offset the mesh in the game to place it on the ground from the same ear-height pivot.

The grey fit figure is a procedural adult reference based on the brief’s head measurements. The scale preview uses a 1.800 m reference figure. The top of the head stays uncovered.

## Textures

All three 2,048 × 2,048 PNG maps are original procedural textures and are embedded in the GLB.

| File | Encoding |
| --- | --- |
| [Apparel_GasMask_BaseColor.png](Apparel_GasMask_BaseColor.png) | sRGB material colour, no baked scene lighting or AO |
| [Apparel_GasMask_Normal.png](Apparel_GasMask_Normal.png) | Linear tangent-space normal, OpenGL +Y |
| [Apparel_GasMask_ORM.png](Apparel_GasMask_ORM.png) | Linear data. R ambient occlusion, G roughness, B metallic |

The visor uses glTF transmission and IOR. The filter perforations, diaphragm slots and screw recesses use surface relief in the texture maps.

## Previews and review

[Front](preview_front.png) · [Side](preview_side.png) · [Three-quarter](preview_34.png) · [Detail](preview_close.png) · [1.8 m scale](preview_scale.png) · [Head fit](preview_head.png) · [Contact sheet](contact_sheet.jpg)

All six 1,600 × 1,200 previews were rendered in Cycles on the RTX 5080 after fresh Blender imports of [Apparel_GasMask.glb](Apparel_GasMask.glb). The 2 × 3 contact sheet is 2,400 × 2,700 pixels.

The first render pass made the seal and straps read too light, showed sharp transitions in the harness, and clipped the head-fit views. The revision darkened the rubber and webbing, curved the strap runs, rebuilt the buckles as open frames, and reframed the fit views. It also added an inlet retaining ring, dust and edge wear to the filter, and finer peripheral scratches to the visor. The final GLB passed checks for overlapping UV triangles, degenerate triangles, mesh bounds, triangle count and embedded texture dimensions.

## Rebuild

Run `python build_Apparel_GasMask.py` with Blender 5.x, NumPy and Pillow installed. The [build script](build_Apparel_GasMask.py) uses headless Blender, regenerates the atlas, exports the GLB and renders and checks the previews. Intermediate build files and logs go in `.asset_work`.

All requested files are complete. Visor appearance and fit were checked in Blender. Unreal Engine import and an in-game character fit were not tested.
