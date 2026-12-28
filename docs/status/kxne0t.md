# Free-aim melee settings (2026-12-27)

Branch `claude/project-thread-kxne0t`. The melee settings (17fac19d) are in pack frontier; the shooting setting below sits on
top of frontier (96010950) for the pack after it. No PR of its own.
Cloud only; never compiled or seen in Unreal.

- Settings > Controls: "Automatic lock-on" (was "Auto focus"; off also lets go of a lock the game set) and new "Swing where
  you click" (off by default) and "Move while attacking: Off, Slow, Free" (off by default; slow and free also aim the step
  at where a walking enemy will be). Design: `docs/design/lock-on.md`, last section.
- Save sections `melee` and `commands` are now 16: another branch that also takes 16 must move one of them to 17.
- **Look at on the PC**: the feet when the body turns right round in a blow, above all from a run; smoke `melee`, phase
  `swing_click`. Walking under a swing: the change between walking legs and planted feet at the commit, and the body
  starting to run again when an attack is left early; phase `swing_walk`. Both only record (`docs/setup/record-only-checks.md`).

## Shooting slows you down (2026-12-28)

- Settings > Controls, off by default, with two sliders: how much slower (75%) and how long after the last shot (0.4 s).
  Design: `docs/design/gait.md`. No change to the sim or the saves.
- **Look at on the PC**: the legs changing from a run to a walk and back at a shot, above all with single shots; whether the
  gun's hold swings when a sprint is interrupted. Smoke `firstperson`, phase `firstperson_shotslow` (only records).
