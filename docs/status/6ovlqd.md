# 6ovlqd: building orders and old clothes smoke tests pass again (2026-12-18)

Both smoke tests failed on main for every PR test in the PC queue.

- **orders**: since the wall tool's "Add ceiling" tick (2026-12-10, on by default), every wall drag also sends two
  AutoCeilingTool commands, so the 6-wall line sent 8. The test now turns the tick off for the line (new
  `UOrdersSubsystem::SetAddCeiling`) and back on after. The game is unchanged.
- **clothes**: since 2026-12-04 (`Pawns.RandomPeople` on by default) every sim-made person is drawn as the creator's random
  MakeHuman person, so the test's MetaHuman pawns had no Kellan top/trousers or skin layers ("0 skin layers, top 0
  trousers 0", thousands of problems). The test turns `Pawns.RandomPeople` off for its run and back on after its last phase.
  The game is unchanged.
- `tools/pcqueue/smoke_map.json`: the same change as PR #664 (creator files run `newgame -TimeoutSeconds 480`, not the
  4-hour interactive creator scene that always timed out), so this PR's own clothes-file change doesn't trip it.
