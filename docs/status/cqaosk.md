# Friendly factions fight beside you (2026-12-22, done in the cloud, no PR yet)

Branch `claude/project-thread-cqaosk`. How it works: `docs/design/allies.md`. No PR and no PC test until the coordinator says the PC line is clear.

**Must merge first, in this order:** `ce4ogk` (squads, town AI, attacks on cities), `1xmd9u` (big battles), `ymm3x2` (raid commander);
and `dugvkj` (developer travel, "Nobody turns hostile") at any point before this. This branch contains all four plus main of 12-22.

- Factions that like the colony send fighters, to defend it or to join its attack on a settlement: allies for goodwill, anyone who isn't an
  enemy for silver, and sometimes allies come unasked when a big raid comes.
- They fight on the colony's side, steal nothing, and go home when it's over, carrying their wounded.
- Their dead cost goodwill. Shooting them by mistake is forgiven twice; killing them sends them home, then makes them enemies.
- Asking, hiring and sending home: Factions window, and the strip shown while attacking a settlement. A blue arrowhead with the
  faction's name stands over each of them. News comes as letters.
- Guns, traps and mortars of the colony leave them alone (before this branch they shot at allied fighters in an attack).
- Tuning: `data/defs/Rules/AllyRules.json`.

**Unreal side not compiled yet.** Changed: TradePanel, Fight (marks), Letters, Orders (the click menu), HandsOn, WeaponDraw (melee aim),
Sound (music), ColonyHudLessons. New smoke: `allies` (with its rule in `smoke_map.json`).

**Speed** (`simrun --battle N --allies M`, cloud machine; the budget is 33 ms a step at 1x): 200 a side takes 12.8 ms a step on average
(dearest second 20.9, worst single step 45.3); with 100 friends besides, 500 fighters in all, 14.5 ms (24.7, 46.3). 40 a side with 28
friends takes 1 to 2 ms. In those fights every friend able to go had gone home by the end, and the colony's side hit none of them.

**Old bug found and fixed here (also in main):** a downed crawler thrown by a blast lies still for 2.5 s, and that rest wasn't saved, so
a game saved at that moment went on a little differently. Save section `patch` is now version 2. `SaveSoakTests` caught it.

**Overlaps to expect when merging:** `TradePanelSubsystem` and `OrdersSubsystem` (6ul6be, xziuoc), `FightSubsystem` and `WeaponDrawSubsystem`
(638, 648, 716), `Commands.h`, `Replay.cpp`, `Save.cpp`, `Bridge.cpp` (every branch adds at the same ends: keep both).
