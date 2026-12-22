# Combined branch 1 of 5, colony: worker mechs, idle buildings, graves, colony of hundreds (2026-12-22)

In it: `nndwmp` (worker mech models; holds `bv1513` friendly mechs and resonance, `2v93nl` idle buildings, `nwsebb` graves,
`eetunu` dead ends) and `g1dxmi` (departments, stock targets, Colony tab). On top of PR 723 (`kegtlq`).

- **Files for the PC first** (project files): `nndwmp/models/*` and `nndwmp/Sounds` to `Rim3D_Codex\_claude_workers`. Art steps
  that run: `worker-mechs` (new), `codex-models`.
- **Smokes:** load, jump, animals, orders, hud, power, binders (picked by the changed files). Name by hand: `panels mechs quests sound`.
- **Look at:** the powers window (Caps Lock), Left Alt and comma for powers (no other action has these keys), the Colony tab
  with more than 8 people, the four worker mechs at work.
- **Merged on purpose:** new player orders are only ever added at the end of the order list, in merge order.

These combined branches replace the separate ones: open no PR from a branch named here. Each group holds the one before
it, so they go in one at a time in this order: PR 723, `colony`, `story`, `war`, `bases`, `land` (all named
`claude/project-thread-mks6fz-<group>`). The original branches are untouched; every merge is a merge commit, so git knows
they are in. **Nothing here has been compiled or seen in Unreal.**
