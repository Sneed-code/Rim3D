# Crash landing start

sneed 2026-12-09: everyone starts in a small landing pod; the pods smash down with thrusters braking, the ship chunks come
down as fast fiery meteors, dirt everywhere. A short cinematic follows your pod; when it hits, the screen goes black a
second and fades into overseer mode; the pods open and the people step out 1 to 3 s apart; only then are they controllable
and on the colonist bar. The pods are "damaged pods", only salvageable for steel, components and copper. The pod model is
generic (it will be reused).

## Sim

- Scenario `landingPod` (`Scenarios.json` CrashLanded: `DamagedPod`): the pods stand in one tidy row (sneed 2026-12-10:
  "the pods locations are varied and face in different directions ... fix that"), 2 empty cells apart, every hatch facing
  +y, at the nearest place to the landing spot where the whole row and the cells at the ramps' feet are open ground. Each
  pod's footprint is 2 x 4: the pod in the back half, its open ramp in the front half, all of it solid (`visual.meshAt`
  [0, -1, 0] draws the model on its half). Unowned, a crater of dirt, ash and rubble round it (the ship chunks get bigger
  ones). Its own random stream (existing starts are unchanged).
- The pawn carries `InPod{pod, wait, step, exit}`: the first hatch opens at once when the clock starts (`PodOpen`, event
  `PodOpened`), the others 1 to 3 s after the one before; 1.6 s after its hatch opens the pawn walks from its seat down the
  middle of the ramp over 2.5 s (Mover velocity, so the walk clip plays) and steps off its foot (`PodExited`). The
  snapshot's `podLift` draws it on the pod's floor (0.13 m up) and down the ramp's slope (`podLiftAt`). Inside, a pawn takes no jobs, has no
  fights and is not drawn, picked, listed or controllable.
- `DamagedPod`: deconstruct for steel 60, 4 components, copper 20. Not buildable.

## Unreal

- `UCrashIntroSubsystem` (started from `LandColony`; redone 2026-12-10, sneed: "it uses low pixel atmospheric fire ...
  i want realism. it should start much higher and faster as it enters atmosphere then show a bit lower without the
  fire"): the sim waits; stand-ins of the pods and chunks fall (the real ones hidden, `UBuildingSubsystem::SetHiddenThings`)
  in two shots. **High shot** (5 s): the pods plunge from 42 km to 12 km at about 6 km/s, heat shield first, in a wide
  formation, each wrapped in a plasma shock layer and a long wake (engine spheres stretched, `M_ReentryPlasma` from the
  FightMaterials commandlet: white-hot at the shield, orange to violet down the wake, rushing streaks) and lit by its own
  orange light; the camera is locked beside your pod with a slight buffet; `Pod_Reentry` roars. A 0.35 s dip to black
  each way and `Pod_SonicBoom`. **Low shot** (6.5 s): from 1.2 km, no fire, a little smoke off the shield, `Pod_Fall`
  wind; the chunks streak in ahead as burning meteors; four braking jets from 0.55 of the way down (`Pod_Thrusters`).
  **Every pod hits at the same moment** (sneed: "the pods land at different times too ... fix that"). On impacts: earth
  bursts, dust rings, camera shake, `Pod_Impact` / `Meteor_Impact` once each. Then black, 1 s black, the overseer view over
  the pods and a 3 s fade in as the clock starts. Every held loop stops when it ends (it used to play on forever:
  `SoundSubsystem::HoldLoop` keys had no kind the loop scan stopped). Esc, Space or a click skips. Console `Intro.Play`.
- The pod's moving parts: `HatchOpen` plays when `opened` (and holds), legs deployed always.
- Smoke test `newgame`: phases `newgame_intro`, `newgame_landed`, `newgame_pods_out`.

Model: Neon (brief `tools/neon_assets/LandingPod.md`). Sounds `Pod_Reentry`, `Pod_SonicBoom`, `Pod_Fall`,
`Pod_Thrusters`, `Pod_Impact`, `Pod_Hatch`, `Meteor_Roar`, `Meteor_Impact` (Stable Audio takes in Git plus Freesound CC0
recordings in `sound_picks.json`, 2026-12-10: a seamless rocket roar, the Chelyabinsk meteor, a shuttle launch rumble,
the Falcon 9 landing boom, air rushes, rocket engines, structure and scrap metal crashes).
