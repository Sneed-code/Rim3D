# Melee_Warhammer

A one-handed frontier warhammer for Rim3D. The forged steel head has a square, cross-hatched striking face and a swept back spike. Riveted steel langets reinforce the hardwood haft above the wrapped leather grip and steel pommel cap.

| Specification | Value |
| --- | --- |
| Dimensions in Blender, X × Y × Z | 0.7450 × 0.0748 × 0.2646 m |
| Geometry | 5,712 triangles, one closed exterior mesh |
| Materials | One PBR material with one non-overlapping UV set (`UV0`) |
| Gameplay mass target | Approximately 2.2 kg |

## Parts and axes

| Name | Type | Origin in Blender metres, X/Y/Z |
| --- | --- | --- |
| `Body` | Mesh, all visible geometry | `(0, 0, 0)` at the palm on the leather grip |
| `Head` | Empty parented to `Body` | `(0.53300, 0, -0.12465)` at the center of the striking face |

Blender uses meters and +Z up. The haft runs along +X from the grip to the head, the striking face points toward −Z, and the hammer's right side faces −Y. Blender's default glTF exporter converts to +Y up. The exported `Head` translation is `(0.53300, -0.12465, 0)` in glTF coordinates.

## Files

| File | Contents |
| --- | --- |
| [Melee_Warhammer.glb](Melee_Warhammer.glb) | Mesh, strike marker and three embedded textures |
| [Melee_Warhammer_BaseColor.png](Melee_Warhammer_BaseColor.png) | 2048 × 2048 sRGB material color with no baked lighting, shadows or AO |
| [Melee_Warhammer_Normal.png](Melee_Warhammer_Normal.png) | 2048 × 2048 tangent-space OpenGL (+Y) normal map |
| [Melee_Warhammer_ORM.png](Melee_Warhammer_ORM.png) | 2048 × 2048 linear RGB, with occlusion in red, roughness in green and metallic in blue |
| [Front](preview_front.png), [side](preview_side.png), [three-quarter](preview_34.png), [detail](preview_close.png), [scale](preview_scale.png) | Five 1600 × 1200 studio renders of the GLB re-imported into a fresh Blender scene. The scale view places a 1.800 m figure beside the hammer. |
| [contact_sheet.jpg](contact_sheet.jpg) | Two-column, three-row preview grid. 1788 × 2144 pixels, JPEG quality 85. |

## Review and rebuild

The first render pass showed excessive orange oxidation, noisy specular highlights, overly straight wood grain and a crop that cut off the spike. The final pass reduced and localized the oxidation, softened the steel normal detail, varied the hardwood grain, added a fitted socket collar and reframed the close-up to include the entire head. The final scale view shows the hammer upright next to the reference figure.

The GLB was verified through a Blender 5.3 Beta re-import and byte-level inspection of the geometry, UVs and embedded textures. Unreal import and gameplay physics are unverified. The 2.2 kg target is an authoring note for the game.

Run `python rebuild.py` from this folder with Blender 5.x and a Python interpreter with NumPy and Pillow. [rebuild.py](rebuild.py) launches Blender headlessly, [build_asset.py](build_asset.py) builds and renders the asset, and [paint_atlas.py](paint_atlas.py) generates the textures and contact sheet. For a different Blender install, pass `--blender "C:\path\to\blender.exe"`. Use `python rebuild.py --pass initial` to reproduce the first render pass under `.build/initial`.
