# MechSerumHealer

Rim3D ground item. A thick-walled glass ampoule holds a silver-green nanite suspension inside a worn steel cage. Machined screw collars secure the ampoule and an open-sided screw guard protects the injection nozzle.

## Model

- **Dimensions (X × Y × Z in Blender)** — 0.04036 × 0.04036 × 0.12000 m.
- **Triangle count** — 2,832 of 3,000. Both objects have unit scale, and the shared UV0 atlas has unique, non-overlapping islands.
- **Axes** — Metres. The vial stands upright on Blender +Z with the front towards −Y. Blender's default GLB export converts this to +Y up, front +Z, with no scale conversion.
- **Materials** — `CageSteel`, `ArmoredGlass`, and `NaniteSuspension` share the same atlas. Glass uses glTF transmission and IOR. The fluid has a modeled meniscus and localized glTF emission.

| Part | Triangles | Pivot in Blender (metres) | Contents |
| --- | ---: | --- | --- |
| `Vial` | 2,576 | (0, 0, 0) | Bottom center at ground level. Steel cage, collars, nozzle guard, injection nozzle, and glass. |
| `Fluid` | 256 | (0, 0, 0.01260) | Center of the suspension's bottom face. This becomes (0, 0.01260, 0) in the GLB. |

## Files

| File | Contents |
| --- | --- |
| `MechSerumHealer.glb` | Engine interchange asset with embedded textures. |
| `MechSerumHealer.blend` | Packed source scene for native inspection in Blender 5.3 Beta. |
| `MechSerumHealer_BaseColor.png` | 2048 × 2048 sRGB surface color, free of baked lighting, shadows, and AO. |
| `MechSerumHealer_Normal.png` | 2048 × 2048 linear tangent-space normal, OpenGL +Y. |
| `MechSerumHealer_ORM.png` | 2048 × 2048 linear occlusion in red, roughness in green, metallic in blue. |
| `MechSerumHealer_Emissive.png` | 2048 × 2048 sRGB mask for faint nanite glints. |
| `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png` | Five 1600 × 1200 Cycles renders of the re-imported GLB. The scale view includes a 1.8 m gray reference figure. |
| `contact_sheet.jpg` | All five views in two rows of three, 2400 × 1252, JPEG quality 85. |

## Rebuild and review

Run `python build_asset.py` with NumPy, Pillow, and Blender 5.x installed. The build uses `paint_atlas.py` for the procedural maps and `render_previews.py` to import the GLB into a fresh studio scene. `python build_asset.py --review` recreates the first render pass in `.work/review`.

The first pass lost the crown engraving in a clipped highlight, flattened the olive cage finish, and obscured the nozzle opening from the front. The second pass reduced the light intensity, sharpened the screw-collar serrations, repositioned the guard arms, and adjusted the camera and cage finish. It also increased the number and definition of the nanite glints, then rerendered all five views from the revised GLB.

The requested asset files are complete. The renders and GLB were verified in Blender 5.3 Beta. Unreal Engine import and material translation were outside the local verification.
