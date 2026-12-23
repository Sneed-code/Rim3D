# sodt7p: clan, raider and Concord towns (2026-12-23)

sneed asked for towns of different levels that fit their faction and look. Built in the cloud on top of `mks6fz-empire`, **no PR until the line
is clear, never compiled in Unreal**. Design, pieces and commands: `docs/design/faction-towns.md`.

- Sim: `TownGen` (planner), `TownDress` (look), `stampTown` clears and levels the ground and uses a style's own walls; five styles,
  three sizes each, all in `data/defs/Rules/TownStyles.json`. The save's towns section got three additive fields.
- **Settlements of clans, pirates and the Concord are now these towns** instead of the old walled base.
- Unreal: `USiteDressSubsystem` draws towns too; three Debug scenes (townclan, townpirate, townconcord). uecheck clean.
- Art: 133 pieces, not in Git. Before the PC test unpack `sodt7p/town-kit.tar.gz` (project files) into `Rim3D_Codex`; then the usual
  codex-models and codex-art steps make them.
- PC smokes to run: buildings load sites. Look at one town of each kind by day and by night.
