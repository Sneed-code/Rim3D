# The compile check without Unreal

`python3 tools/simcheck/simcheck.py` (about 7 minutes on 4 cores; `--only A.cpp,B.cpp` takes about 40 seconds and 10 a file). GitHub runs it on every PR that changes the
game (job `unreal-side`).

Unreal only exists on the PC, so a line of Unreal-side code that names something the sim doesn't have used to be found there, after a pack's slot
had begun. This check compiles every file of `game/Source` with clang against the real sim headers. Unreal's own classes are stand-ins, and clang has
a lot to say about those: that part is thrown away. What it reports is sure:

- a member, function or type of the sim (`colony::`) that isn't there, or whose header isn't included;
- a macro, namespace, class or member of our own that isn't there, or whose header isn't included;
- any other name that nobody declares: a helper that a change took out while one line still calls it, or a name of Unreal's that nobody here has used
  yet. If it exists in our Unreal, add it to `tools/simcheck/engine_names.txt`; if it doesn't, the line won't compile.
- a function or variable of the sim that the game can't link: it has no `COLONY_API`, nor has its class, and its body stands in a `.cpp` of the sim. Also
  when an inline function of a sim header makes the call. Put `COLONY_API` on it, or use something that has it. (`Things::count()` failed the
  playtest pack's PC build on 2026-12-27; clang warns of each use in a marked copy of the headers, so it is about the real type, not the name.)

It cannot see: a wrong use of Unreal's own classes, a missing engine header, other link errors, like a function of our own that is declared and has no
body (uecheck and the lesson checks look for some of those); a call inside an expression that a stand-in makes unreadable. A
clean run is not a PC compile, and the gate's `compiled` rule still wants the PC's log.

"a stand-in is broken" means the check itself needs care: a new engine name collides with `ue.h`. `--all <file>` writes every message; add what is
missing to `ue.h`, or to `CHILDREN` (whose child a class is) and `MEMBERS` in the script.

First run, 2026-12-26: nothing on main (which compiles on the PC), and three real faults in the playtest pack: `ThingView::lineage`, `Thing::stuff`
and `RIM_FRAME_PART` without its header.
In the later packs it found three more: `USimPawnSubsystem` unknown in `WeaponDrawSubsystem.h`, `ThingCategory::Corpse`, and `SpellAction`, a helper a change
had taken out while one line still called it (found by reading first; the check was made stricter that day so that it sees this kind too).
