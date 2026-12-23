# Falling mech clusters (branch claude/project-thread-r1vdkm, on mks6fz-empire), 2026-12-23

Remnant clusters fall from the sky, sleep, wake and fight; 15 new buildings with models; machines can drop on the colony; the
centroid has its three guns. How it works and what is left: `docs/design/mech-clusters.md`.

- Old bug fixed on the way: a turret in an enemy place belonged to nobody and never shot. Now it does, so places are more dangerous.
- **Not yet compiled or run in Unreal.** New: `SkyFallSubsystem`, smoke `clusters`; changed: `AnimalActor` (sleeping pose),
  `LettersSubsystem` (cargo pods), `OverseerSubsystem` (one line in the box). Also run `mechs`, `hud`, `load`.
- Before the PC's art steps: copy `/mnt/project-files/r1vdkm/RemnantCluster.tar.gz` into `Rim3D_Codex` (15 GLBs and RC_Textures).
- First things to look at on the PC: the fall in the game's own light, how thick the smoke is, the dust, frame rate with 24 burning
  pieces.
- No PR until the coordinator says the line is clear.
