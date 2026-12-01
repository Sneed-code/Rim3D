# Sarcophagus

A weathered stone coffin for Rim3D. The lid carries a raised, shrouded effigy inside a band of jungle vines. The chest has a stepped plinth, recessed carved panels, fluted corner columns, and a blank brass nameplate at the head end.

## Dimensions and mesh

| Measure | Value |
| --- | --- |
| Size in Blender X, Y, Z | 0.900 x 2.000 x 0.928 m |
| Rim3D footprint | 1 x 2 cells |
| Total triangle count | 11,602 of 12,000 |
| Body | 5,184 triangles |
| Lid | 6,418 triangles |
| UVs | One non-overlapping UV0 atlas |

Blender uses metres and +Z up. The footprint is centred at the origin, the base sits at Z = 0, and the long axis runs along Y with the head end toward -Y. The GLB uses glTF's default +Y-up conversion. The head end faces +Z in the GLB. Both parts have unit scale.

| GLB mesh | Blender pivot in metres (X, Y, Z) | Use |
| --- | --- | --- |
| `Body` | (0, 0, 0) | Fixed at the bottom centre. The nameplate is part of this mesh. |
| `Lid` | (0.424, 0, 0.734) | Along the +X long edge at the underside of the lid. Rotate around local Y to hinge it, or translate it to slide it. The chest has an open interior beneath the lid. |

## PBR maps

All three 2048 x 2048 maps are procedural and embedded in [Sarcophagus.glb](Sarcophagus.glb). `Stone` and `Brass` share the atlas. Apply the game's stuff tint to `Stone` to preserve the brass colour.

| File | Usage |
| --- | --- |
| [Sarcophagus_BaseColor.png](Sarcophagus_BaseColor.png) | sRGB surface colour for stone, mineral deposits, moss, and brass. |
| [Sarcophagus_Normal.png](Sarcophagus_Normal.png) | Linear tangent-space normal, OpenGL +Y. |
| [Sarcophagus_ORM.png](Sarcophagus_ORM.png) | Linear packed map. Red is ambient occlusion, green is roughness, and blue is metallic. |

## Previews

The five 1600 x 1200 previews were rendered in Cycles from a fresh import of the delivered GLB. The scale view includes a 1.80 m silhouette in the studio scene.

[Contact sheet](contact_sheet.jpg) | [Head end](preview_front.png) | [Side](preview_side.png) | [Three-quarter](preview_34.png) | [Close-up](preview_close.png) | [Scale](preview_scale.png)

## Rebuild and review

Run `python build_sarcophagus.py` with NumPy, Pillow, and Blender 5.x installed. The script uses Blender 5.3 Beta on this workstation. Set `BLENDER_EXE` to point to another Blender 5.x installation. Keep the four `sarcophagus_*.py` companion scripts alongside the build script.

The first renders showed the stone mottling overpowering the carving and the brass reading too glossy. The revision deepened the figure and drapery, softened the broad stone mottling, broke up moss in the grooves, and roughened the brass. A final review refined the vine relief, added edge chips, and reframed the front and detail previews.

The asset and requested previews are complete. The meshes and materials were verified from the GLB and in Blender. Import into the Rim3D Unreal project and engine-side tint hookup remain integration steps.
