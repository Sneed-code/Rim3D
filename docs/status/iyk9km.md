PR test line fixes (2026-12-19, thread "Fix the line's silent stalls and add an alert"; review: line-review-blhq2):
line version 8 (`tools/prline/backlog.py`) and runner 23 (`tools/pcqueue`). Crashed PRs are retried 10 min apart and the
third crash comments on the PR and can be requeued; failed PRs no longer hold back the game update; the update checks
only for Unreal open in `C:\Dev\Rim3D` and is retried every 30 min; a pass is kept while GitHub's checks are slow;
heartbeat + 15-minute `backlog.py watch` restarts a dead or silent line; git calls time out; one GitHub alert per problem
(issue "PC line alerts", @-mentions sneed through `.github/workflows/pc-line-alert.yml`) and one on recovery. Not done
(sneed): no busy-PC retry change. Installs itself between PRs; never interrupts a running PR test.
