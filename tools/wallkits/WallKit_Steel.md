# WallKit_Steel: riveted steel sheet walls on thin steel frames (Codex Astra 6.3, reasoning HIGH)

Kit name `WallKit_Steel`. Read every rule below carefully: the owner was very specific.

## What a steel wall is (the owner's spec)
- The wall is **ONE 2 cm thick steel sheet** (20 mm plate; yes, thick, like real heavy plate), on the OUTSIDE face,
  with a **thin steel support frame directly behind it** on the inside. The frame is light and realistic, **about 5 cm**
  members (50 x 50 mm hollow square or 50 mm channel/angle section, 4-5 mm wall), NOT chunky girders.
- The sheet is fixed to the frame with **rivets**: domed rivet heads on the outside face (about 16-20 mm heads, real
  geometry), in neat lines wherever there is frame behind the sheet: round the sheet's whole edge, and along every post
  and rail the sheet crosses. Inside, the frame shows rivet tails peened over the members.
- **Panel layout depends on the wall's length** (the game does this; you make the pieces):
  - a **lone 1 m wall** is one 1 m wide sheet **riveted on all four sides**, with the frame behind it (a post at each
    side and rails across).
  - **longer walls use bigger sheets**: 2 m and 3 m wide sheets with lapped/butt seams over a post; inside a big sheet
    there is still frame behind (posts every 1.0 m, rails), so rivet lines run across it on those members too, but the
    sheet itself is one big plate (few seams = a long wall looks like big sheets).
  - all sheets are a full storey high (3.00 m); storeys stack.
- Frame behind every sheet: vertical `Post` members at both panel edges and every 1.0 m, horizontal `Rail` members at
  the bottom (centre 0.05 m up), at 1.00 m, 2.00 m and the top (centre 2.95 m up). At a wall **corner** an outside
  `CornerAngle` trim (L angle) covers the two sheets' edges, riveted to both. A free end shows the sheet's cut edge and
  the end post behind it.
- The game keeps the wall's collision a full 0.25 m thick even though the steel is thin; you only make the visible pieces.

## Pieces (exact names; nominal box X x Y x Z in metres; origin at the nominal box centre)
X = along the wall, Y = through the wall (the sheet's OUTER face is -Y), Z = up.
| name | nominal | notes | tris max |
|---|---|---|---|
| `Sheet_1_A`, `Sheet_1_B` | 1.00 x 0.02 x 3.00 | 1 m sheet riveted ALL ROUND plus across the rails at 1 m and 2 m; two variants | 40,000 each |
| `Sheet_2_A`, `Sheet_2_B` | 2.00 x 0.02 x 3.00 | 2 m sheet; perimeter rivets, rivet lines over the middle post (x = 0) and the rails | 60,000 each |
| `Sheet_3_A`, `Sheet_3_B` | 3.00 x 0.02 x 3.00 | 3 m sheet; perimeter rivets, rivet lines over posts at x = -0.5 and +0.5 and the rails | 80,000 each |
| `Post` | 0.05 x 0.05 x 3.00 | vertical frame member (50 mm), rivet tails where the sheet is fixed, base plate with 2 anchor bolts | 6,000 |
| `Rail` | 1.00 x 0.05 x 0.05 | horizontal frame member (the game stretches it 0.5x to 3x along X) | 3,000 |
| `CornerAngle` | 0.08 x 0.08 x 3.00 | outside L-angle corner trim, 6 mm, rivets on both legs (its two legs lie along -X... and -Y: inner corner at the origin side +X +Y) | 8,000 |

Panels should be slightly imperfect: a 2 cm plate does not oil-can much, but it has a few dents and bent corners,
scratches and gouges, weld spatter, flame-cut edges with slight dross on the free edges, chamfered/ground corners.
The two variants of each width must look clearly different (different wear history, one with old paint, one bare).

## Look and weathering (fine grain hyper-realism, top priority)
Years in hot, wet, salty tropical air: grey-blue **mill scale** mostly broken up, **old oxide-red primer and faded olive
paint** surviving in patches on some sheets, **orange-brown rust blooming round every rivet and bleeding down in vertical
streaks**, pitting and rust scale flaking near the bottom edge, **water lines and tide marks** at the base, dust and grime
sitting on the top edges of rails and on the rivet heads, fingerprint/handling grease near waist height, scratches through
paint to bright steel on edges, a few welded patches and a bullet-dimple or two. Frame: rustier, mill-scale grey, rust tails
under each rivet. Metallic 1 on bare steel, 0 on paint and thick rust; roughness varies hugely (polished scratch lines vs
crusty rust).

Materials: one atlas material `WallKit_Steel` (4096) for all pieces (sheets may share mirrored/overlapping-free UV islands
across variants as long as each variant looks different; use the atlas well). No `_Fill` material.

`kit.json` also gives: `"sheet": 0.02, "frame": 0.05, "postSpacing": 1.0, "railHeights": [0.05, 1.0, 2.0, 2.95]`.

## Demo assembly for the previews (replaces the masonry demo in the shared brief)
Build with your own pieces: a lone 1 m wall; a 4 m run (two 2 m sheets) turning a corner into a 3 m run (one 3 m sheet)
with a `CornerAngle`; a free end. Render from the outside (sheets) AND add `preview_inside.png` from the inside showing the
thin frame and rivet tails. Also `preview_close.png`: 0.6 m wide close-up of rivets, rust bleed and plate texture in raking
light.
