# Tests that stand a PC in use (line version 9)

2026-12-24. Tools only: `tools/prline/backlog.py`, its tests, `docs/setup/pcqueue.md`. The PC installs it by itself between two PRs.

PR 727's third run failed with 12.8 to 14.5 GB of the PC's memory in use before each smoke (9.3 to 10.2 GB in PR 665's clean run).
The test game peaks at about 12.4 GB, so about 3.5 GB was left. About 4 GB of the difference matches the Linux machine Claude's
folder access keeps open on the PC (4 GB, up since that morning): likely, not proven. Packing crash reports for one Unreal warning froze the
game for about 6.6 min in all; `-nocrashreports` in 727 ends that.

Not done: a smaller memory budget for the test game. Texture pools are video memory, and what makes up the 12.4 GB isn't measured
yet; the line now logs the least free memory of every smoke, so it can be judged from numbers.

**Where 727's third run (12:15 to 14:44, 149 min) went:** compile about 13 min, art steps about 53, 28 smokes 82. Of a smoke's time 30 to 50 s is
starting and closing the game (about 18 min in all) and about 6.6 min of the run was freezes. Compile and art were the same work as in the run before:
a retest now keeps its copy, which should save about an hour each time. Not run on the PC yet.
