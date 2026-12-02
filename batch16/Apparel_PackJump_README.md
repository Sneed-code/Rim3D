# Apparel_PackJump

Original Rim3D jump pack for back-mounted and ground-item use. The pack has a faded olive armour shell, gunmetal frame, soot-stained heat shield, twin heat-blued nozzle bells, padded webbing, chest buckle, and an amber status lamp. The design mass is approximately 10 kg.

## Mesh and axes

| Property | Value |
| --- | --- |
| Blender bounds, X × Y × Z | 0.3912 × 0.2385 × 0.5058 m |
| Exported triangles | 8,012 of 12,000 |
| Geometry | One mesh, one material, one non-overlapping UV0 atlas |
| Units | Metres, with unit object scale |
| Blender orientation | +Z up, +Y away from the wearer. The wearer faces −Y. |
| glTF orientation | +Y up, −Z away from the wearer. The wearer faces +Z. |

| Node | Blender position in metres | Purpose |
| --- | --- | --- |
| `Pack` | `(0, 0, 0)` | Mount origin on the wearer’s back between the shoulder blades. Contains all visible geometry, including the neutral harness pose. |
| `NozzleL` | `(+0.145381, +0.101778, −0.320413)` | Wearer-left attachment point at the nozzle exit. Blender local +Z points out along `(+0.255, +0.077, −0.964)`. |
| `NozzleR` | `(−0.145381, +0.101778, −0.320413)` | Wearer-right attachment point at the nozzle exit. Blender local +Z points out along `(−0.255, +0.077, −0.964)`. |

The two empties are parented to `Pack`. Their exhaust axis is local +Y in the GLB. For a ground placement that rests on the bell rims, set the pack origin approximately 0.334 m above the ground in the pack’s neutral orientation.

## Files

`Apparel_PackJump.glb` was exported with Blender’s default glTF settings. It embeds all four procedurally generated 2048 × 2048 PNG maps.

| Texture | Encoding and use |
| --- | --- |
| `Apparel_PackJump_BaseColor.png` | sRGB albedo and surface wear, free of baked lighting and occlusion |
| `Apparel_PackJump_Normal.png` | Linear tangent-space normal, OpenGL +Y |
| `Apparel_PackJump_ORM.png` | Linear data. R occlusion, G roughness, B metallic. |
| `Apparel_PackJump_Emissive.png` | sRGB amber status lamp mask on black |

`preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, and `preview_scale.png` are 1600 × 1200 Cycles renders of a fresh Blender re-import of the GLB. The scale view places the pack on the back of a 1.800 m grey figure. `contact_sheet.jpg` combines the five views in a 2400 px-wide, two-row, three-column grid at JPEG quality 85.

## Build and review

Run `python build_apparel_packjump.py` with NumPy, Pillow, and Blender 5.x installed. The script prefers the installed Blender 5.3 Beta and RTX 5080 OptiX device. Set `BLENDER_EXE` to choose another Blender installation. Use `--verify` to repeat the GLB, UV, texture, and image checks without rebuilding.

The first full render revealed a washed-out shell, exposed cable ends, and a floor plane cutting through the nozzle close-up. The revision darkened the olive finish, concentrated the soot and edge wear, added cable fittings and padded shoulder sections, and reframed the nozzle and harness views. The final review also checked cable curvature, the bell liners, the static harness, and the wearer scale.

All brief deliverables are complete. The GLB was verified through a Blender round trip. Unreal import and character-specific runtime setup remain unverified.
