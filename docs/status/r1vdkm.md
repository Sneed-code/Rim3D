# Falling mech clusters, the last enemy mechs and their moves (branch claude/project-thread-r1vdkm, on mks6fz-empire), 2026-12-23

First round: Remnant clusters fall from the sky, sleep, wake and fight; 15 buildings with models; machines can drop on the colony;
the centroid has its three guns. `docs/design/mech-clusters.md`.
Second round (same day): searer, gazer, furnace, matriarch, spiker and regent with models, motions, sounds, guns and abilities;
binders call the three commanders; every war machine uses its own moves (slam, throw, ram, sweep, kick, parry, dodge...);
cluster machines whitish and more detailed; a new landing dust. `docs/design/mech-moves.md`.
Third round (same day, sneed's marks on the furnace): no bare simple shapes left on the six mechs and the 15 cluster machines,
real grain, and wear as its own light layer. All 21 models pass g39irc's `check_surfaces.py` with nothing plain. Only the model files and their scripts changed, no game code.
`docs/design/mech-clusters.md`, "Shapes and surfaces".

- Old bug fixed on the way: a turret in an enemy place belonged to nobody and never shot. Now it does, so places are more dangerous.
- **Not yet compiled or run in Unreal.** New: `SkyFallSubsystem`, smoke `clusters`; changed: `AnimalActor` (sleeping pose, moves,
  cannon glow), `BlastFxSubsystem` (`SpawnLanding`, `MechMoveFx`), `FightSubsystem` (burning beams), `PowersPanelSubsystem` (call a
  commander), `LettersSubsystem` (cargo pods), `OverseerSubsystem` (one line in the box). Run `clusters mechs hud load`.
- Before the PC's art steps, from `/mnt/project-files/r1vdkm/` into `Rim3D_Codex`: `RemnantCluster.tar.gz` (15 GLBs and RC_Textures,
  third version, replaces the earlier ones) and `RemnantMechs.tar` (six `Mech_*` folders, also the third version). Without them those things have no model.
- First things to look at on the PC: the fall and the dust in the game's own light, smoke thickness, frame rate with 24 burning
  pieces, the moves' clips against their blows, the furnace's cannon glow, whether a machine 3.6 m tall fits its clips on slopes.
- The finest grain comes from branch g39irc (it lays it on every model in the wet-look step): land this branch after it or with it.
- No PR until the coordinator says the line is clear.
