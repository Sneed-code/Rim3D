# Combined branch 2 of 5, story: profile, screens, places, main story, side quests, travel (2026-12-22)

In it: `c8ivgi` (character profile), `v48lmi` (gear, bill and drug screens), `6ul6be` (travel and mortar screens), `80c2db` (places
to explore), `g4wdww` (main story), `xziuoc` (side quests, tuning menu), `dugvkj` (developer travel), `qkc8rh`
(lab and grave models, bodies seen in the vat). Needs `colony`.

- **Files for the PC first** (project files): the 93 folders in `80c2db/models/` (`SX_*`, `ST_*`) to `Rim3D_Codex\<Name>\<Name>.glb`.
  The 37 folders in `qkc8rh/models/` the same way (`GrowthVat` replaces the file there).
  Without them those buildings draw as placeholders. Art steps: `prop-detail` (new, downloads), `codex-models`, `codex-art`, `power-art`.
- **Smokes:** load, profile, quests, buildings, holes, breakage, newgame, orders, hud, devtravel, screens, saves, binders. By hand: `panels`.
- **Merged on purpose:** healing speed multiplies serum, talents and meals; melee damage multiplies serum and talents; an event's
  chance keeps both biome diseases and the quest tuning. Added here: a map made by developer travel is kept when a quest or
  a claimed place needs it (`Sim::dropDevMaps`, with a test).

These combined branches replace the separate ones: open no PR from a branch named here. Each group holds the one before
it, so they go in one at a time in this order: PR 723, `colony`, `story`, `war`, `bases`, `land`, `empire` (all named
`claude/project-thread-mks6fz-<group>`). The original branches are untouched; every merge is a merge commit, so git knows
they are in. **Nothing here has been compiled or seen in Unreal.**
