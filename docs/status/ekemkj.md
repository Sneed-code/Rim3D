# Colony view frame rate (2026-12-25)

The colony view's low frame rate (62 ms a frame against 17 when controlling a pawn) had its cause in the bottom bar: it was a
Windows window of its own. Fixed for every panel, with the same picture. The interface's points are no longer copied once per
draw command, and a premade building's ghost is worked out when it moves instead of every frame. How and why:
`docs/design/frame-cost.md`.

New: a frame time readout by part (`Perf.FrameCost 1`; slow spells write themselves to the log) and the smoke `colonyview`.

**Not proven yet:** never compiled in Unreal, no frame rate measured on the PC. Proof: `colonyview`, then its last note
(before and after in one line). Also run `hud` and `orders_world`: panels and the mouse now use the game window's
coordinates. An offscreen run may not make the extra window, so its "old" numbers can look better than sneed's game did.

Based on `claude/project-thread-mks6fz-empire`. No sim file changed.

Gate: 1 no rule or number changed; 2 the smoke's setup run against the sim in the cloud (709 things from the workshop, pawn
controlled and let go); 3 judged against the pawn view of the same run, ghost by real seconds and counts; 5, 11, 12, 13 don't apply;
8 no art step; 9 `uecheck` clean, one engine header new here (`Components/LineBatchComponent.h`); 10 the ghost's lines are a
UPROPERTY; 18 rule added.
