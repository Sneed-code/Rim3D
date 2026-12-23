# GH_Frame: the glass house structure kit (frame, base, doors, roof hardware, glass material)  [Codex Astra 6.3, HIGH]

Run name `GH_Frame`. Material prefix `GH_F_` (e.g. `GH_F_Steel`, `GH_F_SteelPaint`, `GH_F_Concrete`, `GH_F_Gasket`,
`GH_F_Inside` for fracture faces). Coordinates per piece: X along the bar or wall, Y through the wall (outside -Y),
Z up. Origin as stated.

## Frame bars (straight along +X, length 1.000 m nominal x -0.5..0.5, edge loop every <= 5 cm, origin at the centre)
Real greenhouse glazing bars: a slim steel section with an EPDM gasket channel on each side that grips the 30 mm glass
edge, a screwed pressure cap / glazing bead outside with stainless bolts every 0.25 m, a drip channel. They are what
holds the panes, so in the bare-frame stage the empty gasket channels show.
| piece | section (Y x Z) | notes | tris max |
|---|---|---|---|
| `Bar_Mullion` | 0.08 x 0.06 | vertical bar between panes (game stands it up); gasket channels on +-Z faces (the pane edges sit there) | 6,000 |
| `Bar_Transom` | 0.08 x 0.06 | horizontal bar between panes, drip lip on the outside top edge | 6,000 |
| `Bar_Rafter` | 0.08 x 0.12 | deeper roof bar (also arch rib and dome rib when bent), condensation gutters on both sides inside | 8,000 |
| `Bar_Eave` | 0.14 x 0.14 | eave beam where wall meets roof, with an integrated rain gutter outside (open, half-round, leaves and grit in it) | 10,000 |
| `Bar_Ridge` | 0.16 x 0.12 | ridge beam, glazing channels both slopes (30 deg), ridge cap | 8,000 |
| `Bar_Sill` | 0.10 x 0.08 | bottom glazing bar on top of the base panels, weep holes, sloped outside | 6,000 |
| `Bar_Brace` | 0.04 x 0.04 | slim diagonal tension brace / cross brace (concept has them), turnbuckle in the middle | 3,000 |

