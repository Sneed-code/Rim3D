# Graves and death (branch claude/project-thread-nwsebb): work in progress, paused 2026-12-22

Sits on the idle-buildings branch (claude/project-thread-2v93nl, commit 08a90d6). No PR yet.

**Written:** digging, filling and reopening graves, named graves with a date, who a grave is for, funerals,
visiting graves, moods for the bereaved only, mass graves, pyres, carrying the dead by hand, saving and loading.
Code: `Burials.h/.cpp`, `BurialJobs.cpp`, hooks in `Facilities`, `PawnCarry`, `Social`, `Save`. Tests: `Tests/BurialTests.cpp`.

**Not checked:** no test has been run yet. The last build stopped on a shadowed name in `PawnCarry.cpp` (renamed since,
not rebuilt), so the library has never compiled in full.

**Design change from sneed, 2026-12-22 (do this first):** "this is going to be an issue with large numbers. enemy
deaths dont matter, or graves." Reading: burials, funerals and grief are only for your own people. Dead enemies make no
moods, messages, death records, burial jobs or graves by default, and cost almost nothing when hundreds die at once.
Their bodies go away cheaply (rot or clearing), never one job per body. Check mass graves and pyres against this (only
on the player's order, or drop them for enemies), and add a test with a few hundred enemy bodies that measures step cost.

**Next, in order**
1. Build everything, run the new cases (`Burials*`), fix. `Tests/JobTests.cpp:97`: Hauling now has 9 givers, not 8.
   Check the cremation case in `HuntingTests.cpp` and "only a downed person can be lifted" in `PawnCarryTests.cpp`.
2. Replace the temporary `facility` blocks on Grave (`Things/Batch17.json`) and Sarcophagus (`Things/GearRelics.json`)
   with the idle-buildings branch's own versions once it pushes them.
3. Unreal side: `JobType::GraveWork` uses the digging loop (`WorkToolSubsystem.cpp` WorkOf); "digging at" and "carrying"
   verbs (`OrdersSubsystem.cpp`); funeral guests stand and face the grave (`Sim.cpp` view facing, `PawnActor.cpp` as for
   kisses); the X prompt for dead people (`HandsOnSubsystem.cpp` near line 809). Then `tools/uecheck.py`.
4. Write `docs/design/burials.md` (the code points to it) and update `pawn-carry.md` and `crafting.md`.
5. Burial letters in their own file once claude/project-thread-eetunu is pushed.
6. Full tests and `check_defs.py`. Mass grave and pyre still use placeholder boxes and need real models.
