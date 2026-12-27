# Carried people lie flush again (2026-12-26)

The smoke `carry` had failed on main since the "people look alive" layer (PR 730): the carried body sat 4 to 5.3 cm off
the back (limit 4.5) and one of its legs went up to 2.9 cm into the carrier's upper arm. No limit was changed. Three
general rules, for every size, build, race and pack (design: `docs/design/pawn-carry.md`, `body-life.md`):

- **The carrier's back holds still.** This is most likely what had changed (worked out in the cloud, no PC run yet): the two people of the smoke are the same as on 12-18, when it
  passed, but the new layer rounded the carrier's back by 7 degrees under the load, and its breath and the chest's share of
  the look moved it after the fit. All three now stay out of it while somebody is on it (`BodyLifePose::braced`).
- **The fit goes on until the body lies right** (12-27, second round). `colony::carrypose::fitBacks` tips the body and slides
  it up to 4 cm as one piece, fit after fit, until another would hardly better it; no spot goes in deeper than 3 cm.
- **Elbows give way.** An elbow of the carrier that swings into a hanging leg turns aside at the shoulder by just enough
  (`armAside`, `FMakeHumanArmsAsideNode`).

Parts: sim plugin (`CarryPose.h/.cpp`, `BodyLife`, tests in `CarryPoseTests.cpp` and `LivelyTests.cpp`) and Unreal
(`BodyCarrySubsystem`, `MakeHumanAnimInstance`, `PawnLifeNode`). No data, no art steps, no PC files.

First PC runs (12-27, playtest ef398f8b, one failed and one passed): limbs clear, but in the failed run the backs were 4.5
to 6.4 cm apart while running, and 4.2 to 5.1 cm deep on the jump pack. From the log: the back's curl (first round) came out
1 to 3 cm off what was worked out, only three fits could move the body, and every later one still asked for 11 to 15
degrees; and the deepest spot was measured but not limited. Curl removed, fits go on, deepest limited. No test limit changed.

Measured in the cloud on the real MakeHuman bodies, 36 pairs of six builds, each averaged over five poses of the carrier:
without a pack mean gap 1.6 cm, worst pair 3.7 (a woman carrying a very big man; test limit 4.5), deepest 3.4 (limit 4.0); on
made-up tanks of three depths mean 2.2 to 2.8, worst 4.9 (limit 8), deepest 2.7. It lay right after at most 4 looks. **The second
round has not been compiled in Unreal or seen in the game.** Real runs drew about 1 cm more than the cloud, so the
worst pair has little room. Smokes to add by hand: `carry`

Third round (12-27): on the PC the second round passed without a pack in all three runs; with the jump pack one of three
failed: the heads touched (0.2 to 0.3 cm into each other, 0.8 to 1.3 apart in the passing runs), and one spot went 4.5 cm
deep in motion. The fit now keeps 3 cm between the heads and limits the deepest spot on a pack to 2 cm. This costs gap over
the pack: about 2 cm in the cloud, from 3.7 on the PC, limit 8. **The third round has not run on the PC.** Known and not changed: with
the jump pack the body lies tipped about 58 degrees over the pack's rounded top, not along its tanks.

Joining: `clearArmOfBody` (638) changes the arm solver, this node comes after it; 4b78f7 (carrying in the arms) also changes
`BodyCarrySubsystem.cpp`: keep both.
