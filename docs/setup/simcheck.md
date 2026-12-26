# The compile check without Unreal

`python3 tools/simcheck/simcheck.py` (about 6 minutes on 4 cores; `--only A.cpp,B.cpp` takes seconds). GitHub runs it on every PR that changes the
game (job `unreal-side`).

Unreal only exists on the PC, so a line of Unreal-side code that names something the sim doesn't have used to be found there, after a pack's slot
had begun. This check compiles every file of `game/Source` with clang against the real sim headers. Unreal's own classes are stand-ins, and clang has
a lot to say about those: that part is thrown away. What it reports is sure:

- a member, function or type of the sim (`colony::`) that isn't there, or whose header isn't included;
- a macro, namespace, class or plain struct of our own that isn't there, or whose header isn't included.

It cannot see: a wrong use of Unreal's own classes, a missing engine header, link errors (uecheck and the lesson checks look for some of those). A
clean run is not a PC compile, and the gate's `compiled` rule still wants the PC's log.

"a stand-in is broken" means the check itself needs care: a new engine name collides with `ue.h`. `--all <file>` writes every message; add what is
missing to `ue.h`, or to `CHILDREN` (whose child a class is) and `MEMBERS` in the script.

First run, 2026-12-26: nothing on main (which compiles on the PC), and three real faults in the playtest pack: `ThingView::lineage`, `Thing::stuff`
and `RIM_FRAME_PART` without its header.
