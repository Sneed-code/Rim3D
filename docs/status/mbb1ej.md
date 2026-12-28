# The smoke `fights`, rewritten for today's game (2026-12-27)

On top of `mks6fz-playtest` ef398f8b. Only `SmokeTestFights.cpp`, its line in `docs/design/smoke-tests.md` and `tools/smoke_passes.json`; no game code.

**The two lines that looked like game faults are not.** The old scene was replayed against the sim in the cloud:

- **"The player faces 177 degrees after shooting east":** the three targets were left to themselves and walked up to the player within 7 seconds, one of them past
  them. When the first went down, the test turned the player to the next one, which stood due west (180 degrees in the replay). The player faced
  the pawn being shot at; the test only knew "east". The game also turns a body to its shot before firing (`UFightSubsystem::Fire`).
- **"A pawn is limp but up, or on its feet but down":** the target that went down was crawling (hurt in the torso, awake). Crawlers are drawn crawling, not limp, on purpose
  (`UFightSubsystem::SyncPawns`, body-health.md part D). The test was older than that rule.
- The third, "no tracer with the flash up": a bullet reaches a target 12 m away in 2 sim steps, less than one frame on a slow PC.

This is from the sim and the code; the old run's own log and pictures were not looked at.

**What the smoke does now:** no trees, everybody drafted so that they stand still, six targets east and one west. It starts with the rifle in hand and E swaps it for one on the ground.
Facing is judged at each shot against the pawn aimed at (75 degrees). Limp is judged by the game's own rule, and only if wrong for more than 1.5 s. The frozen shot
goes up over the row with the flash held. Phases wait for what they need instead of counting on the frame rate.

**New and only noted, not judged:** `turn_and_shoot`, a shot at somebody right behind. After one good run on the PC it may become a check: at most 75 degrees off.

**Checked:** the scene in the sim with seeds 42, 1, 2 and 3 (project files `mbb1ej/fights.cpp`), `uecheck`, `simcheck` on the file. Not compiled in Unreal, not run on the PC.
Don't put it on a pack before it has passed once on the PC.