## Posts and nodes (origin at the post's foot centre on the ground, z = 0)
| piece | box | notes | tris max |
|---|---|---|---|
| `Post_Wall` | 0.10 x 0.10 x 1.00 | main frame post (game stacks/scales along Z for 2-6 m walls), gasket channels both sides (+-X), bolt pitch 0.25 m, every 1 m an edge loop band | 8,000 |
| `Post_Corner` | 0.14 x 0.14 x 1.00 | corner post, channels on +X and +Y faces (the two walls run off along +X and +Y) | 10,000 |
| `Post_Base` | 0.30 x 0.30 x 0.25 | bolted base plate + 4 anchor bolts + concrete pad top, sits under any post | 6,000 |
| `Node_Gusset` | 0.30 x 0.08 x 0.30 | bolted gusset plate joining post, eave and rafter (the concept's chunky joints), bolts | 5,000 |
| `Node_Hub` | 0.30 dia x 0.12 | dome crown hub: round plate where up to 16 ribs meet, bolts, a small vent cap on top | 8,000 |

## Base and footing (wall pieces: 1.0 m long along X, origin at the bottom centre of the wall line, z = 0)
| piece | box | notes | tris max |
|---|---|---|---|
| `Base_Plain_A`, `Base_Plain_B` | 1.0 x 0.10 x 0.60 | steel kick panel under the glass: riveted plate, stiffener ribs, drip flashing at the top, mud/rust on the bottom (two clearly different variants) | 15,000 |
| `Base_Louvre` | 1.0 x 0.16 x 0.60 | same with a louvred air vent (fixed slats + insect mesh), as in the concept | 20,000 |
| `Base_Pipe` | 1.0 x 0.20 x 0.60 | same with a flanged pipe port + valve where the irrigation hose connects (port centre 0.3 m up, outside) | 18,000 |
| `Footing` | 1.0 x 0.40 x 0.20 | concrete strip footing (z -0.05..0.15), chamfered, moss and soil at the foot | 4,000 |

## Doors (origin at the floor centre of the door cell's wall line; leaf objects separate, origin at their hinge/pivot)
| piece | box | notes | tris max |
|---|---|---|---|
| `Door_Single` | 1.0 x 0.30 x 3.00 | heavy steel portal frame (like the concept, scaled to one cell), lamp above (emissive warm lens, separate object `Lamp`), threshold grating, leaf `Leaf` 0.84 x 0.05 x 2.10: steel-framed glass door (30 mm glass), push bar, hinges on -X | 40,000 |
| `Door_Double` | 2.0 x 0.40 x 3.00 | the concept's portal: chunky riveted steel portal, lamp, two sliding glass leaves `LeafL`, `LeafR` (0.9 x 0.05 x 2.2 each, sliding along X on a top track), threshold grate | 60,000 |
| `Vent_Roof` | 1.0 x 0.10 x 0.60 | roof vent window (origin at its hinge line centre): gas strut, hinges, a glazed vent sash `Sash` (1.0 x 0.06 x 0.6 with its glass), the game opens vents when hot | 10,000 |

## Roof hardware
| piece | box | notes | tris max |
|---|---|---|---|
| `Vent_Ridge` | 1.2 x 0.7 x 0.5 | the concept's ridge ventilation box (steel housing, louvres, fan inside visible through louvres), sits on the ridge, origin at its bottom centre | 20,000 |
| `Gutter_End` | 0.16 x 0.16 x 0.16 | gutter end cap with outlet, origin at centre | 2,000 |
| `Downpipe` | 0.10 x 0.10 x 1.00 | round downpipe with brackets, game stacks along Z, origin at the foot | 3,000 |
| `Downpipe_Shoe` | 0.15 x 0.25 x 0.30 | the bottom kick-out shoe | 2,000 |

## Glass material (textures only, 4096 unless said; prefix `T_GH_Glass_`)
The game draws the panes as 3 cm clear float glass (refraction, slight green edge tint). You make the MASKS that make it
real, all tileable at **2 m x 2 m** of glass per texture (UVs in metres / 2):
- `T_GH_Glass_Grime.png` RGBA: RGB dirt colour (dust, pollen, soil splash, algae green in corners), A coverage:
  rain streaks from the top, hard-water spots and drip trails, heavier towards the bottom 30 cm, and wiped arcs.
- `T_GH_Glass_Normal.png`: very subtle float-glass waviness + water droplets / condensation beads (OpenGL).
- `T_GH_Glass_Mask.png`: R condensation fog (inside face), G droplet mask, B scratches (fine wiper/hand scratches).
- `T_GH_Glass_Cracks.png` (4 x 4 atlas, 4096): 16 different crack decals with alpha: bullet hole with radial cracks and
  a crushed white rim, impact star cracks, long stress cracks running to an edge, a chipped corner. Plus the matching
  `T_GH_Glass_Cracks_Normal.png`. Real cracks in 30 mm glass show depth (white conchoidal edges, rainbow-free).
- `T_GH_Glass_Edge.png` (1024): the ground green-tinted cut edge of 30 mm float glass.

## Pre-fractured chunks
Every piece above except the textures: bars snap into 2-4 lengths with bent ends; base panels 6-10 torn pieces;
doors 8-14 (glass leaves crack into shards still held by the frame + frame lengths); footing 4-6 lumps. Fracture faces
use `GH_F_Inside` (torn steel, hollow-section insides, concrete aggregate).

## Construction stage props (origin at the bottom centre)
| piece | box | notes | tris max |
|---|---|---|---|
| `Crate_Glass` | 1.2 x 0.8 x 1.4 | A-frame glazier's rack / timber crate with stacked 30 mm panes in it, straps, foam spacers (shows where glazing is waiting) | 20,000 |
| `Bundle_Bars` | 3.0 x 0.5 x 0.4 | strapped bundle of glazing bars on timber bearers | 12,000 |

## Previews (fresh scene, from your GLBs)
- `preview_pieces.png`: every piece in rows, with a 1.8 m grey human silhouette.
- `preview_house.png` + `preview_house_34.png`: a DEMO glass house you assemble from your pieces and simple slab panes
  using the glass material (game-style layout): 6 m long x 4 m wide, 2.5 m walls (Base 0.6 m + two pane rows), gable
  roof at 30 deg with rafters every 1 m, one ridge vent, `Door_Double` in the gable end, gutter + downpipe. Plants are
  not needed (green boxes are fine).
- `preview_arch.png`: the same footprint with an arch roof (your `Bar_Rafter` bent as segmental arch ribs every 1 m,
  faceted panes), and a small 4 x 4 m dome (8 meridian ribs to `Node_Hub`) beside it.
- `preview_frame.png`: the 6 x 4 m house as BARE FRAME ONLY (construction stage 1), with `Crate_Glass` and
  `Bundle_Bars` beside it.
- `preview_close.png`: 0.6 m close-up of a post/gusset/bar joint with glass, gasket, bolts, rust and grime in raking sun.
- `preview_door.png`: the double door portal close (leaves half open) and the single door.
- `preview_glass.png`: 1 x 1 m pane close-up showing grime, droplets and three crack decals.
