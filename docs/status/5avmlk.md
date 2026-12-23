# Power poles and hanging wires (2026-12-23)

Branch `claude/project-thread-5avmlk`, on `mks6fz-empire`. No PR until the coordinator says the line is clear.
**Cloud only: the Unreal code has never been compiled or run.** Design: `docs/design/power-wires.md`.

In it: click-to-connect tool, three poles, wall brackets and masts, wires that sag and swing, builders who climb and string them,
torn live wires, mending, saves (section `wires`), smoke `wires`, Debug scene "Power poles and wires".

## Before the PC test

1. Copy project files `5avmlk/powerlines-pack/` (nine model folders and `BS_Textures/T_PL_*`) into `Rim3D_Codex\`, nothing is
   overwritten. The models also use the `T_BS_*` and `T_RF_*` textures that are already there.
2. Art steps: `codex-models`, `codex-art`, `foliage-materials`, `wire-art`, `wet-look`.
3. Smokes: `wires` (line, storm, close, builder, torn; never run before), then `power` and `orders`.

Look at: which way the wind leans the wires against the flags, the hands on the wire while stringing, climbing feet on the
pole's steps, and the milliseconds `wireMs`.

## When joined with the oil branch (`gcu6pv`)

Its `Rules/PlasticRules.json` adds plastic to industrial buildings by itself. Poles must work long before the first refinery: put
`PowerPost`, `UtilityPole` and `PowerPylon` in its "never" list.
