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

**Merging main in after PRs 650 and 647 land, watch these (the compiler won't catch the first two):**

- 650 gives `Pathfinder::request` a third argument `bool vaults`; this branch gives it `FactionId avoid` in the same place.
  A bool turns silently into a side number and back. Keep both, in the order `(start, goal, vaults, avoid)`, and check every
  call: the fighters' walk to their spot passes both.
- 650 and this branch each add a field to a saved path request. 650 takes section `paths` version 2 (`vaults`), so this
  branch already uses version 3 (`avoid`): keep both checks and leave the section at 3.
- 647 adds its commands in the same places as `SquadCommand` and `AssaultCommand` (Bridge, Replay, Commands.h): keep all.

The Unreal side (squad panel, assault strip, town scene) has only passed uecheck, never the PC compile.

**Paused 2026-12-22 (saving usage).** Squads and assaults together went past MSVC's 128 nested blocks; `AssaultCommand` now sits
outside the long chains (Replay, Bridge, Sim), and **new commands must go there too**. At 69cdcd5 all Linux tests pass; the
Windows jobs of GitHub run 50933032693 hadn't finished. Left to do: read that run's result, then send sneed the group list.
