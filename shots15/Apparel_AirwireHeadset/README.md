# Apparel_AirwireHeadset

A rear-band machine-controller headset for Rim3D. The pods have graphite composite housings, brushed-titanium trim, antenna fins, stamped cooling grilles, and twelve teal status lights each. A narrow segmented light runs across the rear band. The left pod carries chipped, painted warning stripes.

## Mesh and axes

| Property | Final |
| --- | --- |
| Blender dimensions, X × Y × Z | 0.18244 × 0.19922 × 0.07230 m |
| GLB dimensions, X × Y × Z | 0.18244 × 0.07230 × 0.19922 m |
| Triangle budget | 5,576 of 6,000 triangles |
| Mesh and pivot | One mesh named `Headset`. The origin (0, 0, 0) is the center of the head at ear height. |
| Blender | +X wearer left, −Y forward, +Z up |
| glTF | +X wearer left, +Z forward, +Y up. Exported at Blender’s default settings. |
| Transforms | Identity rotation, unit scale, metric geometry |
| UVs | One non-overlapping UV0 atlas |
| Rig | Rigid, single-part attachment |

The 1.800 m MakeHuman HM08 fit mannequin was calibrated to a 57 cm head circumference at the hat line. The headset mounts below the hairline at the temples and runs around the back of the head. The fitted renders include only the plain grey reference and the exported headset.

## Material

All four 2048 × 2048 PNGs are embedded in the GLB and supplied separately. The editable Blender scene also packs the maps.

| File | Encoding and purpose |
| --- | --- |
| `Apparel_AirwireHeadset_BaseColor.png` | sRGB. Material color, paint loss, and pigment variation. |
| `Apparel_AirwireHeadset_Normal.png` | Linear tangent-space OpenGL (+Y). Louvers, sockets, abrasion, and brushing. |
| `Apparel_AirwireHeadset_ORM.png` | Linear. Red ambient occlusion, green roughness, blue metallic. |
| `Apparel_AirwireHeadset_Emissive.png` | sRGB. Teal status LEDs and rear-band optics. |

## Preview views

`preview_front.png`, `preview_side.png`, `preview_34.png`, and `preview_close.png` show the headset in a neutral studio. `preview_scale.png` shows it worn on the full-height reference, and `preview_head.png` combines the fitted side and front views. The six PNGs are 1600 × 1200. `contact_sheet.jpg` combines all six in a two-column, three-row grid at JPEG quality 85.

## Self-critique and revision

The first full studio pass showed a bright, metal-like casing, a gap at the pod-to-band joint, and grille and warning details that missed the main panel. The revision moved those details onto the panel UVs, deepened the graphite, softened the trim highlights, and added localized wear around the rim and fasteners. The band roots and antenna seats were joined into a continuous shell. A second fit check prompted a small outward sweep in the fins to clear the 57 cm reference’s upper ears. The final re-import passed the surface intersection check against that reference.

Validation confirmed a single closed, outward mesh, non-overlapping UV0, four pixel-matched embedded PNGs, and all preview dimensions. All requested files are present. The verification environment was Blender 5.3 Beta and standalone GLB inspection.

## Rebuild

The build is deterministic. Run these commands from this folder with Python, NumPy, and Pillow installed. The launcher runs Blender 5.3 Beta in the background. The preview script starts from a clean scene and re-imports the GLB.

```powershell
python run_blender.py build_headset.py
python run_blender.py render_headset.py
python finish_previews.py
python verify_headset.py
```

For interactive inspection, open `Apparel_AirwireHeadset.blend` with the registered **Blender 5.3 Beta** handler in Codex.

The procedural art and textures were authored for this asset. `reference/makehuman_hm08_body.npz` is a review-only subset of the CC0 MakeHuman HM08 base mesh, credited to Data Collection AB, Joel Palmius, and Jonas Hauquier. It is excluded from the exported asset.
