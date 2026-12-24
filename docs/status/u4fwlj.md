# RTS squad command layer and a cheaper crowd fight brain (2026-12-21)

sneed (2026-12-20): a switchable RTS layer to give big groups general goals (attack-move A to B, hold an area, guard), with
pawns still fighting smart (cover, helping mates, defenders falling back, attackers taking cover), on the core pawn AI.
Then (2026-12-21): big fights must cost less, since 200 a side took 25-32 ms a step.

**What changed**
- Sim: `SquadSystem` (`Squads.h/.cpp`): squads with a goal (Move, Attack-move, Hold area, Guard, Fall back), formations
  (Loose, Line, Column, Wedge, Box) with no size limit, moving together at the slowest pace, morale (attackers pinned or
  broken, defenders falling back to a second line), control groups 1-9. It only sets each fighter's anchor, leash and a
  few flags; the fighter AI does everything else. One new command (`Squad`), saved (`squads` section) and in replays.
  **Off by default**; with it off nothing changes (old replays and save hashes the same).
- Numbers: `data/defs/Rules/SquadRules.json` (spacing, pace, leashes, morale thresholds, all tweakable).
- Unreal: "Squads on/off" button beside Draft, a squad panel (orders and formations), Ctrl+1..9 / 1..9 control groups.
  **Not compiled on the PC yet** (uecheck passes). With the layer on, the top row's 1-3 are control groups, not game speed.
- Crowd brain: exact speed-ups in shot lines, friendly fire checks, melee reach and per-race lookups. 200 a side 32 ms -> 13.5
  ms a step, 100 a side 8.7 -> 4.4 ms; same decisions.

Design: `docs/design/squads.md`. Tests: `Tests/SquadTests.cpp` (plus a skipped crowd bench).
