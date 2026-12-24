# Smokes for boats, feasts, story scenes and the insect lair (2026-12-24)

Asked for by the coordinator after the code reading of 12-24 (sneed: no failures, no mistake twice). On top of `mks6fz-more` and the
fix branches of thread pqcpx5. Nothing here has run in Unreal yet; the sim half of each smoke passes in the cloud.

- New smokes `boats`, `feasts`, `scenes`, `insectlair` (`SmokeTest<Name>.cpp`), each with its rule in `tools/pcqueue/smoke_map.json`. They wait
  for things to be drawn (`Phase.Ready`), count sim steps, never frames, and use `MaxPhaseStep`, so a slow PC or one long freeze doesn't fail them.
- **`ColonyHud::PressForTest()`** (ColonyHudStyle.h): a smoke names a button's text and the next one drawn with it counts as clicked, from inside the
  drawing, as the mouse's click does. That finds orders that do nothing, or break the list being drawn, while the game is paused.
- Fixed on the way: **the orders of the boat panel (Unload, Sail to, Stop, the F key) did nothing while the game was paused.** They now step the sim
  once, as the other windows do, after the panel is drawn (`UBoatSubsystem::Tick`).
- `scenes` knows nothing about any one scene: it takes the first building whose `use.scene` names one, or plays the first scene there is.
