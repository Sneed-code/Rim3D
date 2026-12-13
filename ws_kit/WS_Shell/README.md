# WS_Shell | Vehicle workshop

Open **WS_Shell.glb** to inspect the assembled shell. It contains 258 placed wall and door cells, including the two office levels and the divider. The 25 unique intact meshes are instanced at the transforms in `layout.json`. This is the closed pose, with 2,611,100 visible triangles. The other workshop runs appear only as neutral context boxes in the assembly renders.

For game import use **pieces/**. Each GLB contains the default scene **Intact** and the alternate scene **Fracture**. Some importers load both scenes into one collection hierarchy. Enable just one set at a time. The main object has the filename stem. Each door also has a separate `_Leaf`. The 220 debris objects use `__C01` numbering local to each piece. No skeleton, additional empties or baked animation is needed.

## Coordinates and fit

All listed dimensions and pivots are Blender metres. Local +Z is up and −Y is outside. The origin is the centre of the cell at floor level. The GLB uses the standard Y-up transform (x, z, −y). All 20 footprints are one square metre. The layout takes precedence over the drawings, with 3 m levels, a 20 × 16 × 9 m grid and a nominal 0.5 m wall band. Steel ledgers extend 200 mm under the datum. Assembled bounds including them and the roof elbows are −9.9315 to 9.902 in X, −7.950 to 7.902 in Y and −0.200 to 9.382 in Z, or **19.8335 × 15.852 × 9.582 m**. The shell alone stops inside the perimeter cells.

### Motion

| Leaf | Local pivot in m | Full motion |
|---|---|---|
| WS_D_Person_Leaf | (−0.37, 0.25, 0) | +100° about Z into the bay |
| WS_D_PersonInterior_Leaf | (−0.37, 0.25, 0) | +100° about Z |
| WS_D_Office_Leaf | (−0.37, 0.25, 0) | +100° about Z |
| WS_D_RollerBay_Leaf | (0, −0.124, 0) | +3.0 m along Z |
| WS_D_RollerSmall_Leaf | (0, −0.124, 0) | +2.5 m along Z |

Drive all ten main leaves together. Clip the raised section at the storey boundary as it enters the closed upper curtain. For a side door, drive its three adjacent leaves together and clip the excess above 2.7 m. Door guides are on the jambs. `rig.json` maps the five part definitions to the twenty installed leaves, including world pivots. `pieces.json` includes each local bound, material list, centre of mass, effective volume and mass.

### Geometry

| Piece | Full X × Y × Z in m | Intact triangles | Chunks | Debris triangles |
|---|---:|---:|---:|---:|
| WS_D_Office | 1.0000 × 0.7770 × 3.2000 | 9,960 | 13 | 10,180 |
| WS_D_Person | 1.0000 × 0.9371 × 3.2000 | 13,064 | 13 | 13,284 |
| WS_D_PersonInterior | 1.0000 × 0.7770 × 3.2000 | 9,960 | 13 | 10,180 |
| WS_D_RollerBay | 1.0000 × 0.7500 × 3.2000 | 12,304 | 10 | 12,656 |
| WS_D_RollerSmall | 1.0000 × 0.7830 × 3.2000 | 13,356 | 10 | 13,664 |
| WS_W_Corner | 0.9020 × 0.9020 × 3.2000 | 11,060 | 14 | 11,236 |
| WS_W_Divider_A | 1.0000 × 0.9415 × 3.2000 | 9,348 | 10 | 9,524 |
| WS_W_Divider_B | 1.0000 × 0.9122 × 3.2000 | 14,632 | 11 | 14,808 |
| WS_W_Jamb | 1.0000 × 0.7880 × 3.2000 | 10,948 | 10 | 11,124 |
| WS_W_Louvre | 1.0000 × 0.9315 × 3.2000 | 11,252 | 13 | 11,428 |
| WS_W_OfficeGlazed | 1.0000 × 0.8060 × 3.2000 | 7,360 | 11 | 7,580 |
| WS_W_Pipes_L0 | 1.0000 × 0.9500 × 3.2000 | 18,316 | 11 | 18,492 |
| WS_W_Pipes_L1 | 1.0000 × 0.9500 × 3.2000 | 15,672 | 12 | 15,848 |
| WS_W_Pipes_L2 | 1.0000 × 0.9500 × 3.5820 | 16,696 | 11 | 16,872 |
| WS_W_Plain_A | 1.0000 × 0.7750 × 3.2000 | 8,236 | 8 | 8,412 |
| WS_W_Plain_B | 1.0000 × 0.7780 × 3.2000 | 9,588 | 8 | 9,764 |
| WS_W_Plain_C | 1.0000 × 0.7750 × 3.2000 | 10,048 | 8 | 10,224 |
| WS_W_RollerHeader | 1.0000 × 0.7930 × 3.2000 | 10,256 | 10 | 10,432 |
| WS_W_RollerUpper | 1.0000 × 0.5760 × 3.2000 | 12,304 | 10 | 12,656 |
| WS_W_Tee | 1.0000 × 0.7750 × 3.2000 | 8,672 | 14 | 8,848 |

The library uses **233,032 intact triangles** before placement. The 700 mm drum sits in a recess behind the header fascia to keep the hood inside the cell. The frame of a continuous roller bay is its threshold, ledger and shared jambs. A full frame on each individual curtain would put posts across the opening.

## Surface library

Each material has three embedded 4096 × 4096 PNGs. Paths follow `textures/T_<material>_BaseColor.png`, `_Normal.png` and `_ORM.png`. Use sRGB for colour and linear data for the other two. Normal is tangent-space OpenGL +Y. Flip green once when converting to a DirectX normal. ORM channels are ambient occlusion, roughness and metallic. These parts have no emissive surfaces.

| Material | Use |
|---|---|
| WS_S_Clad | Brown-grey exterior plate, fastener runoff and seam oxidation |
| WS_S_Bleed | Wet oxidised sheet with a mud and algae tide line |
| WS_S_Lining | Galvanised lining, patches and door skins |
| WS_S_Shutter | Brushed rolled strip, horizontal mill marks and scattered oxidation |
| WS_S_Foundry | Steel, graphite, amber, elastomer, oxide-red and warning trims |
| WS_S_Glass | Opaque reflective wired blue-grey glazing |
| WS_S_Inside | Rough oxidised fracture edges and fibrous infill |

UV0 is reusable trim and planar material space at nominal 1024 texels per metre, with intentional reuse across modules. Maps are made locally with seeded multi-scale noise, rain paths, wear masks, scratches and height gradients. The base pigments contain no baked lighting. Instance repetition is most apparent on long runs of identical curtain or patched modules.

## Breakage and review

Torn panel paths separate the front and rear skins along matched edges. The two sets share exterior triangles. Cut caps use the Inside material. Fracture objects are rigid groups of closed fabricated parts. Some fittings and beam lengths separate as units at their mounts. These are pre-cut rest poses, without simulated bending or impact deformation. Stock is joined as closed mesh islands. Contact faces, recessed fittings and small assembly intersections can remain within the fabrication. A collision decomposition or runtime physics test in Unreal is outside this package. Mass is an estimate based on 7850 kg/m³ for steel and 2500 kg/m³ for glass. Hollow sections use effective metal fractions and small hardware is treated as steel.

`scripts/check.py` checks the embedded image hashes, UV areas, triangulation, origins and correspondence of every exterior triangle to the reassembled chunks. Results are in `verification.json`. The build checks edge incidence, winding and positive volume before export. `scripts/fit.py` verifies the 258 transforms, all 263 horizontal connections, door span and installed pivots.

The previews are CPU Cycles renders from Blender 5.3.1 re-imports, with 64 adaptive samples and denoising. The catalogue views use a grey studio, with a shared clean background plate outside the render region on the memory-limited runs. Distant views use filtered texture mip levels. The service close-up uses the full 4K sources. The five root previews study the adjoining personnel and pipe modules. The scale figure is 1.8 m tall. See `previews/assembly_front.png`, `assembly_back.png`, `assembly_inside.png`, `assembly_close.png` and `door_open.png` for the building views.

### Art review

The first assembled shutter showed repeated dark rivulet marks at one-metre intervals. The revision replaces the lining texture on the three curtain modules with a dedicated brushed strip material. The entrance gained a bolted vision-light surround, a recessed reader with a keypad, a protected cable, a contrasting grip and a striped threshold warning. The outside view now looks into the recess from the latch side. The assembly renders also use narrower neutral wall-base proxies so they do not mask the cladding joints, and an interior viewpoint just ahead of the lift posts. All affected meshes were exported, checked and rendered again.

## Rebuild

Use Windows Python with NumPy, SciPy, OpenCV and Pillow, plus Blender 5.3.1 at the path in `scripts/run.py`. From this directory run `python scripts/remake.py`. This regenerates assets and previews in place. Keep the supplied layout alongside the scripts. `finish.py` creates the materials, `stock.py` and `parts.py` define geometry, and `build.py` uses Blender’s glTF exporter before splitting the two scene lists. `origins.py` restores tiny translations rounded off by the exporter. `combine.py` links exported meshes and textures into the single assembled file. The intermediate logs and render cache under `work/` are disposable.

