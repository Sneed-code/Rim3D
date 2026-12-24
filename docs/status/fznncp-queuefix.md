# PC job queue: a taken-over job keeps its result (24 Dec)

- The game update after PR 727 worked, but the queue runner updated itself while it ran. The new runner could not read
  the exit code of a job it had not started, wrote "ended", and the PR line noted a failed update.
- Runner v24 holds the taken-over process open and reads its exit code, so it reports ok, failed or paused. The runner's
  selftest checks this on the PC before the new version is installed.
- Tests: `tools/tests/test_pcqueue.py` (`test_adopted_job_keeps_its_exit_code`). No game code changed.
