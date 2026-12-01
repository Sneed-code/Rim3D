# Melee_ZeushammerHeavy

Photoreal, game-ready hero two-handed ultratech warhammer built for **Rim3D** (Unreal Engine 5.8).

## Final Dimensions & Mesh Statistics
- **Final Size (Blender metres, X × Y × Z):** `1.3155 m × 0.3170 m × 0.5204 m`
  - **X bounds (length):** `-0.4405 m` (power cell pommel end) to `+0.8750 m` (top heat-sink guard) → `1.3155 m` overall length
  - **Y bounds (head width):** `-0.1585 m` to `+0.1585 m` → `0.3170 m`
  - **Z bounds (head length across striking faces):** `-0.2602 m` to `+0.2602 m` → `0.5204 m`
  - **Haft:** `~1.035 m` from pommel end to head collar, `~4.0–4.5 cm` ribbed shaft and wrapped grip diameter
- **Triangle Count:** `28,200` triangles (budget: `30,000` triangles)
- **Topology QA:** `0` n-gons, consistent outward normals, weighted hard-surface bevel normals, applied transforms (`scale = 1, 1, 1`), clean non-overlapping `UVMap` (`UV0`)
- **Materials (2 total, limit 2):**
  1. `M_Zeushammer_Main` — Opaque PBR metallic/roughness + emissive (`Emission Strength = 4.2`) for the entire hammer body, copper coils, bolted armour plates, scorched faces, ribbed haft, wrapped grips, braided cables, and recessed 3D plasma core
  2. `M_Zeushammer_Glass` — Translucent armoured glass (`alphaMode: BLEND`, `Alpha = 0.15`, `Roughness = 0.09`, `IOR = 1.52`) covering both broad plasma core windows and both charge gauge lenses

## Parts & Pivots
All geometry is joined into a single mesh object (`Body`) with 5 named Empties at their exact mechanical reference points (Blender coordinates, metres):

| Object | Type | Location (X, Y, Z) m | Purpose |
| :--- | :--- | :--- | :--- |
| `Body` | Mesh | `(0.0000, 0.0000, 0.0000)` | Full hammer mesh; origin sits at the main hand's palm on the upper grip zone |
| `Head` | Empty | `(+0.7200, 0.0000, 0.0000)` | Centre of the hammer head |
| `FaceTop` | Empty | `(+0.7200, 0.0000, +0.2600)` | Centre surface of the `+Z` octagonal striking face |
| `FaceBottom` | Empty | `(+0.7200, 0.0000, -0.2600)` | Centre surface of the `-Z` octagonal striking face |
| `Pommel` | Empty | `(-0.4400, 0.0000, 0.0000)` | Bottom end of the cylindrical power cell pommel |
| `OffHand` | Empty | `(-0.3300, 0.0000, 0.0000)` | Centre of the lower wrapped grip zone |

## Axis Convention
- **Blender Source Space:** Hand-weapon convention — `+X` along the haft toward the head, `+Z` up (striking faces point `+Z` and `-Z`), weapon right side toward `-Y`, origin `(0, 0, 0)` at the main hand's palm on the upper grip zone.
- **glTF Export (`Melee_ZeushammerHeavy.glb`):** Exported with Blender 5.2's glTF 2.0 exporter at default settings (`export_yup=True`, Y-up glTF standard, metres, all textures embedded).

## Textures (2048×2048, Procedurally Authored & Baked in Cycles)
All textures are saved alongside the GLB and embedded inside `Melee_ZeushammerHeavy.glb`:

| File | Resolution | Color Space | Contents |
| :--- | :--- | :--- | :--- |
| `Melee_ZeushammerHeavy_BaseColor.png` | 2048×2048 | sRGB | Pure surface albedo (NO baked lighting, NO baked shadows or AO): dark gunmetal, weathered olive-slate armour paint with worn ochre/charcoal hazard stripes and chipped bare-steel bevel edges, burnished/patinated copper coils, straw-to-violet-to-blue heat-tinted & scorched striking faces, worn black leather grips, frontier crevice dirt and light rust |
| `Melee_ZeushammerHeavy_Normal.png` | 2048×2048 | Linear (Non-Color) | Tangent-space normal map, OpenGL (`+X, +Y, +Z`): leather grip grain, braided cable weave, brushed alloy, copper winding micro-grooves, chipped paint step thickness, and fine impact pitting |
| `Melee_ZeushammerHeavy_ORM.png` | 2048×2048 | Linear (Non-Color) | Channel-packed PBR mask: **R** = baked Cycles Ambient Occlusion, **G** = Roughness (including glossy palm finger-grease zones on both grips), **B** = Metallic |
| `Melee_ZeushammerHeavy_Emissive.png` | 2048×2048 | sRGB | Pale electric blue-white glow strictly on the recessed plasma core tubes, concentric face electrode rings + central emitter pin, 6 charge gauge LED segments, and pommel status ring; `#000000` everywhere else |

## Previews & Animation Note
- **Rendered Previews (1600×1200 Cycles from re-imported GLB):**
  - `preview_front.png` — Broad side profile (`-Y` view)
  - `preview_side.png` — Striking face / spine elevation (`+Z` view)
  - `preview_34.png` — Three-quarter hero view from above-front
  - `preview_close.png` — Detail close-up of plasma window, glass, copper coils, charge gauge, bolts, heat-sink fins, and chipped hazard-striped armour
  - `preview_scale.png` — Held upright (pommel touching ground `Z = 0`, head at chest height `~1.32 m`) next to a plain `1.80 m` grey human silhouette
  - `contact_sheet.jpg` — 2×3 contact sheet combining all 5 previews and technical spec card (`2388×1206`, JPEG quality 85)
- **Animation (`preview_anim.gif`):** Intentionally omitted per `BRIEF.md` ("This asset has no moving parts and no animation: skip `preview_anim.gif` and say so in README.md").

## Rebuilding from Scratch
All build, render, and assembly scripts are kept in this folder:
```powershell
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P build_asset.py
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P render_previews.py
python make_contact_sheet.py
```

## Self-Critique & Improvement Passes Completed
1. **Pass 1 → Pass 2:** Fixed Blender 5.2 post-bake colorspace buffer clearing and preserved `M_Zeushammer_Glass` polygon indices across material slot replacement; separated the lower collar strap tongue from the charge gauge bezel so all 6 LED segments read unobstructed; moved the 3D plasma core & copper induction rings forward inside the recessed window chamber for stronger depth behind glass; upgraded studio world shader with `Is Camera Ray` separation for a seamless backdrop and widened `preview_front.png` / `preview_scale.png` framing.
2. **Pass 2 → Pass 3:** Eliminated Blender sRGB double-gamma bake washout by baking all channels to linear float32 buffers and applying exact IEC 61966-2-1 linear→sRGB encoding once via NumPy; refined striking-face pitting noise to eliminate blobby artifacts and tuned emissive chromaticity for AgX/ACES electric blue-white rolloff.
3. **Pass 3 → Pass 4 (Final):** Replaced per-vertex `Pointiness` edge-wear masking (which interpolated high values across flat 4-vertex beveled boxes and flooded painted plates with bare steel) with a pixel-accurate `ShaderNodeBevel` curvature mask (`1 - dot(Bevel.Normal, True Normal)`), restoring true dark blackened gunmetal, weathered tactical olive-slate armour paint, crisp worn diagonal hazard warning stripes, and localized bare-steel bevel chipping; balanced the `1.80 m` reference human mannequin grey value.

## Unfinished Items
None — all required files, textures, empties, previews, contact sheet, and QA checks are complete and verified from the re-imported GLB.
