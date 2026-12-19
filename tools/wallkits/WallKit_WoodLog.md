# WallKit_WoodLog: log cabin walls (Neon high)

Kit name `WallKit_WoodLog`.

## Construction and layout rules (for your demo assembly and so the pieces fit)
Horizontal round logs stacked as in a real hand-built log cabin, 0.25 m thick:
- Each course is one log, about 0.25 m across, laid along the wall, course height **0.25 m** (12 per 3.00 m storey).
  Logs are scribed/flattened slightly where they sit on the log below, and the gap between them is filled with
  **chinking** (the `Fill` piece, material `WallKit_WoodLog_Fill`).
- At a **corner** the logs of the two walls interlock with **saddle notches**, the two walls' courses offset by half a
  log (one wall's logs sit half a course higher), and each log **runs 0.20 m past the corner** (the classic crossed log
  ends). The game makes this from your `Log_*` pieces (it lets the log run on past the corner); the bottom course of the
  raised wall is a `HalfLog_*`.
- A **free end** of a wall: logs cut off square (saw-cut ends). A lone 1 m wall: a short stack of logs, both ends cut.
- Long walls: logs are 2 to 4 m long, butted end to end at staggered places.

## Pieces (exact names; nominal box X x Y x Z in metres; origin at the nominal box centre)
| name | nominal | notes | tris max |
|---|---|---|---|
| `Log_A` .. `Log_F` | 1.00 x 0.25 x 0.25 | six different logs, X along the log; BOTH ends finished end grain (game stretches them 0.6x to 4x along X, so keep bark/knot detail small and spread evenly; the ENDS must not stretch: model the last 4 cm of each end as its own end-grain cap ring of geometry) | 8,000 each |
| `HalfLog_A`, `HalfLog_B` | 1.00 x 0.25 x 0.125 | a log split lengthwise (flat sawn bottom) for sill courses | 5,000 each |
| `Fill` | 1.00 x 0.20 x 1.00 | chinking core box, material `WallKit_WoodLog_Fill`, UVs in metres | 12 |

`kit.json` also gives: `"course": 0.25, "overhang": 0.20`.

## Look
**Peeled hand-hewn logs** (drawknife-peeled, a few strips of bark left in the hollows), weathered **silver-grey to honey
brown**, deep **seasoning checks** (radial cracks) along the length, knots and knot bumps, slight taper and crook (not
perfect cylinders: real geometry), **end grain** at the ends with growth rings, heartwood colour, radial checks, chainsaw
or bucksaw marks, darker weather-stained end faces, grey-green lichen and black mould on the lower logs, insect holes, a
couple of rusty iron spikes. Chinking: light grey lime chinking, cracked and partly crumbled, a few gaps.
