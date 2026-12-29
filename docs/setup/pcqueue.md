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
  are adopted, not restarted). An adopted job keeps its real result (ok, failed, paused): the new runner holds the
  process open to read its exit code (v24). `ended` means the code could not be read; look at the job's log.
- A PR that merges by GitHub auto-merge (no PC test) gets its game update from a side-lane job:
  `pcqueue.py add --name <tag>-after-merge --lane side --light -- python C:\Tools\PcQueue\prtest.py --queue
  C:\Dev\Rim3D\game\Saved\PcQueue --update-after-merge <PR>` (waits up to 4 h, then queues one game update).

- `"expires": "YYYY-MM-DD HH:MM:SS"`: a job not started by then is finished as `expired`.
- **Daily** (settings `daily`; switched off on the PC since 2026-12-18): at 21:30 it adds `warm-main` (dropped if not started by 22:30, stopped after 110 min, so it ends before bedtime): the warm copy is set to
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
  normal game update.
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

## PR tests: the PR test line (use this for every PR test)

One PR at a time, each in its own copy `C:\Dev\Rim3D-pr<N>` (sneed 2026-12-18). From any PC session, in any folder:

```
python C:\Dev\Rim3D-backlog\backlog.py add 650 melee gunrange
```

The smoke names are optional: those `tools/pcqueue/smoke_map.json` ties to the PR's changed files are always added. Quote a
smoke that has options: `"newgame -TimeoutSeconds 600"`. Adding a PR twice doesn't repeat it.

**Smoke map (trimmed 2026-12-19, sneed):** a rule only looks at the Unreal game code (`game/Source/Rim3D`), a few sim files with
no other in-game check (parkour, solids), the defs the scripted smokes use and a few `assets/*.json`. Sim code, sim unit tests,
docs, tools and sound or art files pick no smoke beyond `load`: CI's sim tests cover the sim. On the PC the globs ignore case
(`*Hit*` once matched `white`), so keep each one tied to a folder and a real file name. Never map to a play mode: `gunrange` only
with `-GunRangeScript`, `battle` only with `-BattleMinutes=3`, never `creator`, `showcase` or `duel`. A thread that wants an extra
smoke names it in `backlog.py add`. Then do nothing more:

1. The line fetches main, merges the PR into it, compiles, runs the branch's art steps, then the smokes.
   It doesn't wait for GitHub's checks to start; a check that fails ends the test like a failed smoke (sneed 2026-12-19).
2. On a pass it merges once GitHub's checks are green too, and goes on with the next PR. The newest merged copy stays as the art source
   for the next copy, then it is deleted.
3. On a fail it comments on the PR with the errors. Fix it and push: the new commit is retested by itself, in the PR's old
   place in line. A smoke that only ran out of time is tried again without a comment.
4. No part starts between 22:45 and 09:00, or while this queue runs a build-lane job.

A failed PR holds the line until its fix is merged (sneed 2026-12-18: no shuffling), so fix it at once. The line's code is
`tools/prline/`: change it there and raise `VERSION`; the PC installs it by itself between two PRs after the game update.
A number-tweak PR (only existing data files and docs changed) skips the copy, compile and smokes: the line merges it on
green checks and queues the update (`docs/setup/fastlane.md`).

**Game updates are batched** (sneed 2026-12-19): one when the line is empty; a docs/tools PR merged by the queue's light PR sweep waits for that one too. To update after every merge instead, set
`"updateAfterEachMerge": true` in `C:\Dev\Rim3D-backlog\settings.json`; it counts from the next look, no restart, no PR.
`"holdGameUpdate": true` there holds the game update back until it is taken out again; the last tested copy stays the art source meanwhile.

Results and logs: `C:\Dev\Rim3D-backlog\results` and `logs`; the line itself: `todo.json`; what merged or failed: `events.log`.

**A PC in use (line version 9, sneed 2026-12-24):** a test must stand normal programs being open.
- Before a smoke with under 14 GB free the line waits up to 4 min for OUR OWN leftovers (Unreal, compilers, Blender) to close. It
  never closes anything and never waits for sneed's programs.
- Each smoke's log line says how much memory was free before and at the least, and how long the game stood still.
- A smoke that FAILS and in which the game froze for 5 s or more (Unreal's "very large delta" after the first phase), or that
  left under 1.5 GB free, runs once more; the second result counts. The first log is kept as `<name>-first.log`, and the merge note says
  "ran twice". A fail without a freeze, and a crash, stay fails. No check got looser.
- After a fix, the smokes that failed last time run first.
- Otherwise `load` runs first, then the smokes no merged PR ever passed, then the proven ones.
- **A fix keeps the PR's copy.** The new commit is merged into the copy of the last test, so only changed code compiles and only art
  whose inputs changed is remade. A new copy is made as before when the files wouldn't come out exactly as in a new one, when an art
  step's outputs changed, or when an art step fails in the kept copy. (727, 12-24: compile 13 min and 32 art steps 53 min, the same each time.)

**A round never costs more than it must (line version 11, sneed 2026-12-25: "this has to stop").** 45 PC tests failed in the seven days
before it. One smoke in about 33 failed by a fault that comes and goes, and every retest ran all 38 smokes (100 min), so even a pack
without a mistake got through 1 time in 3.
- **A pass is kept.** A retest runs what failed, `load`, what never ran, and every smoke the fix can show in: those whose test includes
  the changed file's header (also through other headers) plus those `smoke_map.json` names. Anything else changed (the sim, data, art,
  tools, a header 40 or more files use, a file nobody claims), a new copy, or any art step that ran: every smoke runs again. What is kept
  stands in the merge note, and the next PR's first test runs its whole list on top of it.
