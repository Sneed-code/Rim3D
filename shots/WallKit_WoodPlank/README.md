# WallKit_WoodPlank

Photoreal modular sawn-plank tropical hardwood wall kit for **Rim3D** (Unreal Engine 5.8 / Nanite), depicting hand-built timber-framed colonial shiplap walls weathered by years of hot sun and tropical monsoon rain.

## Kit Constants (`kit.json`)

- **Wall thickness**: `0.25 m` (`0.20 m` timber frame + `0.025 m` horizontal shiplap cladding on each face)
- **Storey height**: `3.00 m` (15 courses at `0.20 m`, stacking cleanly across storeys via the top shiplap overlap tongue)
- **Course height (`course`)**: `0.20 m`
- **Stud spacing (`studSpacing`)**: `0.50 m`
- **Board thickness (`board`)**: `0.025 m`
- **Axes**: `X` along wall length, `Y` through wall thickness (`-Y` outward on cladding & trim), `+Z` up in Blender (exported Y-up in glTF with embedded 4K textures, scale `1.0`, origins centered on each piece's nominal box).

## Pieces (`WallKit_WoodPlank.glb`)

All 10 pieces are stored as separate mesh objects sharing a single PBR material (`WallKit_WoodPlank`), with clean triangulation (zero n-gons), consistent outward normals, and 100% non-overlapping `UV0`.

| Piece | Nominal (X × Y × Z, m) | Actual Bounds (X × Y × Z, m) | Triangles | Budget | Character & Modelled Detail |
|---|---|---|---|---|---|
| `Plank_A` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0291 × 0.2121` | 4,946 | 6,000 | Classic sun-silvered hardwood, outward cup, circular-saw arcs, 2 sound knots, end splits, edge chips, 6 rusty 3D nails |
| `Plank_B` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0293 × 0.2119` | 5,704 | 6,000 | Weathered driftwood grey-brown, inward cup & twist, **modelled fallen-out dead knot through-hole**, deep end split, bandsaw marks, subtle lichen, 6 nails |
| `Plank_C` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0273 × 0.2120` | 4,946 | 6,000 | Fresher replaced warm tropical brown ironbark/teak board, straighter, crisp circular-saw arcs, lighter rust halos, 6 nails |
| `Plank_D` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0300 × 0.2119` | 4,946 | 6,000 | Sun-bleached silver-taupe, **two clustered groups of insect bore holes + larval track**, chipped bottom arris, bandsaw chatter, 6 nails |
| `Plank_E` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0305 × 0.2119` | 5,698 | 6,000 | Damp lower-course base board: heavy moisture cup, dark mildew, green algae, capillary wetness, muddy splash-back dirt, **second smaller fallen-out dead knot hole**, 6 rusty nails |
| `Plank_F` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0290 × 0.2120` | 4,946 | 6,000 | Dark aged lower/mid transition board: reverse cup, checked knots, mildew & moderate algae/splash transition, subtle lichen, 6 nails |
| `Stud` | `0.05 × 0.200 × 1.00` | `0.0509 × 0.2016 × 1.0000` | 2,068 | 3,000 | Paler rough-sawn framing timber with coarse bandsaw chatter and **modelled bark edge (wane)** along one arris |
| `Plate` | `1.00 × 0.200 × 0.05` | `1.0000 × 0.2008 × 0.0518` | 2,068 | 3,000 | Rough-sawn top/bottom plate & window header timber with coarse bandsaw chatter and **modelled bark edge (wane)** |
| `CornerBoard` | `0.10 × 0.025 × 1.00` | `0.1018 × 0.0269 × 1.0000` | 1,808 | 3,000 | Vertical weathered trim board (`-Y` outward), subtle cupping & edge wear, forged cut-nail heads with vertical rust bleeding (proportioned to stretch cleanly to 3 m) |
| `EndBoard` | `0.25 × 0.025 × 1.00` | `0.2520 × 0.0280 × 1.0000` | 2,348 | 3,000 | Full-width `0.25 m` vertical end-cap trim board (`-Y` outward), cupping, knots, algae near base, dual vertical rows of rusty nails |

## Textures & Material (`WallKit_WoodPlank`)

One shared PBR material using a `4096 × 4096` non-overlapping atlas packed at **2,020 px/m** across all visible faces, framing faces, and end-grain caps (embedded directly in `WallKit_WoodPlank.glb` and saved under `textures/`):

- `textures/WallKit_WoodPlank_BaseColor.png` (`4096 × 4096`, sRGB): Pure albedo with zero baked directional lighting or shadows — silvered UV-bleached exposed wood transitioning to sheltered warm ironbark brown in the top shiplap rebate and bottom undercut, iron-tannin + burnt-orange downward rust drips, mildew, muted olive-green algae, tropical splash-back mud, bark/cambium wane, and cross-cut end-grain rings.
- `textures/WallKit_WoodPlank_Normal.png` (`4096 × 4096`, OpenGL `+Y`, Non-Color): Computed from the synchronized 4K millimetre heightfield combining Sobel + crisp central-difference gradients for raised late-wood grain terraces, fine wood splinters, open hardwood vessel pores, circular-saw / bandsaw kerf marks, splits, bore holes, and pitted nail crowns.
- `textures/WallKit_WoodPlank_ORM.png` (`4096 × 4096`, Non-Color): Packed `R` = Ambient Occlusion (micro-crevices, pores, splits, knot tunnels), `G` = Roughness (burnished late-wood ridges `~0.68`, eroded early-wood `~0.88`, damp base `~0.56`, matte splash dirt/algae `~0.95`, oxidized iron nail heads `0.42–0.90`), `B` = Metallic (`0.0` wood, `0.05–0.80` peeking bare iron on hammered nail crowns).

## How the Detail Was Built

1. **Synchronized Blueprint (`kit_spec.py`)**: Defines an exact, verified non-overlapping 41-region 4096 × 4096 atlas layout (`2,020 px/m` on all visible & framing surfaces, dedicated 72-tile rusty nail atlas, and dedicated knot-tunnel linings so 3D nail heads and knot interiors never overlap board UVs) alongside shared per-board coordinates for knots, dead knot holes, splits, edge chips, insect bore holes, nail positions, and bark wane.
2. **Procedural 4K PBR Synthesis (`generate_textures.py`)**: Synthesizes botanical tangential hardwood grain with potential-flow fiber deflection around knots, terraced late-wood ridges vs eroded early-wood troughs, multi-scale fibrous splinters, open tropical vessel pores, sweeping circular-saw arcs / bandsaw chatter, physical sun-bleaching vs sheltered rebate brown, gravity-aligned downward rust & tannin streaks, biological weathering (mildew, green algae, rare muted lichen), capillary base wetting + mud splash-back, and bark-wane furrows. Outputs a synchronized float32 heightfield cache (`textures/WallKit_WoodPlank_Height.npy`) plus 12-pixel gutter dilation.
3. **High-Detail Modular Modelling (`build_kit.py`)**: Builds watertight triangulated meshes in Blender 5.3 with genuine shiplap rebates (7 mm shadow channel × 13 mm deep, 11 mm overlap tongue with 1 mm clearance), macro cupping/twist/bow, carved 3D end splits and arris chips, bridged through-holes for fallen-out dead knots (`Plank_B`, `Plank_E`), organic 3D bevelled bark wane (`Stud`, `Plate`), 3D hammered nail heads seated in dimples, and 1:1 UV-sampled displacement from the 4K heightfield. Exports `WallKit_WoodPlank.glb` and `kit.json`.
4. **Self-Critique Improvement Pass**: After inspecting all six Pass 1 Cycles renders, Pass 2 removed repetitive pale lichen spots across variants, upgraded the wood grain with terraced late-wood profiles, fine fibrous splinters, stronger circular/bandsaw kerfs, and crisper finite-difference normal micro-detail, toned `Plank_C` from bright terracotta to natural tropical walnut-ironbark brown, refined `Plank_D`'s insect bore holes into ragged clustered exit holes with a shallow larval groove, fixed the outside L-corner framing inset in the demo assembly so no stud edge peeks through cupped cladding, and adjusted framing on `preview_pieces.png`, `preview_wall_34.png`, `preview_close.png`, and `preview_end.png`.

## Rebuilding from Scratch

```powershell
python generate_textures.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_kit.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
python make_contact_sheet.py
```

## Deliverables & Status

- `WallKit_WoodPlank.glb` — complete (all 10 pieces, single shared `WallKit_WoodPlank` material, embedded 4K PBR maps)
- `kit.json` — complete (kit constants + nominal/actual bounds & triangle counts for all 10 pieces)
- `preview_pieces.png`, `preview_wall.png`, `preview_wall_34.png`, `preview_close.png`, `preview_end.png`, `preview_frame.png` — complete (1600 × 1200 Cycles AgX renders from re-imported GLB)
- `contact_sheet.jpg` — complete (2400 × 1200, 2 × 3 grid, JPEG quality 85)
- `README.md` — complete
- **Unfinished / Known Limitations**: None. All brief requirements and self-critique improvements are finished.
