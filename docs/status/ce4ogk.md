# AI branches put together: squads, town AI, danger paths, attacking settlements (2026-12-22)

sneed (2026-12-22) asked for the finished, parked branches to be fitted together so they don't fail one by one later. This
is u4fwlj (RTS squads and the crowd speed-ups), gonx4a (town AI), bruuqe (danger-aware paths) and bo7qx0 (attacking
settlements) in one branch; each keeps its own note. **No PR until the coordinator says the PC line is clear.**

What had to change to make them work together:

- **Towns and assaults.** A town stamped on a settlement's own map gives the defenders' commander its gate, wall towers and
  town hall as hold points (`Sim::townHoldPoints`). While an assault runs, `stepTowns` leaves posted fighters alone; before,
  the town's hourly plan pulled them off the wall. Test: the last case in `AssaultTests.cpp`.
- **Allies.** An allied contingent counts as the player's side for danger maps, friendly fire checks, suppression, man-down
  shock, noises and aircraft gunners too (`FighterSystem::sideOf`), not only for picking targets.
- **Saves.** Sections `squads`, `danger` and `assault` in that order at the end.

Will clash with PRs 647 (Bridge, Replay, Commands, Pathfinder) and 650 (Fighters, Pathfinder) once those merge. The Unreal
side (squad panel, assault strip, town scene) has only passed uecheck, never the PC compile.
