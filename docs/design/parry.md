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

**Moves without an answer** (steel wind, sneed 2026-12-30): a strike with `Melee::noAnswer` set is stopped with a clash, but its user doesn't
stagger and there is no counter. Off with `noAnswerMoves`.

## How it looks (ParryArm.h; game: WeaponDrawParry.cpp; films: tools/melee/parry.py)

One rule for every weapon, body and blow, no clip. The snapshot says `parryIn` (steps until they meet, told only for a press
that works) and `parrySince`. From where both weapons are in their own animations it finds:

1. **Where they meet**: the near part of the attacker's weapon, brought ahead of the defender's face (measured from between the shoulders and
   the head, because a fighter leans) and inside the arms' reach. Once met it stays there, whatever the attacker's clip does.
2. **How the attacker's weapon stops**: swung about its shoulder, then turned as little as its own wrists need (`giveWay`), never further off than
   its arm is long.
3. **How the weapon stands across it**: directions all round are tried, the cheapest wins (crossing the blow, tip up, the hands out before the
   chest and not wrapped round it, no blade through either body); of the best 72 the one whose wrists and elbows look least bent
   (`parryStrain`). The arms are judged from where the chest's own turn leaves the shoulders. A second hand may turn 40 degrees about the
   shaft it holds. The meeting place is at least half way to the attacker, so that both have room for their arms. About 1 ms a frame, only
   while a blow that will be parried comes.
4. **Both give**: a short jolt apart at the clash; chest and hips go into it; back in `returnSteps`.
5. **The way there and back goes round the shoulder** (`parrySwing`), never through it: the game holds the hands to that way (`out.weapon`).
6. **A free hand comes up as a guard** (`offFree`, `out.guard`): one-handed weapon, no shield.

sneed on the first film (2026-12-30): "the defenders arm goes all funny". Causes: hands met the blow against the own chest and across
it, the hand came back through its own shoulder, elbows jumped, and the preview turned the second hand wrongly. Look at both arms from the
press to the strike back, and measure elbow speed and how far the hand is before its shoulder.

The rule starts from the arms as the clip alone has them (`GetAnimatedHand`), never from its own last frame.

Sound: `Parry_Clash` (two weapons), `Parry_Wood` (one of them is wood: `visual.sound.material`) or `Parry_Body` (a fist, a claw) (by Astra, set `Melee_Sounds_Parry`), with the older steel clang, wood knock and block as a fallback without those cues.

**The one who is parried** (sneed 12-30: "their arm shouldn't fly off their weapon"). The stagger clips were recorded with empty hands. Whenever
a stagger cuts off the swing of any two-handed weapon (a parry or not), both hands stay on it from the first frame: the weapon goes with the neck
from where the swing had it (`WeaponReelStay` 0.12 s), then back to the guard (`WeaponReelHome` 0.6 s). WeaponDrawSubsystem.cpp, "Knocked
back in the middle of a swing"; the films do the same (`Ride` in tools/melee/parry.py). One-handed weapons stay in their hand as before.

## Joining with other branches

- Time stop (8ygtzg): the press window, the lock and a computer fighter's plan are step numbers in `Melee::parry`: they must stand
  still for whoever stands still (shift `from`, `until`, `again`, `planAt`, `metAt` as that branch does with `stunUntil`).
- Save sections "melee" and "commands" are 17 here.

Checking the drawn rule: `python3 tools/melee/parry.py duel.json` prints for every frame the gap between the weapons, how far a hand falls
short, degrees past what wrists do, and how deep each blade is in either body (`me_foe` = the defender's blade in the attacker). A duel
comes from `build/duel --play "P4 L"`.
