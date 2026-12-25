# Playtest pack: what sneed found while playing (2026-12-25)

On top of `mks6fz-empire` (PR 730). Its PC slot comes after the long games PR and ahead of `mks6fz-progress`; it takes what is finished by then.

- **Holds:** `ekemkj` b6274219 (the colony view's frame rate: every panel in the game's one window; smoke `colonyview`), `lsm3rl` ea4dfc01 (god mode: growing zones stand
  full grown at once). Each has its own note here.
- **Still to come:** build menu and roads crash, roofs and seeing inside, big animals, shutter doors and dark rooms, gunfire light, the MetaHuman face.
- **Smokes to add by hand:** `hud orders_world`.
- **Changed while packing:** `colonyview` fails on its time budget only when three of its five views are over it: another program can slow down one, our own fault slows down all.
