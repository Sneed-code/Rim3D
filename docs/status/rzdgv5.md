# Gliders, parachutes and paratroopers (rzdgv5, 2026-12-23)

Design: `docs/design/gliders.md`. On top of `mks6fz-progress` and 7hxvjo (floating rocks, with its work craft, `7b036527e`); no PR until the PC line is clear.
Now also contains `claude/project-thread-hhe281` (loose cloth, `2a265c6ff`) and with it uqvyde (no clipping).

- **Sim:** `Glide`, `GlideWay`, `Airdrop`; save sections of their own; `GliderCommand`. Raids by drop: `kRaidByDrop`.
- **Unreal:** `PawnGlider.cpp`, `GliderSubsystem`, flyover craft in `ShuttleSubsystem`, settings page 4 in the game menu,
  paratrooper buttons in the events window. uecheck passes, **never compiled**.
- **Needs on the PC:** `rzdgv5/glider_pack.zip` (project files) unpacked at the repo root, then art step `codex-art` (15 new
  models), the sound step (4 new Freesound recordings), and hhe281's `cloth-art`; then `wet-look`.
  The pack was remade on 12-24: older copies lack the patched glider.
- **12-24:** patched glider (sewn scraps, no research); real cloth when opening, tearing and folding (`GlideCloth`), ripple for the rest.
- Allies who drop paratroopers come to help the same way, too.
- **PC test:** smoke `gliders`. First look at: hands on the bar, the side the glider faces, cloth seen from both sides, camera
  distance, the ripple's size (guesses), the cloth while it folds, its cost, loudness of the air.
- **Shared with 7hxvjo:** `WayOver.h`; small edits in `Riding`, `Flight`, `Save`, `Replay`.
- **Not done:** shooting from under a glider, gliders for animals, towed or thermal flying.
