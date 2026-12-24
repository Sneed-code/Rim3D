# Raids have a commander (2026-12-22, done in the cloud, no PR yet)

Branch `claude/project-thread-ymm3x2`, on top of `claude/project-thread-1xmd9u` (which is on `ce4ogk`). No PR and no PC test until the
coordinator says the PC line is clear; it lands after 1xmd9u.

- Raids of 14 or more split into groups under a commander: some wait in reserve, help goes where a group is losing, a beaten raid
  pulls out. Six styles (Hammer, Pincer, Hook, Probe, Feint, Grind), picked by faction and chance. How it works: `docs/design/commander.md`.
- The player's armies can use it: "Commander: attack", "Commander: defend", "No commander" in the squad panel. **Unreal side not compiled yet.**
- Riders, vehicles and drones have two hooks, `setUnitSorter` and `setOrderHook`; nothing uses them yet.
- Speed, 200 a side: average step 4.5 -> 5.4 ms with two commanders, 5.4 -> 6.1 for one ordered army (a step has 33). All numbers: end of
  `docs/design/big-battles.md`.
- Fixed on the way, all in main too: saves made mid-battle that refused to load; beaten raiders who stood at the map edge for ever.
- "Stuck" fighters were mostly a counting mistake; runaways now drop their shot and run.

**Tests:** on the final code all 2,191 unit tests, the 42 other ctest checks, `check_defs.py` and `uecheck.py` pass.
**When the line clears:** merge main after 1xmd9u is in, run the cloud tests, compile on the PC, open the PR.
**Open:** the Pincer style does no better than a plain raid at 100 a side.
