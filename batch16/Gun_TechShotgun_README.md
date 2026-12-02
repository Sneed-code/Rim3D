# Gun_TechShotgun — Rim3D Codex Hero Asset

Game-ready, photoreal 3D weapon asset for **Rim3D** (Unreal Engine 5.8).  
Original design inspired by `reference.png`: a heavy, frontier-repaired ultratech double-bore charge shotgun with 9 clamped capacitor cells (3 top + 3 left + 3 right), twin accelerator busbar rails, braided high-voltage cabling, heat-tinted forward rails/muzzle collars, ribbed forward handguard, ergonomic stippled pistol grip, and slim black polymer skeleton stock with cheek rest and ribbed rubber butt pad.

---

## Final Dimensions & Mesh Stats

| Metric | Value |
|---|---|
| **Length (X)** | **1.1513 m** (`-0.2920 m` buttpad rear to `+0.8593 m` muzzle shroud tip) |
| **Width (Y)** | **0.1576 m** (`-0.0788 m` to `+0.0788 m` across side capacitor cells) |
| **Height (Z)** | **0.2204 m** (`-0.0728 m` pistol grip baseplate to `+0.1476 m` top capacitor cells) |
| **Total Triangles** | **23,584 tris** (within 30,000 tri budget) |
| **`Body` Triangles** | 22,528 tris |
| **`Cells` Triangles** | 1,056 tris |
| **N-gons** | 0 |
| **UV Channels** | UV0 (`UVMap`), clean non-overlapping islands with margin bleed |
| **Transforms** | Applied (Location `(0,0,0)` on meshes, Rotation `(0,0,0)`, Scale `(1,1,1)`) |
| **Normals** | Consistent outward normals, WeightedNormal custom shading preserved in glTF |

---

## Axis Convention

- **Blender authoring space**: Hand-weapon convention (`+Z` up, `+X` out of the muzzle, `-Y` weapon right side, `+Y` weapon left side, firing hand palm center on the pistol grip at `(0, 0, 0)`).
- **glTF export (`Gun_TechShotgun.glb`)**: Exported with Blender 5.2's glTF 2.0 exporter at default settings (`export_yup=True`, metres, textures embedded).

---

## Scene Hierarchy — Parts & Pivots (Blender Space, Metres)

| Object Name | Type | Pivot / Location `(X, Y, Z)` | Description |
|---|---|---|---|
| `Body` | Mesh | `(0.000, 0.000, 0.000)` | Complete non-emissive weapon assembly: twin hollow large-bore barrels, blocky chamfered muzzle shroud, barrel clamp collars, accelerator busbar rails, machined receiver, 9 capacitor housings/bezels/clamps/bolts/latches, braided HV power cables, ribbed forward handguard, pistol grip, trigger guard & controls, polymer skeleton stock, cheek rest, and ribbed rubber butt pad. Uses `M_Gun_TechShotgun_Body`. |
| `Cells` | Mesh | `(0.000, 0.000, 0.000)` | Glowing parts only of all 9 capacitor cells (glowing blue charge strips tucked between cell clamps and receiver + recessed dark smoked glass windows with internal glowing capacitor coil bars). Aligned identically to `Body` root so game code can drive its emissive brightness independently while charging. Uses `M_Gun_TechShotgun_Cells`. |
| `Muzzle` | Empty | `(0.860, 0.000, 0.064)` | Centered between the two large-bore barrels at the muzzle tip (`+X` out). |
| `RailStart` | Empty | `(0.140, 0.000, 0.128)` | Rear end of the dorsal charge cells / accelerator rail arc path. |
| `RailEnd` | Empty | `(0.555, 0.000, 0.128)` | Front end of the dorsal charge cells / accelerator rail arc path. |
| `SupportGrip` | Empty | `(0.415, 0.000, 0.016)` | Support hand palm position under the flat, ribbed forward handguard (~0.355 m ahead of the trigger). |

---

## Materials & PBR Textures (2 Materials, 2048×2048)

