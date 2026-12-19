# PC job queue can't get stuck any more: runner version 3 (2026-12-15)

sneed, 2026-12-15, after one job (Astra hair, `update.py --no-pull` compile starved of RAM, 15 h timeout) held the PC
queue for 9.5 hours with 21 jobs waiting: "no more stuck ones". Tools only, no sim change.

- `tools/pcqueue/pcqueue.py` (runner version 3): stall watchdog over the whole process tree (CPU, I/O, log; 25 min
  build lane, 60 min side lane), RAM-starvation kill (under 1.5 GB for 15 min), one delayed retry that doesn't hold
  the lane, timeouts capped per lane (240 / 360 min), `reason` + `problems.log` + `status` section, leftover process
  kill, hung-runner takeover with job adoption by pid, self-update from origin/main when idle (selftest first),
  `selftest` command. Windows process data via ctypes (Toolhelp, GetProcessTimes, GetProcessIoCounters,
  GlobalMemoryStatusEx); /proc on Linux for the tests.
- `tools/pcqueue/switch.py`: switch the live runner now, mid-job (selftest, adopt running jobs, install, restart).
- `tools/pcqueue/prtest.py`: `--update-after-merge <PR>`; the merge wait prints a line every 2 min.
- The PC was still on the first runner (#599): #645's runner switch had never run. This PR's switch replaces it.
- Detail: `docs/setup/pcqueue.md` "Self-healing". Tests: `tools/tests/test_pcqueue.py` (7 new, selftest included).
