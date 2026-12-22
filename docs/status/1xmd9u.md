# Big battles run fast (2026-12-22, done in the cloud, no PR yet)

Branch `claude/project-thread-1xmd9u`, on top of `claude/project-thread-ce4ogk`. No PR and no PC test until the coordinator says
the PC line is clear. Sim only, nothing on the Unreal side changed.

- 200 a side, sent in by one order: average step 15.1 -> 8.4 ms, worst 99 -> 25 ms (a step has 33 ms at normal speed).
  All sizes, and how the fights turn out before and after: `docs/design/big-battles.md`.
- An army given one order no longer thinks all in the same step, and no longer stands still waiting for paths.
- Squads on an attack-move now suppress, flank and push. They win as before; at 100 a side they lose about five more people.
- Bench: `simrun --battle 200 [--commanded] --seeds 4`; ctest `simrun_big_battle` fails if an average step goes over 25 ms.

**Tests:** all pass on the final code: unit tests, the 42 other ctest checks (replays, saves, raids), `check_defs.py`. **When the line clears:** merge main (Fighters, Pathfinder, Commands and Bridge clash with PRs 650 and
647), run the cloud tests again, open the PR.
**Open:** about 5 of an ordered 100 still walk on the spot; far fighters think as often as near ones; no commander for raids.
