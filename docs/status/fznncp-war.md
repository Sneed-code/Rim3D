# Fix for the war group from the long simulated runs (2026-12-22)

Branch `claude/project-thread-fznncp-war` (on `mks6fz-war`), sim only. The other fixes are in `fznncp.md`.

- With two armies on the map, a newly formed one put its reserve behind the main group of the army looked at before it (179 m
  away in the test), and after a load somewhere else again. `CommanderSystem::begin` looks at its own army first now.
  Test: "Commander: a new army's reserve waits behind its own main group, whatever army was looked at before".
