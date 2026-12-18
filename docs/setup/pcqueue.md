# PC job queue (`tools/pcqueue`)

sneed, 2026-12-09: Remote Control (RC) sessions on the PC can drop (all four did at once that morning) and a thread
then sits idle, or wakes repeatedly to check on a job, which wastes sneed's usage. So **PC jobs go through a queue**:
a thread drops a job in a folder, and one background runner on the PC, started by Windows, not by Claude, runs the jobs
one at a time at low priority. A dropped RC session no longer stops anything, the next job starts by itself, and the
result waits in a file.

## Where things are

- Runner: `C:\Tools\PcQueue\pcqueue.py` (a copy, so pulls and branch switches in `C:\Dev\Rim3D` never touch it), started
  hidden by the **Rim3D-PcQueue** scheduled task at logon and every 15 minutes (a second copy sees the first and exits).
  Install or update: `powershell -ExecutionPolicy Bypass -File C:\Dev\Rim3D\tools\pcqueue\install.ps1`; remove:
  `uninstall.ps1`. No admin.
- Queue folder: `C:\Dev\Rim3D\game\Saved\PcQueue` (not in Git; inside a folder every thread already has access to):
  `pending\`, `running\`, `done\` (one JSON result per job), `logs\` (full output), `cancel\`, `runner.json` (heartbeat,
  rewritten every 30 s), `runner.log`, optional `settings.json`. Results and logs are kept 14 days.

## What the runner does

- **Two lanes** (2026-12-15): the **build lane** runs one job at a time (builds, smokes, art steps, updates, Blender);
  the **side lane** runs up to `sideSlots` (default 3, runner v4) jobs beside it: jobs that mostly wait on the cloud
  (Neon via `agy`, Codex/Astra). The first side job always may start; each extra one only while the PC has
  `sideExtraRamGb` (default 6) GB of RAM free. Side jobs of one thread run one after another unless the later one
  says `"parallel": true` (`add --parallel`); the Astra backlog (`tools/astra_backlog/`) uses that. A job is
  side if it says `"lane": "side"` (`add --lane side`), or if its command and the script it runs name agy/codex/astra
  and nothing that builds or runs Unreal or Blender. A job never starts while an earlier job of the same thread (same
  tag in the id, like `7gbsjl`, or listed in `"after"`) is queued or running in the other lane, so a thread's Neon job
  still ends before its test.
- **Build lane order** (runner v5, 2026-12-16): PR tests (`test`, batched) first, then game updates and the nightly
  warm build, then other jobs oldest first; a plain job queued more than `staleHours` (18) ago goes behind the fresh
  ones. (On 2026-12-16 the day before's one-off clone tests, 1-2.5 h each, held the lane from 9 am and no PR merged.)
  Runner v6: PR tests are weighed once (a branch changing `tools/art_steps.json` or build rules is **heavy**);
  light ones batch together and run before heavy ones, so a small PR never waits behind hair or body art steps.
  A PR test still waits for a fresh earlier job of its own thread. Don't queue your own clone test: use `test`.
- **Merge watch** (runner v7): PR tests waiting with none running for 3 h of PC hours (quiet hours don't count) goes in
  `problems.log` and the status line. It never stops or touches a running job; a long batch that runs resets it.
- **No one-off PR tests** (v7): `add` refuses a job named like `<tag>-test2` or running `pc_test`/`*_test.ps1`/`test.ps1`
  (a thread's own clone and full build); use `test`. `--allow-oneoff` for a test that is not a PR test.
- **Heavy** PR tests (v7) also include branches changing an input of a Blender art step; with the art cache
  (`docs/setup/update.md`) a heavy step the game already ran is copied, not rerun.
- Takes the oldest pending job of each lane (build lane: in the order above). A **heavy** job (the default) first waits while `game\Saved\ArtSteps\update.lock` is held
  by a live process or `UnrealEditor-Cmd`, `UnrealBuildTool` or Blender is running (another thread's job outside the
  queue, or an update). `--light` skips that.
- **Quiet hours** 22:45 to 09:00 (PC local time; runner v18, was 23:30): no new job starts. `--anytime` ignores this.
- **Night pause** (runner v18, sneed 2026-12-18): from 22:45 a running job finishes the piece it is on and starts no
  new one. A piece is one compile, one art step (one model import), one smoke test; an Astra pass is a job of its own.
  The job exits 75, is marked `paused after part N` (status line, `waiting`) and goes back in the queue first in line;
  at 09:00 it resumes from part N+1 (`PcQueue\pieces\<id>.json` lists the parts done). A PR test resumes on the warm
  copy exactly as it left it (no reset, so the PR's imported art is kept) unless the branch got new commits or another
  job reset the copy meanwhile; then it starts over. update.py pauses between art steps and before the compile; its
  stamps make the rerun go on from the next step. Pauses never comment on PRs, wake threads or write `problems.log`;
  only real failures comment. **Off switch:** `"nightPause": false` in `PcQueue\settings.json` (jobs then run to their
  end; quiet hours still start at `quietStart`).
- **Startup repair** (runner v18): when the runner starts, a job killed mid-piece (PC shut down) is queued again and
  redoes only its unfinished piece; git `index.lock` files in the game folder, warm and merge copies are removed when
  no git process runs; `update.lock` files whose process is gone are removed, and if the game folder's was one (an
  update cut off), a game update is queued to rerun update.py from main.
- Runs the command below normal priority with no window (the build governor still limits cores), output to
  `logs\<id>.log`, stops it after `timeoutMin` (default 150 build lane, 240 side lane; **capped** at 240 build / 360
  side whatever the job asks; `prtestTimeoutMin` 240 per batch).
- Writes `done\<id>.json`: `status` (`ok`, `failed`, `timeout`, `cancelled`, `interrupted`), `exitCode`, `started`,
  `finished`, `logTail` (last 60 lines), `log`.
- If the PC restarts mid-job, the job is queued again once, then marked `interrupted`.

## Self-healing: no job can hold the queue (2026-12-15)

One job (an Astra hair run whose compile was starved of RAM) held the build lane for 9.5 hours with 21 jobs waiting.
Runner version 3 makes that impossible:

- **Stall watchdog**: every minute it measures the job's whole process tree (CPU time and disk/network I/O of every
  process, through Windows APIs) and its log. A job is making progress when its log grows or its processes use about
  1 s of CPU or 256 KB of I/O a minute (side lane: 0.2 s / 16 KB). **No progress for 25 min (side lane 60 min) ->
  killed as `stalled`.** Long waits inside a job are fine as long as it prints a line now and then (every 10 min is
  plenty): a waiting job that prints nothing for 25 minutes looks stuck. A job may set `"stallMin"` (at most 120).
- **RAM starvation**: under 1.5 GB of RAM available on the PC for 15 minutes while a build-lane job runs -> killed
  as `ram-starved` (a compile paging to disk crawls for hours).
- **One retry**: a `stalled` or `ram-starved` job goes back in the queue under its id, 15 minutes later, without
  holding up the jobs behind it (a RAM-starved one also waits for 8 GB free, at most an hour). If it gets stuck again
  it is finished for good. `"noRetry": true` turns the retry off.
- **Why it failed**: `done\<id>.json` gets `reason` in plain words (and `problems` for earlier attempts); `wait`/`show`
  print it as `WHY:`; the job log ends with `== watchdog: ...`; `problems.log` has one line per kill, retry, leftover and
  hour-long block, and `pcqueue.py status` lists the last 24 hours. **Threads: read `reason` and fix the job, don't
  just queue it again.**
- **Leftovers**: editors, compilers, Blender and the game that a finished job left running are killed (they would
  block the next job as "busy").
- **Hung runner**: a runner whose heartbeat is 15 minutes old is replaced by the next task start; its jobs are watched
  to their end (their pid is in `running\<id>.json`), never started twice.
- **Self-update**: the installed runner (`C:\Tools\PcQueue`) checks `origin/main` every 30 minutes while idle; when
  main's runner files differ (and are not an older `RUNNER_VERSION`) it runs main's **selftest** first, installs them
  (old ones kept as `*.prev`) and restarts. So a merged runner change goes live by itself; no install paste.
- `python C:\Tools\PcQueue\pcqueue.py selftest` checks all of this on the PC in a temp queue (about 30 s).
  `tools/pcqueue/switch.py [--ref origin/<branch>]` switches the runner now, even mid-job (selftest first; running jobs
  are adopted, not restarted).
- A PR that merges by GitHub auto-merge (no PC test) gets its game update from a side-lane job:
  `pcqueue.py add --name <tag>-after-merge --lane side --light -- python C:\Tools\PcQueue\prtest.py --queue
  C:\Dev\Rim3D\game\Saved\PcQueue --update-after-merge <PR>` (waits up to 4 h, then queues one game update).

- `"expires": "YYYY-MM-DD HH:MM:SS"`: a job not started by then is finished as `expired`.
- **Daily** (settings `daily`): at 21:30 it adds `warm-main` (dropped if not started by 22:30, stopped after 110 min, so it ends before bedtime): the warm copy is set to
  the game folder, built, and the full smoke set (`smoke_map.json` `full`) runs, so the next morning's PR tests start
  from a warm build and main's broken smokes show up in `done/`.
- `restart` (written by `install.ps1`): the runner stops once nothing runs, and the task starts the new copy.

## Speed-ups (runner v8, sneed 2026-12-16)

- **Art never holds the build lane** (`artSideLane`): a job whose script names agy/codex/astra or Blender, and doesn't
  run Unreal or a build directly, always runs in the side lane, even with `"lane": "build"`. An art job that ends
  with `python tools\update.py` is fine there: run from a side job, update.py waits (printing a line every 5 min into
  the job's log) until no build-lane job runs, then holds `update.lock`, which keeps the build lane waiting until the
  update ends. An art job that must run Unreal itself should hand that part to update.py (an art step) instead.
  The side lane's own processes (an Astra job's Blender) no longer count as "busy" for the build lane.
- **Light PRs skip the PC test** (`lightPrSkipTest`, default on; **set `"lightPrSkipTest": false` in
  `PcQueue\settings.json` to switch it off**): a PR test whose PR changes only `lightSkipGlobs` (any `*.md`,
  `docs/**`, `tools/pcqueue/**`, the queue's tests) passes at once (`"skipped": "light"`); with `--merge` the usual
  merge job merges it on green GitHub checks (docs-only PRs run no checks: merged after 10 min with none), then the
  normal game update. Threads keep queuing `pcqueue.py test ... --merge` as before.
- **Light PR sweep** (`autoSweepLight`, runner v10, sneed 2026-12-17): every `sweepEveryMin` (30) outside quiet hours
  the runner lists the open PRs on GitHub; a non-draft PR of this repo that changes only `lightSkipGlobs` and has no
  job yet gets the same side-lane merge job (green checks -> merge -> one game update), with no thread needed. Each
  head commit is looked at once (`PcQueue\sweep.json`); a red PR stays open. Off: `"autoSweepLight": false`.
- **Merge jobs read their own record** (fixed 2026-12-17): before v10 every `--merge` job looked for the PR test's
  record in `running\` and, for a light PR (finished at once), failed with "no PR number or commit"; that is how #673
  sat unmerged. Now it reads `PCQUEUE_JOB` first.
- **Blender outputs in the warm copy** (fixed 2026-12-17): the warm copy also mirrors the `makes`/`cacheDirs` of every
  Blender art step (e.g. `game\Saved\Grooms`) from the game folder, so `hair-grooms` no longer fails PR tests with
  "no Hair_S_*.abc" when the copied stamps call hair-grow done.
- **Main checked when the build lane is idle** (`idleMainBuild`): every 10 min with nothing queued for the build lane,
  if GitHub's main moved since its last check, a `warm-main` job builds that commit in the warm copy, runs its art steps
  and the full smoke set (as well as the 21:30 nightly). Results go in `PcQueue\main-health.json` (`last`,
  `lastGood`). A failure is written to `problems.log` ("MAIN FAILS") and **bisected** over the merges since the last
  good main (one `main-bisect` job at a time, halfway each time) until `problems.log` says "main broke at <commit>:
  <PR>". **update.py refuses** (exit 3, game left as it is) while the newest main contains the failing commit; when a
  newer main passes, a game update is queued by itself. `RIM3D_ALLOW_BAD_MAIN=1` overrides the refusal.
- **Bigger batches when busy**: off since 2026-12-17 (sneed): `batchCap` (4) caps every batch; `batchMaxBusy` and `batchBusyAt` only matter once the cap is raised;
  else `batchMax` (4). Batches are one weight: light first, then heavy (art steps, build rules, and now hair, bodies,
  MetaHuman, `tools/makehuman`, editor commandlets).
- **Self-update** no longer waits for the side lane to be empty (with Astra jobs it never was): only the build lane
  must be idle; side jobs keep running and the new runner adopts them.

## PR tests: the shared warm copy (use this for every PR test)

One copy, **`C:\Dev\Rim3D-warm`**, stays built. Don't make your own clone for a PR test any more:

```
python C:\Tools\PcQueue\pcqueue.py test --branch claude/project-thread-abc123 --pr 650 --smokes melee,gunrange --merge --thread "<title>"
```

(`--smokes` with arguments: separate with `;`, e.g. `"gunrange -GunRangeOnly=bows;melee"`; `--require <file>...`: files
that must exist on the PC before it merges, e.g. Neon models; `--solo`: never batch; `--no-art`; job field
`"mapSmokes": false` runs only the smokes listed. A job still running when the runner is replaced is watched to its
end if its running JSON has `"adoptPid"`.) With folder access
only, write the job JSON yourself: `{"id": "...", "name": "abc123-test", "kind": "prtest", "cmd": ["prtest"],
"branch": "...", "pr": 650, "smokes": ["melee"], "merge": true, "tag": "abc123", "thread": "..."}`.

**Retrying a fixed PR keeps its place in line (sneed 2026-12-18, runner v19).** Jobs run in id order, and an id starts
with the time it was queued, so a retry under a new time waits behind everything queued since. After you fix a failed
PR test, queue the **first** retry with the failed job's id:

```
python C:\Tools\PcQueue\pcqueue.py test --branch claude/project-thread-abc123 --pr 650 --merge --retry-of 20261216-210506-abc123-test
```

It is queued as `20261216-210506-abc123-test-retry`, under the old time, so it runs next in its lane. A retry of a
retry (an id ending `-retry`) gets the time now and goes to the back, so a PR that keeps failing can't hold the
front. Writing the JSON yourself: use the same id (old stamp + `-retry`) and add `"retryOf": "<old id>"`.

**One PR at a time (runner v16, sneed 2026-12-17).** No batches, no compile gate, no "runs alone to find whose"
reruns: each PR test is one PR, start to finish, and its result is that PR's own. What `tools/pcqueue/prtest.py` does:

1. **Red CI, no PC time**: a PR whose GitHub checks on its newest commit already failed is finished as `ci-red`
   (CI runs `tools/uecheck.py`, so a shadowed name or missing sim include is caught there, before any PC time).
   A green CI can be stale (it ran before main's newest code or checks: #649's did, then failed C4458 on the PC), so
   **`tools/uecheck.py` runs again on the merged copy right before the compile** (runner v19, seconds): any finding
   fails the test with the lines in `errors` and no compile. If its parser can't be installed it is skipped, never
   blocking.
2. **Exact copy, no leftovers**: `merge --abort`, `reset --hard`, `clean -ffd` (every untracked non-ignored file);
   `game\Content`, `assets\raw` and the third-party plugins are mirrored from the game folder with `robocopy /MIR /XJ`
   (never through a junction; the warm copy refuses to run if any of those is a junction, and it is never deleted);
   the art-step stamps are copied (so main's art is never redone); then it checks out **the game folder's own commit**
   and merges the PR. A conflict fails the test ("merge main into it").
3. **Build only when code differs** from what the warm copy was last built from (`game\Saved\Warm\state.json`).
   Changed build rules clean the project's build folders first; a failed incremental build is retried once from clean.
4. **Art steps** of the branch (`update.py --no-pull --no-build`; with main's stamps only what the branch changed runs).
   A step that can't run because a tool is missing (Blender not found) is a failed art step, never a silent skip.
5. **Smokes**: those asked for plus those `tools/pcqueue/smoke_map.json` ties to the PR's changed files.
6. **Merge, in the same job** (`--merge`): wait for GitHub's checks (up to 45 min, `"warm": {"mergeWaitMin": 45}`),
   merge into main from `C:\Dev\Rim3D-merge`, then **check that GitHub shows the PR merged**, then queue one game
   update, which runs before the next PR test (runner v17), so that test starts from main's finished art. The test is
   `ok` only once the PR is merged. Anything else (red checks, conflict, push refused, checks too
   slow, GitHub not showing it merged) finishes the test as `failed` with `PASSED BUT NOT MERGED: ...` in its note and
   in `problems.log`, and a comment on the PR. Nothing is retried by itself.

The idle-time main build (`idleMainBuild`) is off: it could hold the build lane for hours ahead of a PR test.

**Before you queue a PR test or open a game PR: `python3 tools/uecheck.py` must report 0 problems** (sneed
2026-12-17). CI runs it too and a red CI never reaches the PC (`ci-red`).

Results: `done\<id>.json` (`status` ok / failed / ci-red / expired, `note`, `smokes`, `errors` for a failed compile,
`buildLog`, `smokeLogs`); logs and smoke JSON in `results\`. A thread with special checks still can queue its own
script with `add`, but should test in the warm copy (`--cwd C:\Dev\Rim3D-warm`) only through `test`.

## Build speed settings (all copies)

- **Shared DDC and shaders**: Unreal 5.8 keeps its derived data in the per-user Zen store
  (`%LOCALAPPDATA%\UnrealEngine\Common\Zen\Data`), shared by every copy already; nothing to set.
- **RAM cap**: `update.py`, `smoke.ps1` and `prtest.py` give the compiler one job per 6 GB of free RAM (cl.exe hit 8-9 GB
  each and three at once crashed the PC, 2026-12-15). `Rim3D.Build.cs` uses 192 KB unity files (was 384 KB).
- **Live Coding off** (`game/Config/DefaultEditorPerProjectUserSettings.ini`): it blocks headless builds.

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
the job carries on; reopen RC (or use folder access) and read `done\<id>.json`. PR tests use `test` (above), not a clone of
your own; other jobs chain steps with `--shell` and `&&`.

With folder access only (no RC; the `device_bash` shell, where the queue folder is under `$HOME/mnt/Rim3D/game/Saved/PcQueue`):
write the job as JSON, `<id>.tmp` first, then rename it to `<id>.json` in `pending/`:

```json
{"id": "20261209-1300-update", "name": "update", "cwd": "C:\\Dev\\Rim3D", "cmd": ["python", "tools\\update.py"],
 "thread": "who queued it", "timeoutMin": 240, "heavy": true, "anytime": false}
```

`cmd` is a list (run directly) or one string (run by `cmd.exe`). Paths are Windows paths: the runner runs on Windows.
The task's 15-minute trigger starts the runner if it ever isn't running; `add` from the PC starts it at once.
Read the result in `done/<id>.json` and the log in `logs/<id>.log`.

## Rules

- One build job at a time; never start Unreal or Blender work outside the queue while queued work waits.
- The after-merge game update (`python tools\update.py` in `C:\Dev\Rim3D`) goes through the queue like any other job.
- Never delete `runner.lock` or `update.lock` by hand; the runner and `update.py` clear stale ones themselves.
- `settings.json` in the queue folder can change `quietStart`, `quietEnd`, `sideSlots`, `sideExtraRamGb`, `lockFiles`, `busyProcesses`, `keepDays`.
