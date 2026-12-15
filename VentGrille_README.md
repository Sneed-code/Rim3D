# VentGrille — Rim3D Colony Asset

Photorealistic, game-ready through-wall industrial ventilation grille built for **Rim3D** (Unreal Engine 5.8). Designed for the top third of a `1.0 × 0.5 × 3.0 m` colony wall, featuring a `2 cm` thick hot-dip galvanised steel through-wall sleeve with rolled stiffening grooves and seams, identical flanged & stepped louvre grilles on both `-Y` and `+Y` faces (`10` roll-formed downward-angled blades per face blocking horizontal sightlines), fine woven metallic insect screens behind the blades, four hex-slotted corner mounting screws with washers per face, weathered industrial sage-slate paint with chipped bevels, settled tropical dust on the louvres, crusty iron-oxide rust blooming at the screw heads, dark airflow grime streaks under each grille, weathered `V-04` stencil / alignment ticks, and delicate corner cobwebs.

---

## Final Dimensions (Metres)

| Dimension | Span (Blender Axes) | Size (m) |
| --- | --- | --- |
| **Width (X)** | `-0.4320` to `+0.4320` | **0.864 m** (flange `0.860 m` + `2 mm` gasket lip) |
| **Depth (Y)** | `-0.2900` to `+0.2900` | **0.580 m** (`0.500 m` wall sleeve + `0.040 m` proud per face) |
| **Height (Z)** | `+1.9680` to `+2.8820` | **0.914 m** (flange `0.910 m` + `2 mm` gasket lip) |
| **Wall Opening Filled** | `X [-0.40, +0.40]`, `Y [-0.25, +0.25]`, `Z [2.00, 2.85]` | **0.800 × 0.500 × 0.850 m** (sleeve thickness `0.020 m`) |

---

## Mesh & Topology Stats

- **Exported File**: `VentGrille.glb` (glTF 2.0 binary, default Blender exporter settings: `+Y` up, embedded textures)
- **Triangles**: **5,430** (budget: `12,000`)
- **Polygons**: `2,739` (`0` n-gons, `0` zero-area faces, consistent outward normals)
- **Vertices**: `3,324`
- **UV Channels**: `UV0` (`UVMap`) — deterministic, isotropic, **0 geometric overlaps** across all polygons in both materials
- **Transforms**: Applied (`Location = (0, 0, 0)`, `Rotation = (0, 0, 0)`, `Scale = (1, 1, 1)`)

---

## Parts & Pivots

| Object Name | Pivot / Origin (Blender) | Notes |
| --- | --- | --- |
| `Body` | `(0.0, 0.0, 0.0)` | Single static mesh object (no moving parts, no animation). Origin sits at the floor centre (`z = 0`) of the `1.0 × 0.5 m` wall cell footprint so the vent automatically aligns at `z = 2.00..2.85 m` when placed on a wall cell. |

---

## Axis Convention

- **Building / Architectural Prop Convention**:
  - **In Blender**: `+Z` up, metres, footprint centred on `(0, 0, 0)`, floor at `z = 0`, primary front face pointing toward **`-Y`** (and symmetric identical grille on **`+Y`** so it reads identically from both rooms).
  - **In `VentGrille.glb`**: Exported with Blender's default glTF 2.0 `+Y` up conversion (`export_yup=True`), which maps cleanly into Unreal Engine 5.8 and standard glTF viewers.

---

## Materials & PBR Texture List (2 Materials, 2048×2048)

All textures are 100% procedurally generated via Python (`NumPy` + `Pillow`) plus raytraced Cycles Ambient Occlusion baked exclusively into the ORM Red channel (**no baked lighting, shadows, or AO in BaseColor**).

