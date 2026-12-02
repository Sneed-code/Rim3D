# Melee_Axe

A one-handed war and utility axe for Rim3D’s tropical frontier. The bearded steel head has a ground cutting edge, a reinforced eye and poll, and light oxidation. The curved ash haft has a flared knob, a visible wedge, sap staining, and a hand-darkened leather wrap.

## Asset specifications

| Property | Value |
| --- | --- |
| Blender dimensions (X × Y × Z) | 0.7160 × 0.0364 × 0.2075 m |
| GLB triangles | 4,680 of 5,000 |
| Mesh and material count | One mesh, one material |
| UVs | One non-overlapping atlas in UV0 |
| Estimated mass | 1.67 kg, from modeled volume and nominal steel and ash densities |

## Axes and pivots

The asset uses metres. In Blender, the haft points along +X, the cutting edge faces −Z, and the axe’s right side faces −Y. Blender writes the GLB with its default +Y-up conversion. In the GLB, the haft points along +X, the cutting edge faces −Y, and the axe’s right side faces +Z.

| Node | Type | Blender pivot (m) | glTF pivot (m) |
| --- | --- | --- | --- |
| Body | Static mesh | (0, 0, 0), palm position on the wrapped grip | (0, 0, 0) |
| Head | Empty parented to Body | (0.42954, 0, −0.15050), halfway along the cutting edge | (0.42954, −0.15050, 0) |

## Textures

All three procedural maps are 2048 × 2048 PNGs and embedded in [Melee_Axe.glb](Melee_Axe.glb).

| File | Interpretation |
| --- | --- |
| [Melee_Axe_BaseColor.png](Melee_Axe_BaseColor.png) | sRGB surface colour, with lighting and ambient occlusion excluded |
| [Melee_Axe_Normal.png](Melee_Axe_Normal.png) | Linear OpenGL tangent-space normal, +Y |
| [Melee_Axe_ORM.png](Melee_Axe_ORM.png) | Linear packed map, with occlusion in R, roughness in G, and metallic in B |

## Preview and review

Each 1600 × 1200 preview was rendered in Cycles from a fresh GLB import. The scale image places the upright axe beside a plain 1.80 m reference. [Front](preview_front.png) · [Side](preview_side.png) · [Three-quarter](preview_34.png) · [Close-up](preview_close.png) · [Scale](preview_scale.png) · [Contact sheet](contact_sheet.jpg)

The first render pass showed pale leather, widespread orange oxidation, and exaggerated grind marks. The final pass darkened and polished the grip, localized oxidation around the eye, reduced normal-map relief, and added three subtle chips to the cutting silhouette. It also softened the blade outline, refined the head thickness, and corrected the upright pose in the scale view.

## Rebuild

Run the following from this folder with Python, NumPy, Pillow, and Blender 5.x installed. The script uses the installed Blender 5.3 Beta when available and accepts an explicit executable via the --blender flag.

    python build_melee_axe.py

The delivery files are complete. Verification covered GLB structure, embedded texture dimensions and channel assignments, mesh closure, UV overlap, and all five Blender re-import renders. Unreal Engine import was outside the verification scope.
