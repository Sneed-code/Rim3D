# Falling mech clusters, the last enemy mechs and their moves (branch claude/project-thread-r1vdkm, on mks6fz-empire), 2026-12-23

First round: Remnant clusters fall from the sky, sleep, wake and fight; 15 buildings with models; machines can drop on the colony;
the centroid has its three guns. `docs/design/mech-clusters.md`.
Second round (same day): searer, gazer, furnace, matriarch, spiker and regent with models, motions, sounds, guns and abilities;
binders call the three commanders; every war machine uses its own moves (slam, throw, ram, sweep, kick, parry, dodge...);
cluster machines whitish and more detailed; a new landing dust. `docs/design/mech-moves.md`.

- Old bug fixed on the way: a turret in an enemy place belonged to nobody and never shot. Now it does, so places are more dangerous.
- **Not yet compiled or run in Unreal.** New: `SkyFallSubsystem`, smoke `clusters`; changed: `AnimalActor` (sleeping pose, moves,
  cannon glow), `BlastFxSubsystem` (`SpawnLanding`, `MechMoveFx`), `FightSubsystem` (burning beams), `PowersPanelSubsystem` (call a
  commander), `LettersSubsystem` (cargo pods), `OverseerSubsystem` (one line in the box). Run `clusters mechs hud load`.
- Before the PC's art steps, from `/mnt/project-files/r1vdkm/` into `Rim3D_Codex`: `RemnantCluster.tar.gz` (15 GLBs and RC_Textures,
  repainted, replaces the first one) and `RemnantMechs.tar` (six `Mech_*` folders). Without them those things have no model.
- First things to look at on the PC: the fall and the dust in the game's own light, smoke thickness, frame rate with 24 burning
  pieces, the moves' clips against their blows, the furnace's cannon glow, whether a machine 3.6 m tall fits its clips on slopes.
- No PR until the coordinator says the line is clear.
