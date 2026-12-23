# Gliders, parachutes and paratroopers (rzdgv5, 2026-12-23)

Design: `docs/design/gliders.md`. On top of `mks6fz-progress` and 7hxvjo (floating rocks, with its work craft, `7b036527e`); no PR until the PC line is clear.

- **Sim:** `Glide`, `GlideWay`, `Airdrop`; save sections of their own; `GliderCommand`. Raids by drop: `kRaidByDrop`.
- **Unreal:** `PawnGlider.cpp`, `GliderSubsystem`, flyover craft in `ShuttleSubsystem`, settings page 4 in the game menu,
  paratrooper buttons in the events window. uecheck passes, **never compiled**.
- **Needs on the PC:** `rzdgv5/glider_pack.zip` (project files) unpacked at the repo root, then art step `codex-art` (12 new
  models) and the sound step (4 new Freesound recordings).
- Allies who drop paratroopers come to help the same way, too.
- **PC test:** smoke `gliders`. First look at: hands on the bar, the side the glider faces, cloth seen from both sides, camera
  distance, the ripple's size (guesses), loudness of the air.
- **Shared with 7hxvjo:** `WayOver.h`; small edits in `Riding`, `Flight`, `Save`, `Replay`.
- **Not done:** shooting from under a glider, gliders for animals, towed or thermal flying.
