# sodt7p: clan, raider and Concord towns (2026-12-23)

sneed asked for towns of different levels that fit their faction and look. Built in the cloud on top of `mks6fz-empire`, **no PR until the line
is clear, never compiled in Unreal**. Design, pieces and commands: `docs/design/faction-towns.md`.

- Sim: `TownGen` (planner), `TownDress` (look), `stampTown` clears and levels the ground and uses a style's own walls; five styles,
  three sizes each, all in `data/defs/Rules/TownStyles.json`. The save's towns section got three additive fields.
- **Settlements of clans, pirates and the Concord are now these towns** instead of the old walled base.
- Unreal: `USiteDressSubsystem` draws towns too; three Debug scenes (townclan, townpirate, townconcord). uecheck clean.
- **Second pass, far more detail** (sneed: "these need way more detail"): litter, path edges, porches, awnings, lines between houses, things on
  roofs, real doors, layered imperial fronts, carving, dark windows, the one ornate emblem, 2K sheets; all by the lists in `TownStyles.json`.
- **Third pass, insides and the raiders' yard** (art baseline): every house is furnished by rules (own beds, tables, seats; walls, shelves, beams,
  ceilings, rugs), and the yard has a stall, hoist, grill, tables and seats round the fire. New `TownRooms`, `dress.inside`, 13 new things.
- Art: 328 pieces, not in Git. Before the PC test unpack `sodt7p/town-kit.tar.gz` (project files) into `Rim3D_Codex`; then the usual
  codex-models and codex-art steps make them.
- PC smokes to run: buildings load sites. Look at one town of each kind by day and by night.
- **Enemy towns**: everyone in one defends it (the outer line leaves a quarter of its posts, the far side, empty), peace ends the fight at once,
  and fighters no longer take their own side's turrets for the colony's (`Fighters.cpp`, also true for old places' guards).
- Tests in the cloud: all unit tests and simulations pass. `simrun_visit` takes minutes; it did before this branch too.
- Pictures (preview renders, not the game): project files `sodt7p/preview/`.
