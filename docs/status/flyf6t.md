# Carried people lie flush again (2026-12-26)

The smoke `carry` had failed on main since the "people look alive" layer (PR 730): the carried body sat 4 to 5.3 cm off
the back (limit 4.5) and one of its legs went up to 2.9 cm into the carrier's upper arm. No limit was changed. Three
general rules, for every size, build, race and pack (design: `docs/design/pawn-carry.md`, `body-life.md`):

- **The carrier's back holds still.** This is most likely what had changed (worked out in the cloud, no PC run yet): the two people of the smoke are the same as on 12-18, when it
  passed, but the new layer rounded the carrier's back by 7 degrees under the load, and its breath and the chest's share of
  the look moved it after the fit. All three now stay out of it while somebody is on it (`BodyLifePose::braced`).
- **Backs curl to each other.** A limp back was laid on as a stiff board, so on some pairs of bodies the shoulder blades held
  the small of the back off. `colony::carrypose::fitBacks` now also curls it (at most 15 degrees) and slides it up to 4 cm.
- **Elbows give way.** An elbow of the carrier that swings into a hanging leg turns aside at the shoulder by just enough
  (`armAside`, `FMakeHumanArmsAsideNode`).

Parts: sim plugin (`CarryPose.h/.cpp`, `BodyLife`, tests in `CarryPoseTests.cpp` and `LivelyTests.cpp`) and Unreal
(`BodyCarrySubsystem`, `MakeHumanAnimInstance`, `PawnLifeNode`). No data, no art steps, no PC files.

Measured in the cloud on the real MakeHuman bodies, 36 pairs of six builds: mean gap 1.3 cm, worst 3.5 (old rule 2.3 and
4.1); arms and legs at least 2.2 cm apart where they had met by 4.7. **Never compiled in Unreal, not seen in the game.**
Smokes to add by hand: `carry`
Its log line "BodyCarry fit" names tilt, curl and slide.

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
