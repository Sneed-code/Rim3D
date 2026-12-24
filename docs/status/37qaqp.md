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

Second pass, every weapon and fists looked through frame by frame:
- **Bare fists** fight on planted feet too: jab, cross, hook, a strong hook (moveset "Fists").
- **One spacing rule for every blow**, runs and jumps included; the attacker doesn't walk a weapon still held low into the
  other's legs, and a staggered body reels clear of it. The hammer meets the body with its head, not its handle.
- **Running blows land**: with two-handers, spear and fists they braked a hand's width short and missed a foe standing
  still; pressed too near, they ran into it.
- **Struck people straighten up slowly** (`PawnMotionReactSettle`) instead of snapping upright after a third of a second;
  one still reeling flinches at the next blow instead of being pushed like a statue.

Held fire over a whole magazine (30 to 60 rounds since the real reloads) no longer climbs past 5 degrees: machine pistol and
LMG kick settles after the first shots.

- A blow pressed during a roll now also comes out after it when it is the fighter's first and nobody is near (it was
  forgotten). Fists wait for the roll to end like every weapon.
