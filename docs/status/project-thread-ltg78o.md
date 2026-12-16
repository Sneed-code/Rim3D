---
Branch: claude/project-thread-ltg78o (2026-12-16)
---
# PC queue v9: no more flashing git windows

On 2026-12-16 at 6:35pm sneed's PC flashed git console windows about 30 times in 10 seconds.
Cause: the runner and prtest.py run under pythonw (no console), so each git/cmd/robocopy they started
opened its own window, and with main not compiling (fixed in PR 672) every queued PR test failed in
10 s and the next one started at once.

- pcqueue.py: every child process now starts with CREATE_NO_WINDOW (prtest.py and switch.py import it).
- Build lane backoff: after 3 jobs in a row fail within 2 min, the build lane pauses 2 min, doubling to 30.
- RUNNER_VERSION 9.
