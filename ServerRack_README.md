# ServerRack — Rim3D Game-Ready 3D Asset

A photoreal, game-ready **42U 19-inch server/computer rack** built for **Rim3D** (Unreal Engine 5.8, tropical frontier colony setting, year 6650). Features weathered black powder-coated steel with chipped edges, subtle side-panel dents, frontier red-ochre dust, light rust, a perforated hex-mesh front door with a tinted tempered glass inset and lever lock, ~15U of 1U/2U rack servers with individually modelled hot-swap drive caddies, a 48-port switch and patch panel with bundled blue and yellow Cat6 patch cables cinched by Velcro ties, a brushed-aluminum KVM console drawer, a 4U UPS with a glowing status LCD, blanking panels, vented top with cable brush entries, casters and levelling feet, and a perforated rear hex-mesh door enclosing dual 0U PDUs, IEC plugs, and thick power cables.

---

## Final Dimensions (Real-World Scale, Metres)

- **Bounding Box Size (X × Y × Z)**: `0.636 m × 0.9535 m × 2.0521 m`
  - **X (Width)**: `-0.3180 m` to `+0.3180 m` (`0.636 m`, cabinet shell `0.620 m` + side louvers/latches)
  - **Y (Depth)**: `-0.4785 m` to `+0.4750 m` (`0.9535 m`, including closed front/rear doors and lever lock handle)
  - **Z (Height)**: `0.0000 m` to `+2.0521 m` (`2.0521 m`, resting on four swivel casters and four threaded levelling feet at `z = 0`)
- **Verified against**: 1.80 m reference human silhouette (`preview_scale.png`).

---

## Geometry & Triangle Count

- **Total Triangles**: **36,352** (strictly within the **40,000** triangle budget)
- **N-gons**: **0** (all quads/tris, consistent outward normals, applied scale `(1, 1, 1)`)
- **UVs**: Clean, strictly non-overlapping `UV0` per material (no lightmap `UV1`).

| Mesh Object | Triangles | Vertices | Pivot (Blender World X, Y, Z m) | Notes |
|---|---:|---:|---|---|
| `ServerRack_Body` | 34,136 | 20,704 | `(0.0000, 0.0000, 0.0000)` | Cabinet frame, dented side panels, vented roof & cable brushes, casters/feet, 19" rails, 15U of 1U/2U servers + drive caddies, 48-port switch, patch panel, blue/yellow patch cables + Velcro ties, KVM drawer, 4U UPS, blanking panels, dual rear 0U PDUs + plugs & thick power cables |
| `ServerRack_FrontDoor` | 1,444 | 800 | `(-0.3020, -0.4410, 1.0450)` | Left-hinge pivot (`-Z` rotation swings door smoothly outward toward `-Y`/`-X`); rests closed at `0°` |
| `ServerRack_RearDoor` | 772 | 420 | `(+0.3020, +0.4410, 1.0450)` | Right-hinge pivot (`-Z` rotation swings door smoothly outward toward `+Y`/`+X`); rests closed at `0°` |
| **Total** | **36,352** | **21,924** | — | — |

---

## Axis Convention

- **Blender authoring space**: `+Z` up, metres, building/large-prop convention — footprint centred on the origin `(0, 0, 0)`, bottom resting at `z = 0`, **front facing `-Y`**, **back facing `+Y`**.
- **Exported `ServerRack.glb`**: Exported with Blender 5.3's glTF 2.0 exporter at default settings (`export_yup=True`, Y-up as required by the glTF 2.0 specification, embedded textures).

---

## Materials & PBR Textures (3 Materials, 2048×2048)

All textures are procedurally generated (`generate_textures.py`) using Cycles OPTIX-baked geometric AO, edge curvature, and 3D world-position masks. **BaseColor maps contain zero baked lighting, shadows, or AO** (geometric AO is packed strictly into `ORM.R`). All Normal maps are **OpenGL (`+Y` up)**.

### 1. `M_ServerRack_Main` (Opaque PBR + Emissive)
- `T_ServerRack_Main_BaseColor.png` — 2048×2048, sRGB (RGB)
- `T_ServerRack_Main_Normal.png` — 2048×2048, Linear, OpenGL (`+Y`)
- `T_ServerRack_Main_ORM.png` — 2048×2048, Linear (`R` = Ambient Occlusion, `G` = Roughness, `B` = Metallic)
- `T_ServerRack_Main_Emissive.png` — 2048×2048, sRGB (green, amber, blue, and one red status LEDs + soft cyan/amber UPS LCD display; no readable text)

### 2. `M_ServerRack_HexMesh` (Alpha Masked `MASK`, `alphaCutoff = 0.5`)
- `T_ServerRack_HexMesh_BaseColor.png` — 2048×2048, sRGB (RGBA; crisp hexagonal perforation alpha mask)
- `T_ServerRack_HexMesh_Normal.png` — 2048×2048, Linear, OpenGL (`+Y`, beveled punched hex rims)
- `T_ServerRack_HexMesh_ORM.png` — 2048×2048, Linear (`R` = AO, `G` = Roughness, `B` = Metallic)

### 3. `M_ServerRack_Glass` (Alpha Blended `BLEND`, Tinted Tempered Glass)
- `T_ServerRack_Glass_BaseColor.png` — 2048×2048, sRGB (RGBA; clear smoky tint with subtle perimeter dust and finger smudges)
- `T_ServerRack_Glass_Normal.png` — 2048×2048, Linear, OpenGL (`+Y`, optical tempered glass with faint micro-scratches)
- `T_ServerRack_Glass_ORM.png` — 2048×2048, Linear (`R` = AO, `G` = Roughness, `B` = Metallic)

---

## Deliverable Files

- `ServerRack.glb` — Final glTF 2.0 binary with embedded textures
- `T_ServerRack_*.png` — Full 2048×2048 PBR & emissive texture set (10 PNG files across 3 materials)
- `preview_front.png` — 1600×1200 front (`-Y`) studio render (re-imported from GLB)
- `preview_side.png` — 1600×1200 side (`-X`) studio render (re-imported from GLB)
- `preview_34.png` — 1600×1200 three-quarter above-front studio render (re-imported from GLB)
- `preview_close.png` — 1600×1200 detail close-up render (lock, hex-mesh, tinted glass, switch, patch cables + Velcro ties, KVM, drive caddies, LEDs)
- `preview_scale.png` — 1600×1200 scale comparison render with plain 1.80 m grey human silhouette
- `preview_back.png` — 1600×1200 rear three-quarter (`+Y`) render showing rear hex-mesh door, PDUs, and power cables
- `preview_anim.gif` — 36-frame turntable animation including smooth front-door hinge pivot demonstration
- `contact_sheet.jpg` — 2×3 preview grid (`2400 × 1256`, JPEG quality 85)
- `build_server_rack.py`, `generate_textures.py`, `render_previews.py` — Complete reproducible build, texture synthesis, and preview rendering scripts

---

## Rebuilding from Source

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_server_rack.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
```

---

## Status / Notes

- All brief requirements are complete and verified against the re-imported `ServerRack.glb`. Nothing is unfinished.
