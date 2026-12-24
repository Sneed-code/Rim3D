# zapxou: wings and tails at rest (2026-12-24)

Branch `claude/project-thread-zapxou`, on `mks6fz-more` (df28672b). Design: `docs/design/wings-tails-rest.md`.

- Wings pack themselves away to sit, lie, ride or be carried, are pulled in tight through doors and beside people, and open smoothly.
- Every tail hangs down off the side of the seat, lies on the bed behind its owner, or curls round on the ground. One rule, no numbers per race or chair.
- Side sleepers' legs and arms rest on the bed.

Tested in the cloud: `RestPoseTests.cpp`, check_defs, uecheck, the full ctest (unit tests in the four CI shards). Still failing: `townplan_sound`,
`simrun_visit` and `StoryTests.cpp:479`, exactly as in the base commit df28672b's own online check; and the time limit at `TerrainRulesTests.cpp:327`,
2.03 s against 2.00 s on this cloud machine (terrain code untouched here; it passed online). Film: `wings-tails.mp4` (project files, `zapxou/`).
**Never compiled in Unreal, never seen in the game.**

On the PC: run the art step `sleep-poses` again (its script changed); smoke `rest`, plus `flight`, `gore`, `clothes` (torn wings, body tubes without
the tail), `riding`. Look at: a couch and a bench (is the read-off shape right?), a harpy taking off straight from a chair.
