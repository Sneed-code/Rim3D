# Hunched two-handed sword stance and swings (0xse71, 2026-12-27)

Small change on `mks6fz-people` fac9949a, handed over as a patch: project files `0xse71/shoulders/`. No new art, no data, no save change.

- What: `ShoulderHang.h/.cpp` (sim side, plain geometry, `ShoulderHangTests.cpp`), `FMakeHumanShoulderNode` in `MakeHumanAnimInstance`, one flag set in `HoldDraw.cpp`.
  Rule and numbers: `docs/design/weapon-hold.md` "Shoulders hang".
- Measured in the cloud with this very C++ over 67 recordings on a slight, a middling and a huge body: the longsword's stance from 18 and 29 degrees up to 8 and 10,
  its swings from up to 50 over what the rule allows to 5 over; only where an arm is stretched out full does more stay (19 for a moment in Slash2 and
  the axe combo, 30 in the axe's running jump), since the hand would leave the grip otherwise; the hands don't move; no new jerk (the hardest move of any elbow or shoulder grew from 217 to 248 m/s2).
- NOT compiled in Unreal and not seen in the game. The full sim build and its other tests weren't run here either, only this rule's own tests with warnings as errors.
- PC: compile; then look at somebody standing with a longsword from the front, `Pawns.ShouldersHang 0` and `1` (smoke `finishers` saves `finisher_longsword`).
- Pack gate: 3 no timing, 9 new includes only of our own header, 10 no assets, 11 the chest's up is taken in the bone's own space at rest, 12 no physics.
