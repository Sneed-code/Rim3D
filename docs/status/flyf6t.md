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

## Sliding feet and pops: smoke `idle` (2026-12-26, for the last pack)

It never passed on main. What failed on the PC (733's first test), and what holds it in this pack:

| Fault on main | Cause | Held here by |
|---|---|---|
| A standing foot slides 24 cm (at a hook) | the blow's whole-body clip steps, faded in and out over held feet | `colony::FootPlant` (melee-feet.md): a foot that is down holds, then takes a real step |
| The head jumps 122 m/s^2 when hit | the react comes in at full strength over 0.12 s | the settle layer (body-motion.md) and a react at 45 to 100% |
| A planted foot slides 35 cm/s while walking | the clip's pace is not the body's | the stride rate from the clip's real distance per cycle. **It covers repeating strides only**, starts and stops keep the search's pace |
| The feet jump 220 to 230 m/s^2 at a walk-to-run change | not proven | open: read the smoke's IDLETRACE lines after its first run here |

None of it has run on the PC yet, so this says what should hold it, not that it does.

**The smoke itself was older than the rule** in one place: it kept judging the spot where a foot stood before a blow while the
blow stepped. Now, under a blow, each foot must stay put from the moment it is down until it is lifted, with the same 3 cm. No
limit was changed and no phase left out. The foot that is DRAWN is judged (`colony::FootSlide`, `ColonySim/FootSlide.h`, tests in
`FootPlantTests.cpp`): heel or ball within 1.5 cm of its standing height is on the ground, whatever the foot rule reports, so a
foot reported as lifted that slides along the ground fails. **Where it is more lenient than before, and why:**
- A foot in the air is not judged for sliding: a blow's clip steps on purpose. (The jump check still sees it.)
- The end of the foot that moves least counts: feet roll over the ball and turn on the heel.
- In a frame over 0.05 s a whole step can pass unseen, so there only a foot reported down is judged. The result counts such
  frames (`blowFootFramesTooLongToJudge`); many of them mean the run proves little.
Real steps of 0.24 to 0.9 m by the foot rule measure at most 1.3 cm by it, at 20 to 120 frames a second.
`PawnAnimInstance.cpp` also had `FootPlant.h` included for the editor only; a packaged game would not have built.

Smoke for this part: `idle`, in one PC run with a run on main at the same frame rate (the pop measure grows with it).
