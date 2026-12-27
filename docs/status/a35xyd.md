# a35xyd: your own mounts, and everybody rides for long ways (12-27)

On `mks6fz-wilds` (3ed6b48d9). No PR: for the last pack. Design: docs/design/mount-calls.md, docs/design/riding.md "Long ways".

- Second part (after the first was merged into wilds): any tame animal that can be ridden and any motorcycle, a Mounts tab, one wait of ten
  minutes for all of them after a death; colonists get a mount brought to them on a long way; guests, traders and raiders ride in; they
  get off to fight unless it is a mounted attack or an order; nobody is run over by accident.
- Never compiled in Unreal, never seen in the game. New Unreal file: ColonyHudMounts.cpp; changed: MountCallSubsystem, ColonyHudSubsystem
  (one more tab, last in `EHudTab`), ColonyHudStyle, SmokeTestRiding, SmokeTestHud.
- Saves: `riding` 2 to 3 (`Rider::stay`, `held`, `OwnRide`). `mountCalls` 1 and `aircraft` 6 changed in place: no game was ever saved with them.
- The Mounts tab has no picture of its own yet: it uses the Animals one.
- Smokes: `riding hud`.

Look at on the PC: the horse's gait and feet as it comes and brakes; the motorcycle upright and its engine heard with nobody on it; whether
it ever appears in view; the bottom bar with one more tab; guests getting off and their horses waiting; a raid getting off to fight.

For later: MountTall and DismountTall (new mocap for the tall animals, in the project files under Mocap/clean) are not used yet. A seat over
1.9 m is now climbed hand over hand with the wall-climbing clip and then swung over; compare the two in Unreal and run tools/clipping/check.py first.
