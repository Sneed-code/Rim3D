# RD_Kit: kerbs, gutters, drains, covers, road paint, damage and craters  [Codex Astra 6.3]

Run name `RD_Kit`. Material prefix `RD_K_`. Other runs make the street furniture and the sounds; you make the road and
pavement construction pieces and the paint/damage textures. The big flat surfaces (asphalt, pavement slabs, cobbles,
gravel) are photo-scanned tiling materials the game already has: where your piece must blend into the road surface,
give that face the material named exactly **`RD_K_RoadSurface`** (the game swaps in the road's own asphalt by name;
give it a plain dark asphalt texture of your own so previews look right), and **`RD_K_PavementSurface`** for faces
that must blend into the pavement (grey concrete slabs).

## A. Kerbs and edges (linear: along +X from 0 to 1.0, edge loop every <= 5 cm, ends square)
Precast concrete kerbstones (the city's standard: granite-aggregate concrete, 15 cm upstand, 2.5 cm chamfered top
road-side arris), bedded on a concrete haunch. Kerb body y 0..0.15, top at z = +0.15, buried to z = -0.25; the haunch
(rough poured concrete) behind and under it to y = +0.30, below the pavement top. A 1.0 m piece shows the real joint
pattern of the city's kerbs: **two 0.5 m kerbstones** with a mortar joint in the middle and half joints at each end.
| piece | notes | tris max |
|---|---|---|
| `Kerb_A`, `Kerb_B`, `Kerb_C` | standard kerb, three wear states: A sound (scuffed, tyre-rubber black on the face, oil), B chipped arrises and a cracked stone, C badly broken (a spalled corner, a lost chunk showing aggregate, one stone tilted and sunk 2 cm) | 12,000 |
| `Kerb_Drop` | dropped kerb at a pedestrian crossing / driveway: upstand only 1.5 cm | 10,000 |
| `Kerb_Ramp` | transition kerb, upstand from 15 cm at x = 0 down to 1.5 cm at x = 1 | 10,000 |
| `Kerb_Inlet` | kerb with a cast-iron drain inlet mouth in its face (a 60 x 8 cm slot with a steel lintel, dark inside) | 14,000 |
| `Kerb_Paint` | standard kerb with worn painted bands (alternating yellow and black 0.5 m, no parking) | 12,000 |
| `Gutter` | the concrete drainage channel in front of the kerb: y -0.30..0, top at z = 0 dished 1.5 cm in the middle, 0.5 m slabs, gritty with silt, leaf litter and a dark wet line | 6,000 |
| `Edge_Crumble` | a track/old road with no kerb: the asphalt layer's edge broken and crumbling (10 cm thick) onto a gravel and dirt verge, y -0.15 (asphalt, `RD_K_RoadSurface` on top) .. +0.45 (verge), weeds in the cracks | 14,000 |
| `Median_Kerb` | a central reservation kerb with BOTH faces (y -0.15..+0.15 around the centre line, top z = +0.15, road on both sides), striped hazard paint worn off, top filled with dirt and weeds between y -0.10..0.10 | 12,000 |
| `Guard_Rail` | a W-beam steel crash barrier: galvanised beam at 0.55-0.85 m on posts (one post at x = 0.5 per piece), bolted spacer blocks, dents and rust, reflector on the post; its face to -Y (road) at y = 0, posts set in the ground (z = 0 is ground) | 16,000 |

