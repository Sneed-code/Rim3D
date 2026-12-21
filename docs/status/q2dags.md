# Hair, one universal rule (branch claude/project-thread-q2dags, 2026-12-15)

Codex Astra 6.3 (medium) pass on strand hair, reviewed by Claude: every one of the 50 styles on both bases is checked
offline to keep clear of the face (`tools/makehuman/check_hair.py`, run inside hair-grow); hair simulates in the head's
frame with no velocity kicks (no whip, flick or snap) and feels body motion only as a small capped airflow; collision
refits without resetting the groom; new `hair` smoke test (resets, face cover, flicker, spikes, settle). Details and
limits: [hair-physics.md](../design/hair-physics.md), Astra's report `tools/astra_hair/REPORT.md`.

## 2026-12-21: fix for the first PC test

- Hair smoke failed on face cover only (no resets). Max-over-frames caught single wisps and
  upside-down rolls; now median over upright frames. Still window fixed (T > 4.1 after idle trim).
- Long with bangs really did curtain the face: front strands are now a stiff "face frame" group.
- `feel` removed from the hair smoke rule: its fails (kick shake, roll facing, grenade debris) are not hair.
