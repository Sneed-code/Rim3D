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
| `Plank_A` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0293 × 0.2121` | 4,946 | 6,000 | Flat-sawn classic sun-silvered hardwood with cathedral arches, outward cup, sparse worn circular-saw scuffs, 2 sound knots, end splits & checks, edge chips, 6 rusty 3D nails |
| `Plank_B` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0288 × 0.2119` | 5,704 | 6,000 | Quarter-sawn darker charcoal-taupe driftwood grey, tight straight grain + subtle medullary rays, inward cup & twist, **modelled fallen-out dead knot through-hole**, deep end splits & nail checks, 6 nails |
| `Plank_C` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0271 × 0.2120` | 4,946 | 6,000 | Flat-sawn fresher replaced warm tropical brown ironbark/teak board with sweeping cathedral arches, straighter, firmer grain, lighter rust halos, 6 nails |
| `Plank_D` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0300 × 0.2119` | 4,946 | 6,000 | Flat-sawn sun-bleached silver-taupe with **sun-chalked flaking remains of old faded paint** (~21% crazed clinging flakes), **clustered insect bore holes**, chipped bottom arris, end splits, 6 nails |
| `Plank_E` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0306 × 0.2119` | 5,698 | 6,000 | Flat-sawn damp lower-course base board: heavy moisture cup, dark mildew, green algae, capillary wetness, muddy splash-back dirt, **second smaller fallen-out dead knot hole**, 6 rusty nails |
| `Plank_F` | `1.00 × 0.025 × 0.20` | `1.0000 × 0.0288 × 0.2120` | 4,946 | 6,000 | Quarter-sawn medium-weathered warm honey-taupe brown board: tight grain, reverse cup, checked knots, end splits & nail checks, moderate mildew/algae/splash transition, 6 nails |
| `Stud` | `0.05 × 0.200 × 1.00` | `0.0504 × 0.2011 × 1.0000` | 2,068 | 3,000 | Paler rough-sawn framing timber with non-periodic bandsaw marks and **modelled bark edge (wane)** along one arris |
| `Plate` | `1.00 × 0.200 × 0.05` | `1.0000 × 0.2004 × 0.0512` | 2,068 | 3,000 | Rough-sawn top/bottom plate & window header timber with non-periodic bandsaw marks and **modelled bark edge (wane)** |
| `CornerBoard` | `0.10 × 0.025 × 1.00` | `0.1018 × 0.0269 × 1.0000` | 1,808 | 3,000 | Quarter-sawn vertical weathered trim board (`-Y` outward), subtle cupping & edge wear, forged cut-nail heads with vertical rust bleeding (proportioned to stretch cleanly to 3 m) |
| `EndBoard` | `0.25 × 0.025 × 1.00` | `0.2520 × 0.0278 × 1.0000` | 2,348 | 3,000 | Flat-sawn full-width `0.25 m` vertical end-cap trim board (`-Y` outward), cupping, knots, algae near base, dual vertical rows of rusty nails |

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

## Improvement pass

Following owner review of the contact sheet, a targeted texture and material improvement pass was completed while keeping every piece name, nominal size, origin, axis orientation, material name (`WallKit_WoodPlank`), triangle count/budget, and deliverable file name unchanged:

1. **Removed the screen-door / mesh pattern**: Replaced high-frequency Cartesian lattice value noise and periodic sinusoidal saw-chatter waves with stationary, grid-free anisotropic Gaussian-filtered fiber fields (`aniso_noise_2d`), sparse non-periodic worn saw scuffs, isotropic Scharr 3×3 normal-map gradients, and Nyquist band-limited 3D displacement (`WallKit_WoodPlank_Height.npy`) so zero regular grid or crosshatch aliasing appears at close or corner views.
2. **Replaced parallel-stripe grain with real flat-sawn and quarter-sawn timber**: Implemented a 3D cylindrical log-slice annual growth-ring model with non-periodic year-to-year ring spacing — producing sweeping cathedral arches on flat-sawn boards (`Plank_A`, `Plank_C`, `Plank_D`, `Plank_E`, `EndBoard`) and tight straight-to-flowing grain with subtle medullary ray flecks on quarter-sawn boards (`Plank_B`, `Plank_F`, `CornerBoard`). Added asymmetric weathered raised-grain relief (proud burnished latewood ridges at ~0.64 roughness vs eroded concave matte earlywood troughs at ~0.92 roughness), crisper end splits and seasoning checks near board ends (including nail-end checks), and sharper multi-filament downward nail rust streaks with horizontal iron-tannin wicking into the grain.
3. **Increased board-to-board variation across the 6 variants**: Differentiated `Plank_A` (sun-bleached silver-grey flat-sawn), `Plank_B` (darker charcoal-taupe driftwood quarter-sawn with dead knot hole), `Plank_C` (fresher replaced warm tropical brown flat-sawn), `Plank_D` (silver-taupe flat-sawn with weathered, crazed flaking remains of old faded colonial paint and refined organic insect bore holes), `Plank_E` (damp base course with mildew, algae, splash-back dirt, and dead knot hole), and `Plank_F` (medium-weathered warm honey-taupe quarter-sawn), all reading cohesively as one weathered wall.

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