## B. Covers and drains (placed; origin at the top centre, top surface at z = 0 = road or pavement level)
Cast iron with raised anti-slip patterns of your own design (with "PORT SALLOW" and a fictional utility name cast in),
worn shiny on the high spots, rust in the low ones, set in a frame and a ring of patched asphalt or concrete
(`RD_K_RoadSurface` on the outer ring so it blends), settlement cracks round them.
| piece | box (x, y) | notes | tris max |
|---|---|---|---|
| `Manhole_Round` | 1.0 x 1.0 | 0.70 m round cover in a 0.85 m frame, sat 5 mm proud, two lifting keyholes | 15,000 |
| `Manhole_Square` | 0.8 x 0.8 | 0.6 m square utility cover, double-triangle pattern | 12,000 |
| `Manhole_Sunk` | 1.0 x 1.0 | an old round cover sunk 3 cm with a broken asphalt rim round it (a pothole-like ring) | 15,000 |
| `Cover_Small` | 0.4 x 0.3 | small valve/meter cover for the pavement (`RD_K_PavementSurface` ring) | 4,000 |
| `Drain_Grate` | 0.6 x 0.4 | gully grate at the kerb (its long side along X, back edge at y = 0 meeting the kerb); bars with real depth and a dark shaft below with grime, leaves and a plastic bottle caught | 12,000 |
| `Drain_Slot` | 1.0 x 0.15 | slotted linear drain channel (along X, cut square, tileable) for pedestrian plazas | 6,000 |
| `Tactile_Pad` | 1.2 x 0.8 | a pedestrian crossing tactile paving pad (yellow-buff concrete blister slabs in 0.4 m squares, faded, one cracked), top at z = 0 = the pavement top it sits in, 2 mm blisters modelled | 12,000 |
| `Bridge_Joint` | 1.0 x 0.5 | steel finger-plate expansion joint (linear along X, ends square, rubber seal visible, grime in the fingers): where a road meets a bridge deck | 10,000 |
| `Tree_Grate` | 1.2 x 1.2 | cast-iron tree pit grate (round opening 0.35 m) over dirt and litter, sits in the pavement | 14,000 |

## C. Damage pieces (placed; origin at the top centre of the footprint, outer edge at z = 0 flush with the road)
When a road is shot, blown up or worn, the game removes the road surface over whole cells and drops one of these in.
Each footprint is a square of whole metres; **the outer 6 cm border is flat at z = 0 with `RD_K_RoadSurface`**, so it
meets the intact road seamlessly. Real layers: 10-12 cm of asphalt over 25 cm of compacted crushed-stone base over dirt.
| piece | footprint | notes | tris max |
|---|---|---|---|
| `Pothole_A`, `Pothole_B` | 1 x 1 | potholes 5-12 cm deep, ragged broken asphalt edges, loose aggregate and a little muddy water (separate mesh `Water` with material `RD_K_Puddle`) | 20,000 |
| `Crater_S` | 1 x 1 | a grenade crater: asphalt cracked in radial lines and punched 15 cm, scorched black, broken lumps | 25,000 |
| `Crater_M` | 3 x 3 | a shell crater 2.4 m across, 0.6 m deep: asphalt slabs heaved up and curled at the rim, exposed base course and dirt, scattered chunks, black scorch radiating | 60,000 |
| `Crater_L` | 5 x 5 | a bomb crater 4.4 m across, 1.2 m deep, the same and worse, a broken pipe showing in the wall | 90,000 |
| `Patch_A`, `Patch_B` | 1 x 1 / 2 x 1 | a repaired patch: newer darker asphalt cut square, sealed joints (black bitumen crack-seal lines), slightly proud | 4,000 |
| `Asphalt_Chunk_01` .. `_08` | 0.1 - 0.5 m | loose broken asphalt lumps (real 10 cm layer section on one side, aggregate on the broken faces) for physics debris | 800 each |
| `Concrete_Chunk_01` .. `_06` | 0.1 - 0.4 m | broken kerb and pavement-slab lumps | 800 each |

