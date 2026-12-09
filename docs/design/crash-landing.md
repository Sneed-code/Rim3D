# Crash landing start

sneed 2026-12-09: everyone starts in a small landing pod; the pods smash down with thrusters braking, the ship chunks come
down as fast fiery meteors, dirt everywhere. A short cinematic follows your pod; when it hits, the screen goes black a
second and fades into overseer mode; the pods open and the people step out 1 to 3 s apart; only then are they controllable
and on the colonist bar. The pods are "damaged pods", only salvageable for steel, components and copper. The pod model is
generic (it will be reused).

## Sim

- Scenario `landingPod` (`Scenarios.json` CrashLanded: `DamagedPod`): each starting person gets a 2x2 pod, Unowned, 5 cells
  apart, a crater of dirt, ash and rubble round it (the ship chunks get bigger ones). Its own random stream (existing
  starts are unchanged).
- The pawn carries `InPod{pod, wait, step, exit}`: the first hatch opens at once when the clock starts (`PodOpen`, event
  `PodOpened`), the others 1 to 3 s after the one before; 1.6 s after its hatch opens the pawn walks out over 1.5 s
  (Mover velocity, so the walk clip plays) to the cell in front and `PodExited`. Inside, a pawn takes no jobs, has no
  fights and is not drawn, picked, listed or controllable.
- `DamagedPod`: deconstruct for steel 60, 4 components, copper 20. Not buildable.

## Unreal

- `UCrashIntroSubsystem` (started from `LandColony`): the sim waits; stand-ins of the pods and chunks fall (the real ones
  hidden, `UBuildingSubsystem::SetHiddenThings`), re-entry fire and smoke, then four braking jets from 0.55 of the way
  down; chunks tumble in ahead as burning meteors. The camera rides beside your pod. On impacts: earth bursts, dust rings,
  camera shake, `Pod_Impact` / `Meteor_Impact`. Your pod lands last: cut to black, 1 s black, then the overseer view over
  the pods and a 1.4 s fade in as the clock starts. Esc, Space or a click skips. Console `Intro.Play`.
- The pod's moving parts: `HatchOpen` plays when `opened` (and holds), legs deployed always.
- Smoke test `newgame`: phases `newgame_intro`, `newgame_landed`, `newgame_pods_out`.

Model: Neon (brief `tools/neon_assets/LandingPod.md`). Sounds `Pod_Fall`, `Pod_Thrusters`, `Pod_Impact`, `Pod_Hatch`,
`Meteor_Roar`, `Meteor_Impact`.
