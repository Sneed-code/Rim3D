# Developer travel: any tile at once, can't be hurt, nobody hostile (2026-12-22)

sneed (2026-12-22) wants to look round towns and cities without being shot. F10, Developer options has two switches ("Can't be
hurt", "Nobody turns hostile") and "Travel anywhere" (home, a list of towns, or a tile on the world map, which has a "Go there
now" button). Sim, Unreal side, tests and docs: `docs/design/dev-travel.md`. Save section `godMode` is now version 2.

**Never compiled or run in Unreal.** Only the PC can prove: that it compiles; that the walking view and camera carry on after
the jump; the look of the menu page and the world map button; the hitch while a town's map is made; how the towns draw.
Smoke test for all of it: `devtravel` (its rule is in smoke_map.json; the changed files also bring load, hud and saves).

**Clashes to expect with waiting branches**
- `WorldScreenSubsystem.cpp`: 6ul6be (travel panel; its GetColonySim lines say the same as ours, keep its Tick), ce4ogk, 5jsgwm (new
  planet map). Ours is one line in the facts panel (`DrawDevTravel(*World);`) and the two GetColonySim lines.
- Sim: ce4ogk (squads, town AI: its commander and town plan must respect `Fighters::setPeace` and `Trade::relation`), 1xmd9u and
  ymm3x2 (Fighters, Raids), 7n9xzd (Replay, one line).
- g4wdww (quests with places on other maps) and 80c2db: such maps must be kept in `Sim::dropDevMaps`.
- `ColonyHudSubsystem` F10 menu: page 3 is ours.

Walking the Thalassa district: done on branch dhl24z, which contains this one. Not done: taking companions along.
