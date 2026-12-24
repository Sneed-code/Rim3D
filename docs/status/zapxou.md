# zapxou: wings and tails at rest (2026-12-24)

Branch `claude/project-thread-zapxou`, on `mks6fz-more` (df28672b). Design: `docs/design/wings-tails-rest.md`.

- Wings pack themselves away to sit, lie, ride or be carried, are pulled in tight through doors and beside people, and open smoothly.
- Every tail hangs down off the side of the seat, lies on the bed behind its owner, or curls round on the ground. One rule, no numbers per race or chair.
- sneed's second round: the wings' elbows no longer stand out as two stubs; the feathers slide up under each other instead of being squashed; a
  walker's tail hangs down and sways with the steps (`TailSway`), a thick one heavier and slower, and streams out at a run.
- Side sleepers' legs and arms rest on the bed.

Tested in the cloud: `RestPoseTests.cpp`, check_defs, uecheck, the full ctest (unit tests in the four CI shards). Still failing: `townplan_sound`,
`simrun_visit` and `StoryTests.cpp:479`, exactly as in the base commit df28672b's own online check; and the time limit at `TerrainRulesTests.cpp:327`,
2.03 s against 2.00 s on this cloud machine (terrain code untouched here; it passed online). Films: `wings-tails.mp4`, second round `wings-tails-2.mp4` (project files, `zapxou/`). Second round: rest and flight tests, check_defs, uecheck;
the full suite was not run again (only `RestPose` and `FlightPose` changed in the sim).
**Never compiled in Unreal, never seen in the game.**

On the PC: run the art step `sleep-poses` again (its script changed); smoke `rest`, plus `flight`, `gore`, `clothes` (torn wings, body tubes without
the tail), `riding`. Look at: a couch and a bench (is the read-off shape right?), a walking and a running kin's tail, a harpy taking off straight from a chair.
