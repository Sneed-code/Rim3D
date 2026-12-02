# Apparel_PackBroadshield

A back-worn, single-cycle dome projector for Rim3D. The pack has an off-white ceramic shell over an alloy chassis, side capacitor fins, stitched webbing, a tethered pull ring, and a pale cyan projector dish. Nominal gameplay mass is 6 kg.

## Mesh and scale

| Measurement | Final value |
| --- | --- |
| Blender bounds, X × Y × Z | 0.378394 × 0.220782 × 0.446720 m |
| Triangle count | 8,606 of 10,000 |
| Material and UVs | One PBR material, one non-overlapping UV0 atlas |
| Wearer reference | 1.800 m standing silhouette |

Blender uses metres with +Z up. +Y points outward from the wearer's back and X spans the shoulders. The `Pack` origin is the mounting point between the shoulder blades. The lowest point is at Z = −0.226 m in this mount frame. Offset the asset upward by 0.226 m to place it upright on the ground.

The binary glTF uses the default Blender export conversion to +Y up, `(X, Y, Z) → (X, Z, −Y)`. Both mesh nodes have unit scale.

| Object | Triangles | Blender pivot in metres | glTF pivot in metres |
| --- | ---: | --- | --- |
| `Pack` | 5,544 | `(0, 0, 0)` at the wearer mount | `(0, 0, 0)` |
| `Emitter` | 3,062 | `(0, 0.064, 0.126)` at the axis of the dish base | `(0, 0.126, −0.064)` |

The chassis, straps, fins, cord, and trigger belong to `Pack`. The dish and its optical ring belong to `Emitter`. Both meshes share the atlas. A material instance on the `Emitter` mesh can change the dish intensity independently of the charge indicators on `Pack`.

## Textures

All maps are original 2048 × 2048 PNGs and are embedded in `Apparel_PackBroadshield.glb`.

| Map | Color space and channels |
| --- | --- |
| [BaseColor](Apparel_PackBroadshield_BaseColor.png) | sRGB surface pigment, ink, and wear |
| [Normal](Apparel_PackBroadshield_Normal.png) | Linear tangent-space OpenGL (+Y) |
| [ORM](Apparel_PackBroadshield_ORM.png) | Linear. R = ambient occlusion, G = roughness, B = metallic |
| [Emissive](Apparel_PackBroadshield_Emissive.png) | sRGB optical ring and charge indicator mask |

Ambient occlusion is stored in the ORM. The BaseColor is generated independently of studio lighting, shadows, and AO.

## Previews and review

The five 1600 × 1200 previews were rendered in Cycles on an RTX 5080 after re-importing the GLB into an empty Blender 5.3 Beta scene. The grey reference silhouette is included in the worn scale preview. [Contact sheet](contact_sheet.jpg)

- [Outward face](preview_front.png)
- [Trigger side](preview_side.png)
- [Three-quarter](preview_34.png)
- [Emitter detail](preview_close.png)
- [Worn scale](preview_scale.png)

Reviewing the first five renders showed a washed-out emitter ring, an obscured tether, chunky straps, and broad mottling on the chassis. The revision separated the cyan band from the metal highlights, added reflector electrodes, routed the tether across the shoulder, and curved the webbing closer to the back. The ceramic wear was reduced to smaller chips and localized scuffs and handling marks. The revised GLB was checked for triangle and UV area, UV overlap, normals, dimensions, pivots, and embedded texture pixels.

## Rebuild

Run `python make.py --publish` from this folder with NumPy, Pillow, and Blender 5.x installed. The launcher prefers the installed Blender 5.3 Beta and accepts `--blender` with a different executable path. [Launcher and verifier](make.py) · [Blender geometry and studio](build_asset.py) · [Texture painter](paint_atlas.py)

All requested asset files are complete. Verification covers the Blender round trip. Unreal import and gameplay behavior have yet to be tested.
