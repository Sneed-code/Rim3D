# PianoNeon — Rim3D Colony Concert Grand Piano

Game-ready, photoreal 3D concert grand piano and matching diamond-tufted leather piano bench designed for **Rim3D** (Unreal Engine 5.8). Styled as a well-loved frontier colony centrepiece: deep glossy black lacquer with subtle hand-buffed polish swirl marks, hairline scratches, sparse chipped wood at exposed corners, frontier dust settled in upward-facing crevices, and slightly tarnished solid brass hardware.

---

## Final Dimensions (Metres)

- **Overall Assembly (Piano + Bench, Open Lid)**:
  - **X (Width)**: `1.611 m` (`[-0.827, +0.784]`) — fits well inside the `2.6 m` limit
  - **Y (Length)**: `2.876 m` (`[-1.426, +1.450]`) — centred on `Y ≈ 0`, fits cleanly inside the `2.9 m` limit
  - **Z (Height)**: `1.983 m` (`[0.000, +1.983]`) — bottom of brass casters and bench ferrules sit cleanly at `z = 0.000 m`; closed-lid body height is `0.994 m` (`~1.0 m`), with the main lid propped open at `38°` on its long prop stick
- **Piano Body Footprint**: `1.55 m (X) × 2.30 m (Y)` (keyslip at `y = -0.87 m` to curved tail at `y = +1.43 m`)
- **Matching Concert Bench**: `0.86 m (X) × 0.38 m (Y) × 0.496 m (Z)`, positioned at `y = -1.23 m` in front of the keyboard

---

## Geometry & Mesh Stats

- **File**: `PianoNeon.glb` (glTF 2.0 binary, textures embedded, Blender default `+Y` up export)
- **Triangle Count**: `73,928` triangles (`40,438` vertices, `41,565` faces — comfortably within the `90,000` tri budget)
- **Topology**: Quads & triangles only (`0` n-gons), consistent outward normals, weighted beveled normals for distortion-free glossy reflections, non-overlapping UV0 per material, applied transforms (`location = (0, 0, 0)`, `rotation = (0, 0, 0)`, `scale = (1, 1, 1)`)
- **Modeled Anatomy**:
  - Asymmetric concert grand curved rim (straight left bass spine, S-curve right bentside, rounded tail), lower stepped moulding, underside radial star-bracing, sculpted S-curved cheek blocks, key slip, nameboard with crimson felt strip, folded-back curved fallboard
  - Propped-open main lid with folded-back front flap, 3 brass spine hinges, 3 brass flap hinges, long tapered prop stick + brass lid cup socket + folded secondary half-stick
  - 3 turned/tapered concert legs with brass ferrules & heavy double-wheel brass casters
  - Suspended pedal lyre with twin turned columns, 3 vertical brass push rods, 2 diagonal rear brace struts, and 3 sculpted curved brass pedals (Una Corda, Sostenuto, Damper) in crimson felt-lined brass slots
  - Full **88-key concert keyboard**: 52 individually beveled ivory-tinted white keys (with realistic `15.2 cm` visible length and warm middle-octave finger wear) and 36 raised tapered satin-ebony black keys (`10.0 cm`)
  - Ornamented 3D carved fretwork music desk (arched serpentine top crest, pierced diamond lattice, rosettes, central brass-strung lyre medallion) holding draped double-page open sheet music with blank 5-line musical grand staves (no readable text)
  - Full open interior: crowned Sitka spruce soundboard (diagonal grain), curved treble bridge and elevated bass bridge with bridge pins, sculptural metallic gold cast-iron harp plate with 5 radiating struts, 5 circular beveled soundholes, perimeter bolts, staggered rows of steel tuning pins with crimson felt bushings, overstrung spun copper-wound bass strings crossing cleanly above bright steel treble strings, crimson tail-listing felt, and banked black/red/white-felt dampers with vertical wire stems
  - Matching concert bench with beveled lacquered apron, side brass height-adjustment knobs, 4 turned legs with brass ferrules, and 3D diamond-tufted black calfskin leather cushion (10 recessed tuft buttons, creases, welt piping)

---

## Parts & Pivots

