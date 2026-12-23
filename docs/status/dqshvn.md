# First version of the combat talent trees (2026-12-22)

sneed 2026-12-22 ("talent trees will be cybernetics, biology, psy (magic), engineering", combat only for now). On top of
`mks6fz-empire`, which holds the full-screen profile (c8ivgi). Sim, data, sounds, Unreal; no art steps. Detail: `docs/design/talents.md`.

- 28 talents, 7 a tree. New: one **move** a tree on keys 1 to 4 (Overclock, Adrenal Surge, Force Wave, Field Barrier), and
  talents that only count at the right moment (after a kill, standing still, badly hurt).
- **Quick Hands and Gunslinger did nothing**: they made reloads faster and guns no longer reload. They now speed up weapon
  swaps and the wait between bursts.
- Talents page: each tree's move is a wide card at the bottom. While walking, a small bar under the health bar shows the moves.
- On foot, number keys 1 to 3 stop setting the game speed once the move on that key is learned (F3, the numpad and the overseer view still do).
- **Not compiled in Unreal.** The page and the bar were drawn in the cloud with their real code. On the PC: smokes `profile`, `hud`, `load`.
