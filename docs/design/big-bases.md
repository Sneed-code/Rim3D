# Big bases that stay smooth

sneed 2026-12-22: "that really awesome realistic feel even with custom base building ... (with LOD like Cyberpunk 2077)
without lag". This is how player-built bases stay cheap to draw. City buildings can use the same parts.

## What was slow

Counted from the code and with `colonysim_tests -tc="big bases: layout cost" --no-skip`:

- A stone kit wall is about 50 separate pieces per metre cell (planks 22, logs and steel 7 to 8). A base of 2,689 stone
  walls is 136,000 pieces.
- **Every change redrew far too much.** One dropped item, one hit on a crate or one door frame made Unreal forget and
  remake every piece in its 32 m block: its shadow pages, its place in bounced light and its physics bodies. One wall
  changed laid out every kit wall on the map again.
- An opening door, a turning fan or a wind turbine did that to its whole component **every frame**.
- Bounced light (ray traced Lumen) had to know every block and board, and by default Unreal leaves out things that look
  smaller than 1 degree, so walls more than about 16 m away let light through.
- Laid floors were one box a cell. Furniture had one level of detail only: a bench across the map cost as many
  triangles as one in your face.
- The 24 real lamp lights and 24 window lights were handed out afresh by distance each frame: lights jumped between
  lamps (making their shadows again) and popped at the edge.

## What it does now

| Part | How | Switch |
|---|---|---|
| Only what changed | `FIsmDiff` (`IsmDiff.h`): keeps the instances that are the same, adds and removes the rest. Used by buildings, items, floors and wall kits. Moving parts (doors, blades) are moved in place | `Bases.Incremental` |
| Walls | A change lays again only the walls in line with it (`wallkit::affectedCells`), and draws again only their 16-cell chunks | `Bases.Incremental` |
| Bounced light | Walls stand in it as plain hidden boxes in their own surface, one for each run in a chunk (`wallkit::lightSlabs`, `joinSlabs`), open at windows and big holes; the pieces themselves are left out of it. What you see directly is still every piece | `WallKits.LightProxies` |
| Floors | Cells of one floor at one height join into tiles of up to 16 x 16 cells (`draw::mergeTiles`). The surface is laid by world position, so it looks the same | `Bases.Incremental` |
| Furniture | Nanite on every building model of 1,000 triangles or more (art step `building-detail`): detail thins smoothly with the size on screen, with no steps to see. A model whose material is not marked for it is drawn the plain way | `Bases.SmoothDetail` |
| Lamps and windows | `draw::LightBudget`: a lamp keeps its light while it has one, lights fade over 0.35 s, and those whose light can't be on screen come last | `Fire.MaxLights`, `Windows.MaxLights` |
| Who stands beside whom | Worked out only when something built, dug or roofed changed, and every 120 refreshes to be safe | `Bases.Incremental` |

Pieces stay their own instances everywhere, so picking, damage, holes, breaking and the level cut work as before.

**Not done, on purpose.** Far walls are not merged into one mesh: Nanite already thins them, and a merged mesh would have to
be made again on every hit. There is no room-by-room hiding of our own: Nanite already skips what is behind a wall. Items
already fade out at 150 m.

## Measuring

`tools/smoke.ps1 bigbase` builds the same base every time (`setUpBigBase`: 100 furnished, lit rooms) and measures the same
shots twice in one run, `before` (all switches off) and `after`, then takes a wall out and puts it back over and over. Read
`medianGpuMs`, `medianGameThreadMs`, `p95FrameMs`, `buildingRefreshMs`, `wallMsPerEdit`, `piecesSwappedPerEdit` per phase. It
fails on what is drawn (missing or left-over pieces), never on frame rate. The lamp changes have no "before" there.

**Not yet run on the PC (2026-12-22)**: all gains are from counting work, not from frame times. Look for on the first run: light
leaking or dark patches along walls (`WallKits.LightProxies 0` to compare), grey furniture (a material without its Nanite mark).

## Using it elsewhere

For any layer drawn from lists of transforms, keep one `FIsmDiff` beside each instanced component and call `Apply` with the
whole new list. Never use it on a component whose instances are moved by index.

How bases age, drawn without touching a single piece: [base-wear.md](base-wear.md).
