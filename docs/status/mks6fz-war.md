# Combined branch 3 of 5, war: squads, town AI, raid commander, friendly factions, crowd speed (2026-12-22)

In it: `ymm3x2` (raid commander; holds `1xmd9u` big battles and `ce4ogk`: squads `u4fwlj`, town AI `gonx4a`, danger paths
`bruuqe`, attack on cities `bo7qx0`), `cqaosk` (friendly factions fight beside the colony) and `wmwmr7` (crowd frame rate).
Needs `story`.

- **Files for the PC first:** none, and no art step.
- **Smokes:** load, gunrange, battle (3 minutes), orders, screens, saves, allies (new). By hand: `hud`. After it: `tools/crowd_fps.py` (about 20 minutes) for the
  frame rate with many people.
- **Clash with PR 650:** both add an argument to `Pathfinder::request`, and the wrong order compiles silently. Keep start, goal,
  vaults, avoid. Both write save section "paths": ours is v3 (650 is v2), so ours must read 650's v2.

These combined branches replace the separate ones: open no PR from a branch named here. Each group holds the one before
it, so they go in one at a time in this order: PR 723, `colony`, `story`, `war`, `bases`, `land` (all named
`claude/project-thread-mks6fz-<group>`). The original branches are untouched; every merge is a merge commit, so git knows
they are in. **Nothing here has been compiled or seen in Unreal.**
