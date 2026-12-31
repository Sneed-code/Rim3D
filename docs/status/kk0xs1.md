# Two monsters that aren't flesh, one rule for running on walls, and dead monsters that fall limp (2026-12-26)

sneed (2026-12-25): "come up with three more that are different types. rig em up for motions attacks sounds and remember their gore rules. id like one of them to be small fast rapid and
jump of walls and stuff (and ran run on walls etc). melee attackers."

sneed (2026-12-25, after the film): "i dont like the door monster none of that ... make sure when dead etc too they have weighted ragdool physics etc and relaxed arms joints
etc so its not rigid."

- **The Tollgate is gone**, with everything made only for it. No more monsters that are doors or buildings.
- **Dead monsters fall limp** by their weight, joints loose: the Guess, the Porch Light, the Cradle, the Undertow, the Widow Fig (the Clatter falls to pieces). They used to
  play a fixed fall and lie stiff. [monsters.md](../design/monsters.md) "Dying"; tested without Unreal by `tools/monsters/limp.py`.
- **The Clatter** (mended china, dog size, 3 to 5 together by night), **the Widow Fig** (5.2 m strangler fig that waits among trees). Bodies, movements,
  attacks, 21 sound cues, incidents, hitboxes. [monsters.md](../design/monsters.md) "China and wood".
- **Running on walls** is one rule for any creature: a `wallRun` block on its def. [wall-running.md](../design/wall-running.md).
- **What a body is made of** (`race.madeOf`: china, wood) decides how it chips, spills and breaks: `HardBreak.h/.cpp`. No blood in any of them.
- **Lying in wait** (`race.ambush`) and **packs** (`haunt.count`): [haunts.md](../design/haunts.md).
- Art and sound tools: [monster-making.md](../design/monster-making.md) "Hard ones", [voices.md](../design/voices.md) "Things that have no throat".

Built on `vkx5yl` (to 2c3add0c; the Porch Light, the Cradle, the Undertow) and holds all of it. **Merge vkx5yl first or take this branch for both.**

**For the PC**: `kk0xs1/monsters-hard.tar.gz` from the project files into `Rim3D_Codex` (as `Clatter`, `WidowFig`, listed in `assets/pc_files.txt`), then the art steps `codex-models` and
`animal-art`. Smokes: animals, load. **Never compiled in Unreal yet**; `uecheck.py` is clean.

Things to look at in the game first: feet on a wall while it turns a corner, the leap between two walls, a Clatter shot off a roof (all its pieces at once), the Widow Fig among real trees, and how
each dead one falls: on a slope, beside a wall, and once more after a save is loaded.
