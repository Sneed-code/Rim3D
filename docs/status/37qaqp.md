# Melee toward Elden Ring quality (2026-12-24)

Branch `claude/project-thread-37qaqp`: packed group `more` + PR 638 (Astra's combat) + that PR's held fixes + this.
Cloud only: reviewed on real bodies with the real sim (`docs/design/melee-film.md`); **not compiled in Unreal yet**.

- **Feet hold and step** under every attack, flinch and stagger instead of sliding or walking under a blow. Knees never
  fold back. New `ColonySim/FootPlant`, used by Unreal and by the films.
- **Room for the blow**: the blade lands on the body, no more fists inside it.
- **Spear**: a real string of three thrusts, strong, leaping and running attacks (it was one thrust, far too fast, and
  its follow-ups missed).
- **Two-hand overhead cut** goes through with the body behind it (it stopped in a high guard); the deep thrust is quicker
  to full stretch. Both cleaner of clipping than before on all seven body sizes.
- New tools: `build/duel`, `tools/melee/`.

Merge notes: `PawnAnimInstance.cpp` (HitLayer node) and `PawnActor.cpp` also changed by 638, 650 and tvvi9f.
Art: rerun step `melee-clips` on the PC (it remakes SpearStep, RisingCut, GuardChop).

**Only the PC can prove**: it compiles; blends and the settle layer over planted feet (smokes `melee duel fights hurt motion
handson`); on slopes and stairs; controls, lock-on camera, hit pauses, sound; the spear in both hands; many fighters'
frame rate.

Not done: bare fists still use the old swing.
Seen in the film and left: after a warhammer blow the man hit steps back up while the hammer is still low, so his shin
can touch its head; the third gladius blow still ends close, legs almost touching.
Held fire over a whole magazine (30 to 60 rounds since the real reloads) no longer climbs past 5 degrees: machine pistol and
LMG kick settles after the first shots.
