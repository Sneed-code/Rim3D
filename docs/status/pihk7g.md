# Big bases run smoothly (branch pihk7g, 2026-12-22)

- Done in the cloud, NOT compiled or run in Unreal yet: a change to a base redraws only what changed; kit walls stand as
  plain boxes in bounced light; floors join into big tiles; furniture detail thins with distance (Nanite, new art step
  `building-detail`); lamps and window lights keep their light and fade. Design: `docs/design/big-bases.md`.
- New smoke `bigbase`: the same 100-room base measured the old way and the new way in one run (about 3 minutes).
- Sim side (tested): `WallKit` affectedCells/lightSlabs/joinSlabs, `DrawBudget`, `BigBase`.
- Next: when the line is clear, PR with smokes `bigbase buildings walls holes fire`; read the before/after numbers and the
  pictures (light along walls, furniture colours).
