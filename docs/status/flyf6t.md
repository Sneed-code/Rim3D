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
