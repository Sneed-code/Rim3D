# PC job queue (`tools/pcqueue`)

sneed, 2026-12-09: Remote Control (RC) sessions on the PC can drop (all four did at once that morning) and a thread
then sits idle, or wakes repeatedly to check on a job, which wastes sneed's usage. So **PC jobs go through a queue**:
a thread drops a job in a folder, and one background runner on the PC, started by Windows, not by Claude, runs the jobs
one at a time at low priority. A dropped RC session no longer stops anything, the next job starts by itself, and the
result waits in a file.

## Where things are

- Runner: `C:\Tools\PcQueue\pcqueue.py` (a copy, so pulls and branch switches in `C:\Dev\Rim3D` never touch it), started
  hidden by the **Rim3D-PcQueue** scheduled task at logon and every 30 minutes (a second copy sees the first and exits).
  Install or update: `powershell -ExecutionPolicy Bypass -File C:\Dev\Rim3D\tools\pcqueue\install.ps1`; remove:
  `uninstall.ps1`. No admin.
- Queue folder: `C:\Dev\Rim3D\game\Saved\PcQueue` (not in Git; inside a folder every thread already has access to):
  `pending\`, `running\`, `done\` (one JSON result per job), `logs\` (full output), `cancel\`, `runner.json` (heartbeat,
  rewritten every 30 s), `runner.log`, optional `settings.json`. Results and logs are kept 14 days.

## What the runner does

- Takes the oldest pending job. A **heavy** job (the default) first waits while `game\Saved\ArtSteps\update.lock` is held
  by a live process or `UnrealEditor-Cmd`, `UnrealBuildTool` or Blender is running (another thread's job outside the
  queue, or an update). `--light` skips that.
- **Quiet hours** 23:30 to 10:00 (PC local time: bedtime and PC hours): no new job starts; a running one finishes.
  `--anytime` ignores this.
- Runs the command below normal priority with no window (the build governor still limits cores), output to
  `logs\<id>.log`, stops it after `timeoutMin` (default 240).
- Writes `done\<id>.json`: `status` (`ok`, `failed`, `timeout`, `cancelled`, `interrupted`), `exitCode`, `started`,
  `finished`, `logTail` (last 60 lines), `log`.
- If the PC restarts mid-job, the job is queued again once, then marked `interrupted`.

## Using it from a thread

Queue the job, then **wait in the script**, never by scheduling check-ins or waking yourself on a timer.

From an RC session on the PC (PowerShell; `pcq` = `python C:\Tools\PcQueue\pcqueue.py`):

```
python C:\Tools\PcQueue\pcqueue.py add --name update-after-597 --cwd C:\Dev\Rim3D --thread "<thread title>" -- python tools\update.py
python C:\Tools\PcQueue\pcqueue.py wait <id>        blocks up to 9 min, then says "still ..." (exit 3): call it again
python C:\Tools\PcQueue\pcqueue.py status
python C:\Tools\PcQueue\pcqueue.py show <id>        result + log tail
python C:\Tools\PcQueue\pcqueue.py cancel <id>
```

Tell the RC session: "queue it, then keep calling `wait` until it ends, then report the result". If the RC session drops,
the job carries on; reopen RC (or use folder access) and read `done\<id>.json`. A test in a clone is just another job:
`--cwd C:\Dev\Rim3D-<thread>` with the smoke or build command; chain steps with `--shell` and `&&`.

With folder access only (no RC; the `device_bash` shell, where the queue folder is under `$HOME/mnt/Rim3D/game/Saved/PcQueue`):
write the job as JSON, `<id>.tmp` first, then rename it to `<id>.json` in `pending/`:

```json
{"id": "20261209-1300-update", "name": "update", "cwd": "C:\\Dev\\Rim3D", "cmd": ["python", "tools\\update.py"],
 "thread": "who queued it", "timeoutMin": 240, "heavy": true, "anytime": false}
```

`cmd` is a list (run directly) or one string (run by `cmd.exe`). Paths are Windows paths: the runner runs on Windows.
The task's 30-minute trigger starts the runner if it ever isn't running; `add` from the PC starts it at once.
Read the result in `done/<id>.json` and the log in `logs/<id>.log`.

## Rules

- One job at a time; never start Unreal or Blender work outside the queue while queued work waits.
- The after-merge game update (`python tools\update.py` in `C:\Dev\Rim3D`) goes through the queue like any other job.
- Never delete `runner.lock` or `update.lock` by hand; the runner and `update.py` clear stale ones themselves.
- `settings.json` in the queue folder can change `quietStart`, `quietEnd`, `lockFiles`, `busyProcesses`, `keepDays`.
