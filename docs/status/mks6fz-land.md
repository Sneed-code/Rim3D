# Combined branch 5 of 5, land: mountains, cliffs, coast, forests, plants, planet map, city (2026-12-22)

In it: `aaxemi` (cliff scans; holds `zor194` coast, `btlxe6` terrain rules and `0k35e8` mountains), `w27nqb` (forests, ruins, caves;
holds `3divcl`), `zpm2gg` (99 jungle plants), `5jsgwm` (planet map), `ce4ogk-city` (shop signs `72cfxk`, shop rows `t9ytd6`, city generator
`gklgn0`, tribal village `llxo7d`). Needs `bases` **and PR 665, whose commits it holds**: only after 665 is in.

- **Files for the PC first:** plants are already in `Rim3D_Codex\PlantLibrary`. Check that `Rim3D_Codex\_backlog` has the rock kits and
  `Rim3D_Codex\Megascans` the cliff scans. The beach and terrain props (`Rim3D_Codex\_backlog\TerrainProps`) still have to be
  converted in the cloud; a missing one is skipped. New art steps: `plant-art`, `rock-kit-*`, `cliff-scans-*`, `terrain-props-*`; `water-art`
  runs again. This is the longest art run of the five.
- **Smokes:** load, parkour, orders, hud, screens, water, flood, horizon, saves, mountains.
- **Every start map changes** (new planet, new land rules): a smoke that depends on what lies near the start may fail for that reason
  alone. The land on big maps in old saves may change.
- **Merged on purpose:** the planet's river is carved first, then ranges, waterfalls, land forms and the coast, so a river runs out
  to sea; the still sea takes no watermill. The ground material had 13 texture samplers of its own with a hard limit of 16
  for the whole shader: mud, water and the variant arrays now share the engine's wrapping sampler (8 of its own left).
  **Unproven until the PC builds the material.**
- Left: forest props could pick from the plant library (`colony::PlantLibrary::pick` in `UProcDressSubsystem`); `ForestRules` calls +Y
  north while the world map's north is y = 0 (only which slopes are sunny).

These combined branches replace the separate ones: open no PR from a branch named here. Each group holds the one before
it, so they go in one at a time in this order: PR 723, `colony`, `story`, `war`, `bases`, `land` (all named
`claude/project-thread-mks6fz-<group>`). The original branches are untouched; every merge is a merge commit, so git knows
they are in. **Nothing here has been compiled or seen in Unreal.**
