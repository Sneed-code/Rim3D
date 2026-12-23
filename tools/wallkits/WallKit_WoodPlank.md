# WallKit_WoodPlank: sawn-plank timber walls (Neon high)

Kit name `WallKit_WoodPlank`.

## Construction and layout rules (for your demo assembly and so the pieces fit)
A timber frame clad on BOTH faces with horizontal sawn boards, 0.25 m in all:
- Frame: vertical `Stud` pieces 0.05 (X) x 0.20 (Y) at 0.50 m centres, standing on a `Plate` (bottom plate) and capped by a
  `Plate` (top plate), all inside the wall between the two claddings.
- Cladding: horizontal `Plank_*` boards 25 mm thick on each face, courses **0.20 m** high (15 per 3.00 m storey), laid
  as **shiplap** (each board's top edge rebated under the next, so you see a crisp shadow line between boards), nailed to
  every stud (two nail heads per stud crossing). Board ends butt together only on a stud, staggered course to course
  (joints never line up two courses running). The game lays boards of 0.5 to 2.0 m (it stretches your 1.0 m boards).
- Free ends and corners are covered by vertical `CornerBoard` trims (0.10 wide) on each face, and a free end of the wall
  by an `EndBoard` (0.25 wide, covering the 0.25 m end). A lone 1 m wall has an end board at both ends.
- Over a window a `Plate` runs as a header.

## Pieces (exact names; nominal box X x Y x Z in metres; origin at the nominal box centre)
| name | nominal | notes | tris max |
|---|---|---|---|
| `Plank_A` .. `Plank_F` | 1.00 x 0.025 x 0.20 | six different boards, face -Y; shiplap rebate on the top/back edge | 6,000 each |
| `Stud` | 0.05 x 0.20 x 1.00 | rough-sawn framing timber (game stretches it to 3 m) | 3,000 |
| `Plate` | 1.00 x 0.20 x 0.05 | rough-sawn plate / header | 3,000 |
| `CornerBoard` | 0.10 x 0.025 x 1.00 | vertical trim board, face -Y, nail heads (stretched to 3 m) | 3,000 |
| `EndBoard` | 0.25 x 0.025 x 1.00 | wider vertical board for wall ends, face -Y | 3,000 |

`kit.json` also gives: `"course": 0.20, "studSpacing": 0.5, "board": 0.025`.

## Look
Rough-sawn **tropical hardwood boards** (think teak/ironbark-like), years in the sun and monsoon: **silvered grey
weathering** on the exposed faces with warm brown wood still showing in sheltered rebates and under the overlaps, raised
grain (soft early-wood eroded, hard late-wood ridges standing up: real relief in raking light), **circular-saw or bandsaw
marks** still visible, knots (some sound, one or two dead knots fallen out leaving a hole), end checks and splits at the
board ends, slight **cupping** and twist (boards not perfectly flat; real geometry), **rusty nail heads with black-orange
rust bleeding down** the grain, a few boards replaced (fresher, browner), mould/mildew darkening and green algae on the
bottom boards, splash dirt at the base, insect bore holes on one board. Studs and plates: rougher, paler, bark edge (wane)
on one or two. No paint.