### 1. `VentGrille_Main` (Opaque — Galvanised Steel Sleeve, Painted Flanged Frames, Louvre Blades, Screws, Gasket)
| File | Resolution | Color Space | Channels / Notes |
| --- | --- | --- | --- |
| `VentGrille_BaseColor.png` | `2048 × 2048` | sRGB | Pure unlit albedo: weathered sage-slate paint, crystalline zinc spangle steel, gritty blade dust, screw rust, airflow grime streaks, `V-04` stencil, neoprene gasket |
| `VentGrille_Normal.png` | `2048 × 2048` | Non-Color (Linear) | Tangent-space OpenGL (`+Y` green up): paint-chip steps, orange-peel grain, miter weld seams, sleeve rivets, pitted rust, brushed metal |
| `VentGrille_ORM.png` | `2048 × 2048` | Non-Color (Linear) | Packed ORM — `R`: Raytraced Ambient Occlusion (linked via `glTF Material Output`), `G`: Roughness, `B`: Metallic |

### 2. `VentGrille_Screen` (Alpha-Blended, Double-Sided — Woven Metallic Insect Mesh & Cobwebs)
| File | Resolution | Color Space | Channels / Notes |
| --- | --- | --- | --- |
| `VentGrille_Screen_BaseColor.png` | `2048 × 2048` | sRGB (RGBA) | Woven oxidised steel wire insect screens with corner dust/lint + organic dusty cobweb silk strands (`A` = opacity) |
| `VentGrille_Screen_Normal.png` | `2048 × 2048` | Non-Color (Linear) | Tangent-space OpenGL (`+Y` green up): over-under plain-weave wire relief & silk depth |
| `VentGrille_Screen_ORM.png` | `2048 × 2048` | Non-Color (Linear) | Packed ORM — `R`: Occlusion, `G`: Roughness, `B`: Metallic |

---

## Preview Deliverables (Rendered from Re-Imported `VentGrille.glb`)

- `preview_front.png` — `1600 × 1200` straight-on front (`-Y`) view
- `preview_side.png` — `1600 × 1200` profile side (`+X`) view showing sleeve & dual `4 cm` proud grilles
- `preview_34.png` — `1600 × 1200` three-quarter above-front view
- `preview_close.png` — `1600 × 1200` macro detail view (rusted corner screw, chipped bevel, dusty blades, woven insect mesh, draped cobweb)
- `preview_scale.png` — `1600 × 1200` scale check with `1.80 m` grey human silhouette and preview-only `1.0 × 0.5 × 3.0 m` grey wall (`0.80 × 0.85 m` opening at `z = 2.00`)
- `preview_anim.gif` — 36-frame smooth `360°` turntable animation
- `contact_sheet.jpg` — `2400 × 1200` (`2 × 3` grid, JPEG quality 85) combining all 5 views + spec card

---

## Self-Critique Improvement Pass Summary

After rendering Pass 1, a critical art-director review identified and fixed the following items in Pass 2:
1. **Galvanised steel spangle scale**: Refined crystalline zinc Voronoi spangle to authentic `~8–15 mm` facets at 1024px base resolution, replacing oversized Pass 1 polygons.
2. **Surface micro-realism & edge wear**: Added pixel-level micro-grit, crisp dust particulate, fine scratches, and razor-sharp irregular paint-chip flakes with a dark primer rim and weathered metallic roughness (`0.32–0.54`), eliminating cloudy noise and chrome-like edge bands.
3. **Cobweb placement & sleeve hardware**: Repositioned cobweb cards cleanly across the corner reveal & outer blade lips so silk strands never slice through solid louvre blades; upgraded side sleeve tabs into sleek longitudinal stiffening ribs.
4. **Camera framing & scale reference wall**: Pulled back camera framing across `front`, `side`, `34`, `scale`, and the turntable GIF so no edges are clipped; rebuilt the preview-only scale wall as a seamless single-piece manifold mesh with zero horizontal seams and balanced studio exposure.

---

## Rebuilding the Asset

All build scripts are included in this folder. To regenerate the mesh, baked AO, 2048 PBR textures, `VentGrille.glb`, studio previews, `preview_anim.gif`, and `contact_sheet.jpg` from scratch:

```powershell
python build_all.py
```

(Uses Blender 5.x in background mode: `blender -b --factory-startup -P <script>.py`.)

---

## Unfinished Items

None. All geometry, UV, texture, GLB export, preview, animation, contact sheet, and self-critique quality requirements are complete.
