# The timed parry

sneed 2026-12-29. Everybody with a melee weapon in the hands has it, the player and computer fighters alike. Nothing is held
up: a press counts for a moment, and a blow that lands in that moment from in front is met by the weapon. (The old held
weapon guard stays off: MeleeRules `weaponGuard`. Shields are their own thing, shields.md.)

## The rule (sim: Parry.h, Parry.cpp; numbers: data/defs/Rules/ParryRules.json)

- **The press** (`MeleeMode::Parry`) counts for `windowSteps` (9 = 0.3 s) and takes `staminaCost`. One that met nothing locks
  the next for `missSteps`, so mashing doesn't work. One that met a blow may be followed at once.
- **When**: any time, also while staggered (`whileStaggered`) and while an own swing comes back (`duringRecovery`); not in the
  middle of an own wind-up (`duringWindup` turns that on). Never lying, stunned, rolling, or with a gun or bare hands.
- **What can be met**: every blow of MeleeSystem::strike, also the martial arts moves, from within `facingDegrees` of ahead. Not
  criticals, executions, finishers and blows at somebody on the ground.
- **Clean**: no damage. The attacker staggers for `staggerSteps` (bodies up to `staggerMaxSize`); no riposte unless
  `opensRiposte`. The defender is free at once: stagger, recovery and openings end, an attack pressed goes on.
- **Too strong** (`gapFrom`, 3 times): only softened, `gapTaken` of the damage and `gapPoise` of the poise damage go on. What
  counts as too strong is ONE function, `parryGap`: base damage of the attacker's tool over the defender's weapon's best, before
  skill, quality or material. Another rule goes there and nowhere else. `gapCountsAttack` makes heavy blows count for more.
- **Computer fighters** (`ai`): people with a melee weapon and no shield on the arm decide as a swing at them begins. Chance
  `aiChanceLow` to `aiChanceHigh` by melee skill 0 to 20; the press is off by up to `aiMissLow` to `aiMissHigh` steps, so the
  best also fail. Animals and machines don't.

Off: Settings > Controls "Parrying" (`SetCombatOptionsCommand.parry`, in saves and replays), or `enabled` in the rules.

**For the tuning menu**: every number is `{value, min, max, name, note}`; on/off ones have a true/false value and no min or
max. While the game runs: `MeleeSystem::setParryRule(name, value)`, `getParryRule(rules, name, value)`, `reloadParryRules(defs)`.

## Keys

Right mouse button with a melee weapon and no shield on the arm (it did nothing there), or its own key (thumb mouse button,
rebindable), which also works with a shield.

## How it looks (ParryArm.h; game: WeaponDrawParry.cpp; films: tools/melee/parry.py)

One rule for every weapon, body and blow, no clip. The snapshot says `parryIn` (steps until they meet, told only for a press
that works) and `parrySince`. From where both weapons are in their own animations it finds:

1. **Where they meet**: the near part of the attacker's weapon, kept before the defender's chest or face and inside the arms' reach.
2. **How the weapon stands across it**: directions all round are tried, the cheapest wins (crossing the blow, tip up, arms and wrist
   easy, clear of the own body, near the animation). Chosen while it comes, fixed once they touch.
3. **Both give**: the attacker's arm turns about its shoulder so that its weapon stops there; a short jolt at the clash; chest and
   knees go into it. Then both ease back into whatever their animation does by then.

The rule starts from the arms as the clip alone has them (`GetAnimatedHand`), never from its own last frame.

Sound: `Parry_Clash` (two weapons) or `Parry_Body` (a fist, a claw), until those are recorded the steel clang and the block.

## Joining with other branches

- Time stop (8ygtzg): the press window, the lock and a computer fighter's plan are step numbers in `Melee::parry`: they must stand
  still for whoever stands still (shift `from`, `until`, `again`, `planAt`, `metAt` as that branch does with `stunUntil`).
- Save sections "melee" and "commands" are 17 here.
