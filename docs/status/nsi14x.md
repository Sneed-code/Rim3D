# nsi14x: hide Blender console windows from art jobs (2026-12-17)

- Problem: Codex/Astra and Neon jobs start `blender.exe` themselves inside their own sandboxes, so our
  `CREATE_NO_WINDOW` never reaches Blender and every Blender run popped a black console window on sneed's PC.
- Fix (PC queue runner v11): while the runner is up, a background watcher hides any console window owned by a
  program in `hideConsoles` (default `["blender.exe"]`), four times a second. Blender keeps running; only the window
  is hidden. Blender's own app window is not a console and is never touched. `"hideConsoles": []` in the queue's
  settings.json turns it off.
- Goes live by itself: the installed runner self-updates from main when the build lane is idle.
- Blender 5.3.1 installs into the `Blender 5.3` folder, so no path changes are needed.
