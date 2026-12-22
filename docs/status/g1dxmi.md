# Departments: running a colony of hundreds (2026-12-22)

Branch `claude/project-thread-g1dxmi` (main plus `claude/project-thread-kegtlq` merged in). sneed, 2026-12-22: start with a few
people, end with hundreds, with schedules, rules and people in charge coming in as the colony grows. Design, numbers and what
is not done: `docs/design/departments.md`.

- **Sim:** `Departments`, `StockKeeper`, `ColonyReport`; one new command (`DepartmentCommand`, last in the `Command` variant) and one
  save section (`departments`). A colony with no department and no stock target runs exactly as before (same state hash).
- **Auto assign:** best skill first, gaps such as no cook filled first, roles even or in the player's ratios; for new people and at a press,
  with a preview and one undo. `AutoAssign.cpp`, `ColonyHudAutoAssign.cpp` (never compiled in Unreal), `Rules/AutoAssignRules.json`.
- **Data (all ours):** `Rules/DepartmentRules.json`, `Departments/Departments.json`.
- **Unreal, never compiled:** a Colony tab (`ColonyHudColony.cpp`, `EHudTab::Colony`) that opens at 8 people, and a lesson about it. The colonist bar keeps to
  two rows: past that it shows whoever needs the player, and a "+172" button opens the Colony tab.
- **Speed:** in colonies over 40 people moods take turns; the search for somewhere warm or cool gives up at once when no such
  place exists. Numbers in `docs/design/sim-cost.md` "Crowds".
- **Tools:** `simrun --scenario crowd --people N`.
- **For the merge:** other waiting branches also add to the end of the `Command` variant and to `EHudTab` (v48lmi, 6ul6be, c8ivgi).
  PC smokes: load hud panels.