## D. Road paint and surface decals (textures only, laid by the game as thin strips/quads on the surface)
4K for the line set, 2K for the rest, BaseColor alpha = opacity (soft, worn edges; 0 where no paint), Normal (the paint
sits 1-3 mm proud: thermoplastic), ORM (paint rougher than asphalt, slight retro-reflective glass-bead sparkle via a
fine normal/roughness grain). Material names `RD_K_<Name>`, textures `T_RD_K_<Name>_*`. Real wear: tyre tracks worn
through in the wheel paths, cracks running through, dirt in the texture, chips, older faint ghost lines.
| texture set | size | content |
|---|---|---|
| `Paint_LineWhite`, `Paint_LineYellow` | 4096 x 512 | a line 4 m long (U) x 0.5 m (V): the paint stripe 0.15 m wide centred, tileable along U, worn; the game repeats and cuts it for solid and dashed lines |
| `Paint_Symbols` | 4096 x 4096 | an atlas in a 4 x 4 grid of 1024 px cells, row by row from the top left: 1 ahead arrow, 2 left arrow, 3 right arrow, 4 ahead-left arrow, 5 ahead-right arrow, 6 give-way triangle, 7 a row of give-way "shark's teeth", 8 the word STOP, 9 the word SLOW, 10 the word BUS, 11 a walking pedestrian, 12 the word TAXI, 13 a speed number "40", 14 a diagonal hatch block, 15 a yellow cross-hatch box block, 16 one zebra bar (0.5 m). Each symbol fills its cell, 1 m wide by up to 4 m long squeezed 4:1 along V (the game stretches it back); white except 15 (yellow) |
| `Decal_Cracks` | 2048 x 2048 | tileable network of asphalt cracks (block and longitudinal), dark, with sealed and unsealed cracks |
| `Decal_Alligator` | 2048 x 2048 | a 2 x 2 m patch of alligator (fatigue) cracking, edges fading out |
| `Decal_Oil` | 2048 x 2048 | oil and fluid stains, tyre rubber in a parking spot, 2 x 2 m |
| `Decal_Skid` | 2048 x 1024 | tyre skid marks 4 x 2 m |
| `Decal_Scorch` | 2048 x 2048 | blast scorch on asphalt 4 x 4 m: black soot centre, radial streaks, fading out |
| `Decal_Grime` | 2048 x 1024 | the dirty gutter band: silt, leaves, litter, cigarette butts, a dark wet edge (4 x 2 m, along U) |
| `Decal_Puddle` | 2048 x 2048 | puddle mask: alpha = water, roughness near 0 where wet, darkened wet margin |
| `Decal_Graffiti` | 2048 x 2048 | 4 x 4 atlas of spray tags and stencils for walls, kerbs and street furniture (your own designs, gritty, faded) |
| `Decal_Stickers` | 2048 x 2048 | 4 x 4 atlas of peeled/torn stickers, fly-posters and taped notices (fictional bands, clubs, ads, "lost cat", repair shops) |

## Previews (fresh scene, from your GLBs and textures)
- `preview_street.png` and `preview_street_low.png`: a 12 m street mock-up from your pieces: a carriageway (plain dark
  asphalt plane with your `RD_K_RoadSurface`) with white dashed centre line and yellow edge lines from your paint,
  `Gutter` + `Kerb_A/B/C` both sides (one side curving round a 6 m radius corner, bent with a curve modifier the way the
  game bends them), a `Kerb_Drop` crossing with zebra bars and `Tactile_Pad`s, `Manhole_Round`, a `Drain_Grate`
  beside a `Kerb_Inlet`, a `Patch_A`, `Decal_Cracks` and `Decal_Oil`, pavement planes on both sides with a
  `Tree_Grate`. One eye-level view (1.7 m), one low view (0.4 m) looking along the kerb.
- `preview_kerbs.png`: every linear piece side by side end-on and in three-quarter view (0.8 m close-up).
- `preview_covers.png`: every cover/drain/grate top-down and at 30 degrees in raking light.
- `preview_damage.png`: `Crater_M` and `Crater_L` set into a road plane (scorch decal round them), potholes, patches,
  chunks scattered; raking low sun.
- `preview_paint.png`: the symbol atlas and line sets laid on asphalt, seen from 1.7 m and from above.
