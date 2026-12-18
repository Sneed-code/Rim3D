# PC queue night pause and startup repair (runner v18), 2026-12-18

- From 22:45 every queue job finishes the piece it is on (one compile, art step/model import or smoke test) and starts
  no new one; it is marked "paused after part N" and resumes at 09:00 from part N+1, first in line. PR tests keep the
  warm copy (and its imports) as they left it. Quiet hours now start at 22:45 (was 23:30).
- Startup repair: killed jobs redo only the unfinished piece; stale git index.lock and update.lock files are removed;
  a cut-off game update is queued again from main.
- Pauses never comment on PRs or wake threads. Off switch: `"nightPause": false` in `PcQueue\settings.json`.
- Checked 2026-12-18: the game update after PR 683 finished (ok at 23:57); the PC had not restarted, nothing to repair.
- Details: `docs/setup/pcqueue.md` (Night pause, Startup repair).
