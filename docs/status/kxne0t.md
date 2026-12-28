# Free-aim melee settings (2026-12-27)

Branch `claude/project-thread-kxne0t` on pack frontier (1cc6d474). No PR of its own: for a pack after the playtest pack.
Cloud only; never compiled or seen in Unreal.

- Settings > Controls: "Automatic lock-on" (was "Auto focus"; off also lets go of a lock the game set) and new "Swing where
  you click" (off by default) and "Move while attacking: Off, Slow, Free" (off by default; slow and free also aim the step
  at where a walking enemy will be). Design: `docs/design/lock-on.md`, last section.
- Save sections `melee` and `commands` are now 16: another branch that also takes 16 must move one of them to 17.
- **Look at on the PC**: the feet when the body turns right round in a blow, above all from a run; smoke `melee`, phase
  `swing_click`. Walking under a swing: the change between walking legs and planted feet at the commit, and the body
  starting to run again when an attack is left early; phase `swing_walk`. Both only record (`docs/setup/record-only-checks.md`).
