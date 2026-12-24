# Crash landing start

sneed 2026-12-09: everyone starts in a small landing pod; the pods smash down with thrusters braking, the ship chunks come
down as fast fiery meteors, dirt everywhere. A short cinematic follows your pod; when it hits, the screen goes black a
second and fades into overseer mode; the pods open and the people step out 1 to 3 s apart; only then are they controllable
and on the colonist bar. The pods are "damaged pods", only salvageable for steel, components and copper. The pod model is
generic (it will be reused).

## Sim

- Scenario `landing` (`Scenarios.json` CrashLanded: the Landings def `CrashPods`, docs/design/landing-system.md): the
  pods scatter within 13 m of the landing spot facing every way, at least 2 open cells apart (sneed 2026-12-10: "stagger
  the landings, locations and orientations"; before that they stood in one tidy row). Each pod's footprint is 2 x 4: the
  pod in the back half, its open ramp in the front half (`visual.meshAt` [0, -1, 0] draws the model on its half). The ramp
  and the pod's inside are open to walk (`walkOn`, sneed: "i asked the ramp to be walkable"), the back row solid.
  Unowned, a crater of dirt, ash and rubble round it (the ship chunks get bigger ones). Its own random stream.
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
  **Redone 2026-12-10 as the first user of the landing system** (landing-system.md; sneed: "this needs to be realistic.
  use whatever niagar etc. also the shuttles landed at the same time.. and disapear as the ceinamtic does"): the pods
  touch down one after another (0.7 to 2.4 s apart, yours part way through), each real pod shown the moment its stand-in
  lands, the camera rising to watch the rest, then a 3 s glide into the overseer view as the clock starts; no black.
  Re-entry is a live Niagara plasma sheath on each heat shield with its glow, shed sparks and smoke trails lower down.
  On impacts: earth bursts, dust rings, camera shake, `Pod_Impact` / `Meteor_Impact` once each. Every held loop stops when it ends (it used to play on forever:
  `SoundSubsystem::HoldLoop` keys had no kind the loop scan stopped). Esc, Space or a click skips. Console `Intro.Play`.
- **Re-entry by the rules (2026-12-21**, sneed: "the atmosphere entry is just a basic low poly fire thing ... trailing
  fumes are the same ... this has to be a rule"): every pod and chunk is drawn by `UEntryFxSubsystem`
  (docs/design/entry-fx.md): a plasma sheath shaped to its own hull with the bow shock and a long ragged wake, its skin
  glowing at its temperature (still dull red and smoking after the fire, lower down), an ionised trail and smoke laid by
  distance. The high shot feeds it the true speed (6.5 km/s at 42 km to 1.2 km/s at 12 km), the chunks 3.5 km/s.
- The pod's moving parts: `HatchOpen` plays when `opened` (and holds), legs deployed always.
- Smoke test `newgame`: phases `newgame_intro`, `newgame_landed`, `newgame_pods_out`.

After the film, in a game with the main story, the ship itself goes down in the distance and loose hull keeps falling for a
few minutes: `UStoryOpeningSubsystem`, [story.md](story.md) "The opening".

Model: Neon (brief `tools/neon_assets/LandingPod.md`). Sounds `Pod_Reentry`, `Pod_SonicBoom`, `Pod_Fall`,
`Pod_Thrusters`, `Pod_Impact`, `Pod_Hatch`, `Meteor_Roar`, `Meteor_Impact` (Stable Audio takes in Git plus Freesound CC0
recordings in `sound_picks.json`, 2026-12-10: a seamless rocket roar, the Chelyabinsk meteor, a shuttle launch rumble,
the Falcon 9 landing boom, air rushes, rocket engines, structure and scrap metal crashes).
