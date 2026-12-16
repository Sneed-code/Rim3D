# SideTableRadio

Game-ready, photoreal PBR 3D prop asset for **Rim3D** (Unreal Engine 5.8) depicting a weathered hardwood colony side table topped with an aged mid-century shortwave valve radio, crocheted lace doily, small brass desk clock, glass of water, and a slightly turned framed abstract landscape photo.

## Final Dimensions (metres)
- **Overall Asset Bounding Box (including raised telescopic aerial & floor-coiled power cord)**:
  - **X**: `0.6391 m` (`-0.3495` to `+0.2895`)
  - **Y**: `0.5108 m` (`-0.2300` to `+0.2808`)
  - **Z**: `1.3304 m` (`+0.0000` to `+1.3304`)
- **Component Dimensions**:
  - **Side Table**: `0.570 m (X) × 0.460 m (Y) × 0.620 m (Z)`
  - **Shortwave Valve Radio Cabinet**: `0.445 m (X) × 0.245 m (Y) × 0.298 m (Z)` (with raised 5-stage telescopic aerial extending to `Z = 1.330 m`)
  - **Brass Desk Clock**: `~0.072 m × 0.045 m × 0.092 m`
  - **Glass of Water**: `~0.066 m` rim diameter × `0.092 m` tall
  - **Framed Photo**: `~0.098 m × 0.128 m` (tilted back `12°` on hinged easel leg, yawed `-22°`)

## Geometry & Mesh Stats
- **Total Triangle Count**: **19,842 triangles** (budget: 40,000 triangles)
- **N-gons**: `0`
- **UVs**: Clean, strictly non-overlapping `UV0` packed by semantic material region; applied transforms (scale `1.0`), consistent outward normals.

## Part Names and Pivots (Blender World Coordinates, metres)
| Object Name | Triangles | Pivot (X, Y, Z) | Purpose / Motion |
| :--- | ---: | :--- | :--- |
| `SideTableRadio_Body` | 15,598 | `(0.0000, 0.0000, 0.0000)` | Main static assembly (table, doily, radio body/cabinet/peeling veneer/valves/cord, brass clock, water glass, framed photo) |
| `Table_Drawer` | 900 | `(0.0000, -0.1740, 0.5370)` | Sliding drawer with turned brass knob & rosette (slides along `-Y`) |
| `Radio_Aerial` | 560 | `(-0.2260, +0.1830, +0.9260)` | 5-segment chrome telescopic aerial whip (pivots at swivel hinge) |
| `Radio_Knob_01` | 616 | `(-0.2100, -0.0265, +0.6835)` | Knurled bakelite rotary knob #1 (rotates around `Y`) |
| `Radio_Knob_02` | 616 | `(-0.1360, -0.0265, +0.6835)` | Knurled bakelite rotary knob #2 (rotates around `Y`) |
| `Radio_Knob_03` | 616 | `(-0.0620, -0.0265, +0.6835)` | Knurled bakelite rotary knob #3 (rotates around `Y`) |
| `Radio_Knob_04` | 616 | `(+0.0120, -0.0265, +0.6835)` | Knurled bakelite rotary knob #4 (rotates around `Y`) |
| `Radio_BandSwitch` | 232 | `(+0.1000, -0.0265, +0.6835)` | Rotary band selector paddle switch (rotates around `Y`) |
| `Radio_TuningNeedle` | 88 | `(-0.0900, -0.0225, +0.7400)` | Red enameled tuning pointer & brass carriage (slides along `X`) |

## Materials & PBR Texture List (2048×2048, embedded in `SideTableRadio.glb`)
All BaseColor maps are clean sRGB albedo with no baked lighting or shadows. All Normal maps use OpenGL (`+Y`) tangent convention. ORM maps pack `R = Ambient Occlusion` (including Cycles geometric contact AO baked for `Main`), `G = Roughness`, `B = Metallic`.

1. **`M_SideTableRadio_Main`** (Opaque PBR + Emissive)
   - `T_SideTableRadio_Main_BaseColor.png` (`2048×2048`, sRGB) — scratched varnished hardwood, walnut veneer, exposed raw plywood, woven speaker cloth, backlit dial scale (ticks & numbers only), knurled bakelite, patinated brass, used chrome/steel, fibrous masonite, braided cord, clock dial, abstract landscape painting.
   - `T_SideTableRadio_Main_Normal.png` (`2048×2048`, OpenGL `+Y`)
   - `T_SideTableRadio_Main_ORM.png` (`2048×2048`, Non-Color: `R=AO`, `G=Roughness`, `B=Metallic`)
   - `T_SideTableRadio_Main_Emissive.png` (`2048×2048`, sRGB) — warm amber backlit tuning dial scale and warm orange vacuum-valve heater filaments visible through the open rear vent slots.
2. **`M_SideTableRadio_Doily`** (Alpha-blended open-work crocheted lace)
   - `T_SideTableRadio_Doily_BaseColor.png` (`2048×2048`, RGBA sRGB)
   - `T_SideTableRadio_Doily_Normal.png` (`2048×2048`, OpenGL `+Y`)
   - `T_SideTableRadio_Doily_ORM.png` (`2048×2048`, Non-Color: `R=AO`, `G=Roughness`, `B=Metallic`)
3. **`M_SideTableRadio_Glass`** (Transmissive PBR Glass & Water, `IOR = 1.38`, `Transmission = 0.96`)
   - `T_SideTableRadio_Glass_BaseColor.png` (`2048×2048`, sRGB)
   - `T_SideTableRadio_Glass_Normal.png` (`2048×2048`, OpenGL `+Y`)
   - `T_SideTableRadio_Glass_ORM.png` (`2048×2048`, Non-Color: `R=AO`, `G=Roughness`, `B=Metallic`)

## Axis Convention
- **Blender Source Convention**: Building/prop convention — footprint centred at origin `(0, 0, 0)`, bottom resting on `Z = 0`, `+Z` up, front facing `-Y`, real-world metres.
- **glTF Export (`SideTableRadio.glb`)**: Exported with Blender 5.3.1's default glTF 2.0 binary exporter (`+Y` up preserved as required by the glTF specification), textures embedded.

## Build Scripts & Reproducibility
All procedural build, texture, and preview scripts are included in this folder:
- `atlas_layout.py` — Shared UV atlas coordinate definitions.
- `generate_textures.py` — Procedural 2048×2048 PBR texture generator (NumPy/Pillow).
- `build_asset.py` — Blender 5.x headless geometry builder, UV packer, Cycles AO baker, and GLB exporter.
- `render_previews.py` — Re-imports `SideTableRadio.glb` into a fresh Cycles studio scene and renders `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png`, `contact_sheet.jpg`, and `preview_anim.gif`.

To rebuild from scratch:
```powershell
python generate_textures.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_asset.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py -- --anim
```

## Notes / Anything Not Finished
- All requirements in `BRIEF.md` are complete, including the self-critique improvement pass (which isolated Cycles AO baking from Doily/Glass textures to preserve open-work lace alpha and crystal-clear transmissive glass, refined walnut/hardwood grain direction and roughness, improved the curled peeling veneer and exposed plywood, eliminated framed-photo easel poke-through, deepened tuning dial amber contrast, corrected clock numeral aspect ratio, and adjusted studio camera framing across all previews).