All textures are procedurally generated and baked in Cycles (zero downloaded textures, zero baked lighting or baked shadows in BaseColor), saved alongside the asset and embedded inside `Gun_TechShotgun.glb` with proper glTF ORM packing (`occlusionTexture` and `metallicRoughnessTexture` reference the same packed ORM image).

### 1. `M_Gun_TechShotgun_Body` (assigned to `Body`)
- `T_Gun_TechShotgun_Body_BaseColor.png` — 2048×2048 sRGB unlit albedo (deep matte black shroud, dark parkerized gunmetal receiver/cells, raw alloy steel collars, straw-to-bronze-to-blue muzzle & rail heat discoloration, carbon soot inside bores, matte black fiberglass polymer stock & stippled grip, rubber butt pad, weathered yellow/blue industrial clips & hazard caution stripes, subtle crevice frontier dust, chipped steel edge wear, light rust flecks).
- `T_Gun_TechShotgun_Body_Normal.png` — 2048×2048 OpenGL (`+Y`) tangent-space normal map (brushed machining grain, hairline scratches, tactile grip Voronoi stippling, diagonal braided cable weave, fine polymer mold grain, micro-bevel softening).
- `T_Gun_TechShotgun_Body_ORM.png` — 2048×2048 Linear packed ORM (`R` = Ambient Occlusion, `G` = Roughness including finger-grease sheen on grip/handguard/cheek rest, `B` = Metallic).

### 2. `M_Gun_TechShotgun_Cells` (assigned to `Cells`)
- `T_Gun_TechShotgun_Cells_BaseColor.png` — 2048×2048 sRGB unlit albedo (dark smoked glass windows + pale electric-blue charge strip diffusers).
- `T_Gun_TechShotgun_Cells_Normal.png` — 2048×2048 OpenGL (`+Y`) tangent-space normal map (subtle glass surface micro-smudges & bevels).
- `T_Gun_TechShotgun_Cells_ORM.png` — 2048×2048 Linear packed ORM (`R` = AO, `G` = glossy glass / frosted strip Roughness, `B` = Metallic).
- `T_Gun_TechShotgun_Cells_Emissive.png` — 2048×2048 sRGB pale electric-blue emissive map (segmented charge strips + internal capacitor coil bars behind dark smoked glass; scales cleanly to 5x+ brightness during the 1.2 s railgun charge).

---

## Previews & Contact Sheet

All previews were rendered at `1600×1200` in Cycles from `Gun_TechShotgun.glb` re-imported into a fresh Blender 5.2 scene:
- `preview_front.png` — Front muzzle view showing the twin recessed carbon-sooted bores, blocky chamfered shroud, and side cell profile.
- `preview_side.png` — Full right-side profile (`1.15 m` silhouette).
- `preview_34.png` — Hero three-quarter above-front view (idle emissive).
- `preview_close.png` — Detail close-up on capacitor cells, dark glass windows, blue charge strips, braided cables, hex bolts, and hazard stripe badge.
- `preview_charged.png` — Charged state preview with `M_Gun_TechShotgun_Cells` emissive driven to **5x brightness** (`1.6 -> 8.0`) + subtle fog-glow bloom.
- `preview_scale.png` — Real-world scale check alongside a plain `1.80 m` neutral grey human silhouette.
- `contact_sheet.jpg` — 2×3 composite grid (`2399×1206`, JPEG quality 85) of all six previews.

### Animation (`preview_anim.gif`)
- **Skipped as instructed in `BRIEF.md`**: *"This asset has no moving parts and no animation: skip `preview_anim.gif` and say so in README.md."*

---

## Reproducible Build Pipeline

All build scripts are included in this folder. To regenerate the entire asset and all previews from scratch using Blender 5.2 and Python (Pillow):

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P build_gun_techshotgun.py
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P bake_and_export.py
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P render_previews.py
python make_contact_sheet.py
```

---

## Status / Unfinished Items

- **None** — all required deliverables, textures, GLB verification checks, previews, contact sheet, and multi-pass visual self-critique refinements are complete.
