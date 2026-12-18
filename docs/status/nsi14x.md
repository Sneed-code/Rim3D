# nsi14x: hide Blender console windows from art jobs (2026-12-17)

- Problem: Codex/Astra and Neon jobs start `blender.exe` themselves inside their own sandboxes, so our
  `CREATE_NO_WINDOW` never reaches Blender and every Blender run popped a black console window on sneed's PC.
- Fix (PC queue runner v11): while the runner is up, a background watcher hides any console window owned by a
  program in `hideConsoles` (default `["blender.exe"]`), four times a second. Blender keeps running; only the window
  is hidden. Blender's own app window is not a console and is never touched. `"hideConsoles": []` in the queue's
  settings.json turns it off.
- Goes live by itself: the installed runner self-updates from main when the build lane is idle.
- Blender 5.3.1 installs into the `Blender 5.3` folder, so no path changes are needed.

## Round 2 (runner v12): stop the windows being created at all

sneed: hiding after they appear still flashes and steals his typing. Diagnosis on the PC (2026-12-17 09:42 QLD):
- Main source: PR-test/update art steps. pythonw `update.py` -> pythonw `tools/makehuman/mh_creator.py` -> `blender.exe`
  (a console program). pythonw has no console, so each Blender run made a new visible console. #674 hid update.py's own
  children, but not the grandchildren its Python scripts start.
- Codex 0.178.0-alpha.5 (installed 12-16) sandboxed scripts: python run.py -> blender.exe also got new consoles.
- Fix: the runner writes `usercustomize.py` (text in `PCQ_USERCUSTOMIZE`) into its Python's user site-packages. Every new
  Python process of that user imports it; inside queue jobs (`PCQUEUE_JOB` set) or with `RIM3D_HIDE_CONSOLES=1`
  (run_astra.py sets it for Codex) every child starts with CREATE_NO_WINDOW, so Blender gets a hidden console. A
  foreign usercustomize.py is left alone and reported in problems.log.
- Briefs (`astra_backlog/briefs/_shared.md`, `codex_assets/_common.md`) tell Codex/Astra never to open windows.
- The v11 watcher stays as a safety net for anything else.

## Round 3 (runner v13): self-update no longer waits for an idle build lane

v12 merged but stayed off the PC for an hour: self-update only ran with the build lane idle, and 18 PR tests ran back
to back. Now the runner self-updates every 10 minutes whatever runs; the new runner adopts running jobs (build lane
and PR-test batches included) by pid, as switch.py already did. v12 was force-installed with switch.py on 12-17.
