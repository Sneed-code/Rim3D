# Gun_HellcatRifle

An original compact bullpup rifle prop for Rim3D. The dark tan polymer furniture, gunmetal receiver, and compact sight fit the game's tropical frontier setting. The gameplay brief specifies an approximate mass of 3.4 kg.

## Model

| Property | Value |
| --- | --- |
| Dimensions in Blender (X × Y × Z) | 0.7800 × 0.1160 × 0.3126 m |
| Exported triangles | 15,818 of 16,000 |
| UVs | One non-overlapping UV0 atlas |
| Materials | Weathered surface, smoked combiner, and red emissive reticle |
| Scale reference | 1.800 m standing human silhouette |

In Blender, +X points out of the muzzle, +Z is up, and −Y is the rifle’s right side. The firing hand’s palm is at the asset origin. The unmodified Blender glTF exporter converts to +Y up. In the GLB, +X still points out of the muzzle and +Z points toward the rifle’s right side.

### Parts and sockets

Coordinates are in Blender metres. All mesh object scales are 1.

| Name | Triangles | Origin or socket (X, Y, Z) | Use |
| --- | ---: | --- | --- |
| `Body` | 13,850 | (0, 0, 0) | Firing-hand palm. Includes the optic and reticle. |
| `Magazine` | 1,236 | (−0.203, 0, 0.018) | Magazine-well attachment. |
| `Bolt` | 624 | (−0.043, 0, 0.102) | Ambidextrous charging handle. Slides along X. |
| `Trigger` | 108 | (0.028, 0, 0.027) | Trigger pin. Rotates about Y. |
| `Muzzle` | — | (0.442, 0, 0.087) | Empty at the brake tip, with +X pointing out. |
| `SupportGrip` | — | (0.254, 0, −0.005) | Empty at the support-hand palm. |

## Files

- [Gun_HellcatRifle.glb](Gun_HellcatRifle.glb) contains the four mesh objects, two sockets, and three embedded PNG textures.
- [Gun_HellcatRifle.blend](Gun_HellcatRifle.blend) is the editable Blender 5.3 Beta scene with packed images.
- [Gun_HellcatRifle_BaseColor.png](Gun_HellcatRifle_BaseColor.png) is the sRGB surface color. Weathering represents material changes and deposits. Lighting, shadows, and ambient occlusion are kept out of the color map.
- [Gun_HellcatRifle_Normal.png](Gun_HellcatRifle_Normal.png) is the OpenGL tangent-space normal map with green = +Y.
- [Gun_HellcatRifle_ORM.png](Gun_HellcatRifle_ORM.png) packs ambient occlusion in red, roughness in green, and metallic in blue. Treat the normal and ORM PNGs as linear data.

All three textures are procedurally generated at 2048 × 2048. The five 1600 × 1200 previews were rendered in Cycles on the RTX 5080 from the GLB re-imported into a fresh Blender scene.

[Front](preview_front.png) · [Right side](preview_side.png) · [Three-quarter](preview_34.png) · [Detail](preview_close.png) · [Scale](preview_scale.png) · [Contact sheet](contact_sheet.jpg)

## Rebuild

Run from this folder with regular Python and the `numpy`, `Pillow`, `scipy`, `numba`, and `xatlas` packages installed. The runner defaults to the installed Blender 5.3 Beta and accepts a separate executable path through `--blender`.

```powershell
python run_hellcat.py all
```

The runner calls [build_hellcat.py](build_hellcat.py) in background Blender and [surface_hellcat.py](surface_hellcat.py) for map generation, validation, and the contact sheet. Pass `--draft` to build the first-pass model and lighting in the working folder.

## Review and validation

The first full studio render made the finishes look too pale, gave the front and three-quarter frames similar silhouettes, and obscured the reticle. The second pass lowered the studio exposure, changed the camera angles, and concentrated the finish variation around edges, controls, vents, and the brake. It also simplified repeated hardware, fused fitted surfaces within each part to remove buried faces, and cleaned up degenerate triangles.

Validation checked the GLB’s closed opaque shells, outward normals, UV triangle interiors, image data, object scales, pivot positions, and bounds. The final visual review used all five views. Unreal runtime import and gameplay setup are unverified.