- **`Body`**: Single joined mesh object (per brief: `Separate parts: none (one Body)`), origin / pivot at `(0.000, 0.000, 0.000)` (footprint centre on floor `z = 0`).

---

## Materials & PBR Textures (3 Materials, 9 Maps — Embedded in GLB & Saved Locally)

All textures are procedurally synthesized from Cycles OPTIX baked geometry masks (`BaseColor` is clean sRGB albedo with **no baked lighting, shadows, or AO**; `Normal` is OpenGL `+Y`; `ORM` packs `R = Ambient Occlusion`, `G = Roughness`, `B = Metallic`).

| Material | Resolution | Files | Surfaces |
| :--- | :--- | :--- | :--- |
| `Mat_PianoBody` | `4096 × 4096` | `PianoNeon_Body_BaseColor.png`<br>`PianoNeon_Body_Normal.png`<br>`PianoNeon_Body_ORM.png` | Glossy black lacquer case, lid, flap, legs, lyre, fretwork music desk, bench frame, tufted black leather cushion, tarnished brass fittings, red felt trim, underside dark wood |
| `Mat_PianoInterior` | `2048 × 2048` | `PianoNeon_Interior_BaseColor.png`<br>`PianoNeon_Interior_Normal.png`<br>`PianoNeon_Interior_ORM.png` | Sitka spruce soundboard, maple bridges & pinblock, gold cast-iron harp plate, steel treble strings & tuning pins, copper-wound bass strings, black/white/red dampers, red tail listing felt |
| `Mat_KeysMusic` | `2048 × 2048` | `PianoNeon_KeysMusic_BaseColor.png`<br>`PianoNeon_KeysMusic_Normal.png`<br>`PianoNeon_KeysMusic_ORM.png` | 52 ivory-tinted white keys, 36 satin-ebony black keys, key shanks & dark keywell, crimson nameboard felt, draped aged sheet music (blank staves) |

---

## Axis Convention

- **Authoring (Blender)**: Building convention — `+Z` up, footprint centred on `(0, 0)`, bottom resting at `z = 0`, front (keyboard side where the colonist sits) facing `-Y`, bass straight spine on `-X` (player's left), curved bentside & open lid facing `+X` (player's right).
- **Export (`PianoNeon.glb`)**: Standard glTF 2.0 (`+Y` up, metres, right-handed), exported using Blender 5.3's default glTF 2.0 exporter with `export_yup=True` and embedded textures.

---

## Previews & Deliverables

All previews were rendered in Cycles (OPTIX GPU) from `PianoNeon.glb` freshly re-imported into a clean factory-startup Blender 5.3 scene:

- `PianoNeon.glb` — Final game-ready glTF binary
- `preview_front.png` (`1600 × 1200`) — Front view (`-Y` keyboard side)
- `preview_side.png` (`1600 × 1200`) — Side profile (`+X` open bentside)
- `preview_34.png` (`1600 × 1200`) — Hero three-quarter from above-front
- `preview_close.png` (`1600 × 1200`) — Close-up of tufted leather bench, brass pedals, lyre, and lacquer wear
- `preview_keys.png` (`1600 × 1200`) — Close-up of 88-key keyboard, carved fretwork music desk, and open sheet music
- `preview_inside.png` (`1600 × 1200`) — Close-up of gold cast-iron harp plate, soundholes, crossing copper/steel strings, tuning pins, dampers, and spruce soundboard
- `preview_scale.png` (`1600 × 1200`) — Scale verification beside a `1.80 m` plain grey human silhouette
- `contact_sheet.jpg` (`2400 × 900`, quality 85) — All 7 previews + spec summary in a 4×2 grid
- `preview_anim.gif` (`640 × 480`, 36 frames) — Smooth 360° turntable loop

---

## Build Scripts (Full Reproducibility)

Run from this folder using Blender 5.3 (background mode) and Python 3 (`numpy`, `Pillow`):

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_geometry.py
python generate_textures.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P export_glb.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py -- --turntable
python make_deliverables.py
```

---

## Status / Unfinished Items

None — all required geometry, UVs, PBR textures, GLB export, previews, contact sheet, turntable GIF, and self-critique polish passes are complete.