- **A pass is written down at once**: the PC going off in the middle of a test costs one smoke.
- **The first fail is told at once** ("PC test, first fail"), while the test goes on; the last comment lists all. Start on the cause at the
  first, push ONE fix after the last.
- **A round goes to its end**, also when an old fail comes back or an art step failed (then until its fix is pushed).
- **"every time" or "sometimes"**: a failed smoke runs once more only to say which. It stays a fail. One that failed "sometimes" must pass
  3 times in a row after its fix.

**A trial counts for its PR (line version 15, sneed 2026-12-29: "at least two a day").** A pack is tried on the PC before its PR; until now
the PR then made the same art and ran the same smokes a second time. `backlog.py add <pr> [smokes] --tried <copy>` goes on in the trial's
copy as in one kept from a last test: it merges what the PR has on top, compiles, lets `update.py` look at every art step, and keeps a
trial's pass by the same rule as above. The trial's script writes `game\Saved\Warm\trial.json` there when it ends:
`{"sha": <the branch's commit>, "head": <HEAD of the copy>, "passes": {"flight": {"spec": "flight", "log": "<its log>"}}}`, only passes
that happened. A pass whose log is older than the last art step doesn't count. The copy isn't deleted after the merge: the next pack is
tried in it.

**Before a branch with new models goes in the line**, run `python tools\pack_files.py --ref origin/<branch>` on the PC: it names every
source file the branch's art steps need that isn't there. It only looks. The branch's own list is `assets/pc_files.txt` (bytes, place,
pack): add a line for every file that isn't in Git. The line runs the same look in the first minute of every test and gives the PR back
with the list of what is missing, before anything is built (what main lacks too is only noted in the log). Put the files there, then
`backlog.py add <PR number>` again.

**Self-healing and alerts (line version 8, 2026-12-19):**
- A worker that crashes is retried twice, 10 min apart; the third crash comments on the PR (wakes its thread) and a new
  commit, or `backlog.py add <N>` again, puts it back in line.
- Only PRs still to test hold back the batched game update; a failed PR waiting on its fix does not.
- The game update counts only an Unreal of `C:\Dev\Rim3D` itself as "open" (not a test copy's smoke). A failed update stays
  due and is tried again every 30 min.
- A PR that passed but waits on slow GitHub checks keeps its pass: it merges when they go green, with no retest.
- The scheduler writes a heartbeat (`sched.beat`) every loop; git calls time out. Every 15 min the PC queue runner starts
  `backlog.py watch` (hidden): it restarts a dead line or one silent for 15 min (only the scheduler; a running PR test
  goes on), then, 09:00-22:45, sends ONE alert if the line is dead, silent 30+ min, held 30+ min by a failed PR, or its
  game update failed, and one more when it recovers. The alert is a GitHub Actions run (`pc-line-alert.yml`) that comments on
  the pinned issue "PC line alerts" with an @-mention of sneed (the PC posts as sneed, and GitHub never notifies anyone of
  their own mention). No Claude is woken. State: `alert.json`, log: `watch.log`.
**Before you add a PR: `python3 tools/uecheck.py` must report 0 problems** (sneed 2026-12-17).

`pcqueue.py test` now only passes the PR on to this line. Don't write `prtest` job files by hand: they would run in the old
shared copy beside the line. The nightly check of main (`daily`) is switched off in the PC's `settings.json`.

### Memory while a PR compiles

The line starts as many compile jobs as fit in the free memory (at most 4), counting 5 GB a job and leaving 6.5 GB out (`JOB_GB`, `KEEP_GB` in
`backlog.py`, version 14). Save.cpp (9 GB) and Replay.cpp (6 GB) then fit side by side with more than 1 GB to spare. It counts once, when the
compile starts: programs opened later still take from what is left. The test game has no limit. An out of memory error (C1060, C1076, C3859) is
memory, not a code fault: run it again.

### No push while the PC tests

A push to a PR on test throws the test away (733 passed on 2026-12-26 and couldn't merge). From version 13 the line sets the commit status
`pc-test` to pending when a test starts, and takes it off at the verdict, or as soon as an art step fails (that fix shouldn't wait). `python3 tools/push_guard.py install`, once in a cloud clone,
makes git refuse a push to that branch meanwhile; after a fail it goes through again. It doesn't hold in a clone where nobody ran the
install, for `git push --no-verify`, for commits made on GitHub's site or through its API, or in the seconds before a starting test is told.

### A PR gets GitHub's machines first

Start full online runs of a branch without a PR only with `python3 tools/online_run.py start <branch>`: it refuses while an open PR has
checks to go, or while two such runs are going. Before opening or pushing a PR for the line: `python3 tools/online_run.py clear`.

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
the job carries on; reopen RC (or use folder access) and read `done\<id>.json`. PR tests use the PR test line (above), not a
clone of your own; other jobs chain steps with `--shell` and `&&`.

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
