# Three monsters that aren't flesh, and one rule for running on walls (2026-12-25)

sneed (2026-12-25): "come up with three more that are different types. rig em up for motions attacks sounds and remember their gore rules. id like one of them to be small fast rapid and
jump of walls and stuff (and ran run on walls etc). melee attackers."

- **The Clatter** (mended china, dog size, 3 to 5 together by night), **the Widow Fig** (5.2 m strangler fig that waits among trees), **the Tollgate** (4.3 m stone gateway that waits across the
  track). Bodies, movements, attacks, 33 sound cues, incidents, hitboxes. [monsters.md](../design/monsters.md) "China, wood and stone".
- **Running on walls** is one rule for any creature: a `wallRun` block on its def. [wall-running.md](../design/wall-running.md).
- **What a body is made of** (`race.madeOf`: china, wood, stone) decides how it chips, spills and breaks: `HardBreak.h/.cpp`. No blood in any of them.
- **Lying in wait** (`race.ambush`) and **packs** (`haunt.count`): [haunts.md](../design/haunts.md).
- Art and sound tools: [monster-making.md](../design/monster-making.md) "Hard ones", [voices.md](../design/voices.md) "Things that have no throat".

- All three were planned setting off, stopping hard, turning and striking (`film.py <who> <folder> plan`): the Clatter's feet no longer slide at a sprint, and the Tollgate turns in small
  steps (`LegGait` rule `twistMost`), or its legs would go through its own doors. A paw still brushes a door by up to 5 cm as it lifts.

Built on `vkx5yl` (to d66428de; the Porch Light, the Cradle, the Undertow) and holds all of it. **Merge vkx5yl first or take this branch for both.**

**For the PC**: `kk0xs1/monsters-hard.tar.gz` from the project files into `Rim3D_Codex` (as `Clatter`, `WidowFig`, `Tollgate`, listed in `assets/pc_files.txt`), then the art steps `codex-models` and
`animal-art`. Smokes: animals, load. **Never compiled in Unreal yet**; `uecheck.py` is clean.

Things to look at in the game first: feet on a wall while it turns a corner, the leap between two walls, a Clatter shot off a roof (all its pieces at once), the Widow Fig among real trees.
