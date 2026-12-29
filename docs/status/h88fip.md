# Menu to spawn events (2026-12-23)

sneed asked: "add a dev option to spawn events by the way so i can test them later in game". On top of mks6fz-empire. F10 >
Developer options > **Spawn an event**: every incident, side quest, story chapter and remnant commander, read from the data
files, with faction, way of coming, size and place where they make sense; Clear per event, clear all, remove every enemy.
Sim, Unreal and data; design and how to give a new incident its choices: `docs/design/dev-events.md`.

- **Never compiled in Unreal.** New files: `ColonyHudDevEvents.cpp`, `SmokeTestDevEvents.cpp`. `uecheck.py` is clean.
- PC smoke `devevents` (new: a raid from the menu, clearing it, landers, a cluster, the page itself); changed files also bring
  hud, load and saves.
- Merge traps: `DrawDevSwitches` and `smoke_map.json` are also changed by p8gwn4 (fly mode): keep both rows. New commands go in the
  `Command` variant's end: `DevEventCommand` is last here, so whoever merges second moves theirs behind it in Commands.h,
  Replay.cpp and Save.cpp alike. `raidWorker` in Narrator.cpp reads the wish (favtxw also works in that file).
- favtxw (event sliders): this page shows "How often events come..." by itself once a settings page named "Difficulty" exists;
  the button back is `UColonyHudSubsystem::OpenDevEvents()`, added by whichever branch merges second.
