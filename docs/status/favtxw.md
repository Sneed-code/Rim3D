# First quests, quest XP, difficulty in the settings, the first day's traveller (2026-12-23)

sneed 2026-12-23. On top of `mks6fz-empire` with `0zbfaf` (levels) merged in. Sim, data, Unreal; no art steps. Detail:
`docs/design/difficulty.md`, `travellers.md`, `story.md`.

- **Difficulty** is one sum for raids and quests: base 10 in full, then shares of level and colony, +1% a day. RimWorld's points curves are gone.
  **Raid sizes are checked with `simrun --difficulty-table`; run it after touching raids, pawn kinds or gear prices.**
- Settings > Difficulty: presets and sliders, in a running game (the old side quest tuning menu, extended).
- Quest XP by effort: 5, 10, 20, 40, 80. Story quest 1 is now "establish a colony", quest 2 "find and investigate the ship you came on", guarded by the
  ship's own broken security machines.
- First raid: one or two drifters, days 3 to 6. First day: a traveller with one of three side quests; no other chance events before day 3.
- Quest list on the right side in both views (key `;`), main and side quests apart.
- **For other branches**: insect lair: `Place_InsectLair` starts once `Sim::siteByKey("lair.home")` says `found`; size its garrison with
  `quests().questPointsFor(4)`. Fixed start map (bn7uf0): the wreck `story.long_mercy` should go to `map.plan()->area("ship")` when both are in.
  Factions (85hmdp): travellers read `firstFriend` and `rival`.
- **Not compiled in Unreal.** On the PC: smokes `quests`, `hud`, `load`, `screens`. Look at the list's place on the right, the settings page, and how
  the raptor's colours look on its skin (`tint` in `Quests/Travellers.json`).
