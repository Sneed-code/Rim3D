# Real-time combat: skill in the hands, sense in the head

sneed, 2026-11-16 (thread "Make combat real-time with smart AI"). Decision:
[0010](../decisions/0010-real-time-combat.md). This page is the plan; the systems it changes keep their own pages
([melee.md](melee.md), [fighters.md](fighters.md), [raids.md](raids.md), [aiming.md](aiming.md), [shields.md](shields.md),
[armour.md](armour.md)).

## What sneed asked for

Fights play like a real first/third-person action game (souls-like melee, a shooter with guns), not RimWorld's
sheet of hit and dodge chances:

1. **No dice on hits.** A blow or a bullet hits what it physically meets. A shot to the head hurts the head; armour
   that covers the whole body still only softens it (that part already works: [armour.md](armour.md)).
2. **Stats change how well you fight, not whether a roll succeeds.** Melee skill sets damage and attack speed:
   skill 0 swings 20% slower, skill 20 swings 20% faster, so the player has to react faster to a good fighter.
   A tunable rule, not a rework when it changes.
3. **Smart AI.** Shield users block. Melee fighters press hard but dodge-roll or back off. Pawns fight as a group,
   no lone suicide charges (critical for colonists; raiders may be more reckless, by a tunable profile). Anyone
   shot at goes for cover; a gunman takes cover and shoots back. Traits like Nimble become behaviour and timing.
4. **Morale.** Raiders run when half of them are down or dead, but many fight back, to the death, when cornered
   or caught while trying to get away.

## Where we start (what already works)

More of this exists than it looks from the fight demo, because the sim was built "real" from the start:

| Already real | Where |
| --- | --- |
| Bullets are traced lines against per-part hitboxes; what they meet is hit (a friend too) | `CombatSystem::trace`, [combat.md](combat.md) |
| A melee swing is timed (wind-up, commit, hit, recovery) and its strike is a traced line with real reach | `MeleeSystem`, [melee.md](melee.md) |
| Armour divides the damage of any hit wherever it lands; the part struck takes the wound | [armour.md](armour.md) |
| Held shield block (player right mouse, AI raises it at an aimed shot or wound-up swing) | [shields.md](shields.md) |
| Cover, popping up, leaning out, falling back when outnumbered, focus fire, friendly-fire checks | [fighters.md](fighters.md) |
| Dodge roll with hit-proof frames (player); sidestepping slow projectiles | [shooter-feel.md](shooter-feel.md), [aiming.md](aiming.md) |
| Squads rout at half lost; club defenders wait for friends instead of running out alone | [raids.md](raids.md), fighters.md |

**What is still RimWorld dice** (and goes):

- An AI swing's aim is thrown off by a circle sized from RimWorld's *melee hit chance* table, so a skill 0 fighter
  misses half its swings at a man standing still.
- An AI defender *rolls* RimWorld's *dodge chance* to sidestep, else rolls a *block chance* (10% to 50%).
- Melee skill does nothing to damage or speed.
- Routed raiders never fight back, even when caught.

**Guns stay as they are in principle.** A gunman's skill sets how steady its aim is (the spread cone of
[aiming.md](aiming.md)); every bullet is then a real line. That is how real shooting works (a poor shot's muzzle
wanders), so it is not a dice roll on the target: a bullet that goes into the head hits the head.

## Sim versus Unreal

Ground rule 1 holds: **the sim decides, Unreal shows.** Every swing, block, dodge, roll and shot is timed and
resolved in the sim at 30 steps a second, for the player's pawn too (Unreal sends the player's inputs as commands).
Unreal plays animations stretched to the sim's timings, adds hit-stop, flinches, sparks, ragdolls and sound.
Physics never decides a hit: a hit decided by Unreal's physics would differ on the next run and break saves,
replays and the Linux/Windows compare. The sim's hitboxes are simple capsules per body part; Unreal's animation
can lean and swing however it likes on top.

| Part | Sim | Unreal |
| --- | --- | --- |
| Swing timing (skill and armour change it) | yes | stretches the swing clip to fit |
| Strike line, reach, part hit, damage | yes | blood, sparks, hit-stop |
| AI choices: block, parry, dodge, back off, wait for friends, take cover | yes | plays them |
| Player inputs (attack, block, roll, aim, shoot) | executes them | sends them |
| Bullets, cover, line of sight | yes | tracers, impacts |
| Ragdolls, cloth, soft skin, debris | no | cosmetic only |

## How each rule works

### Melee skill: damage and speed (phase 1)

`MeleeRules` gets two lines, straight between skill 0 and skill 20 (ours, sneed's numbers):

- `skillSpeedBySkill` [0.8, 1.2]: a swing (wind-up and recovery) takes the tool's time divided by this. Skill 10
  is RimWorld's speed.
- `skillDamageBySkill` [0.8, 1.2]: damage and armour penetration of every melee blow times this.

Both stack with armour weight (heavy armour slows swings), weapon quality and stuff. Changing the rule later is
editing two numbers in `data/defs/Rules/MeleeRules.json`; making it a curve is a small code change.
Pawns without skills (animals) count as skill `defaultMeleeSkill` (4).

### No dice in melee (phase 1)

- **Where an AI swing goes**: the target's chest as it is at the commit (0.2 s before the blow), moved by a small
  wobble of the hand: 12 cm at skill 0 to 3 cm at skill 20 (`aimWobbleBySkill`, ours). The hand is a bit
  unsteady; there is no "miss 50%" any more. A swing misses because the target moved, dodged, blocked, was out of
  reach or something stood in the way.
- **Defending is a choice, not a roll.** An AI fighter reads a swing after its reaction time (14 steps at
  skill 0 to 5 at skill 20, plus or minus 4: unchanged; Nimble is 3 steps quicker, `reactionTraitSteps`).
  Read in time, it always does the sensible thing:
  - a shield on the arm: raises it (shields.md, unchanged);
  - a melee weapon: parries (the weapon up, the old block, from the front only), unless its guard is broken (below);
  - empty hands, or guard broken: sidesteps to a free side.
  Read too late (a fast weapon, a skilled attacker, a slow reader) it is hit. So skill shows as timing: a skill 20
  attacker's swing is 20% faster *and* a skill 0 defender reads it later.
- **Guard and breath** (so two parrying swordsmen don't block each other for ever): each parry costs guard; the
  third parry in a row, each within 5 seconds of the last (`guardBlocks`, `guardWindowSteps`), still stops the blow
  but breaks the guard: a long stagger (`guardBreakSteps`, 2.5 s) with no parry, so the next blow gets through
  unless it sidesteps. A sidestep needs `dodgeRecoverySteps` (1 s) before the next. A pawn
  can't defend during its own wind-up or the first `recoveryNoDefendSteps` (0.4 s) of its recovery: a whiffed or
  parried swing is the opening to punish.
- **The player** keeps defending by hand (right mouse, roll). Nothing is decided for the controlled pawn.

### Group sense and profiles (phase 1 part, phase 2 most)

A **combat profile** per side, in `FighterRules`:

| | Disciplined (colonists) | Reckless (raiders, default) |
| --- | --- | --- |
| Melee charge at an enemy | only within `ambushRange` (6 m), or to help a friend already fighting it, or on an attack order | always |
| Fights when routed and caught | n/a | yes, to the death |

Phase 1 moves the "club defenders wait" rule into the Disciplined profile and gives it to drafted colonists too
(an attack order still sends them). Later fields (phase 2): keep within a distance of friends, fall back together,
a "bot-like" profile for mechanoids, a berserker profile for manhunters.

### Cornered raiders (phase 1)

A routed raider (`FightMode::Flee`) **turns and fights to the death** (`Raider::cornered`, never routs again) when:

- it can't reach any map edge (walled in), or
- it is caught: hurt by an enemy within `caughtRange` (4 m, ours) while running, so outrunning is hopeless.

Otherwise it keeps running and never swings, as now (the ninth year pass found routed raiders beating colonists
on their way out). A cornered raider counts for the alarm again. Once it has lost sight of
everybody (nobody left in its memory) and has a way out, it goes home after all.

### Melee AI that presses but isn't stupid (phase 2)

- **Spacing**: a melee fighter steps back out of reach after its swing when the enemy is winding up and it can't
  defend (recovering), then steps in again. Spears keep their length.
- **Don't swing into a guard**: wait for the enemy's shield to drop or its stagger, or circle to its open side.
- **Dodge roll for AI**: the same roll the player has (hit-proof frames, 27 steps), used against heavy blows and
  grenades instead of the one-cell sidestep, with the roll's wait as its cost.
- **Back off when hurt** (existing fall-back rules), and **break off** to help a friend who is losing.

### Under fire: cover and shoot back (phase 3)

Fighters already do this. Missing: a *working* colonist (not called up by the alarm) who is shot at drops the job
and goes for the nearest cover away from the shooter, or shoots back if armed; paths that avoid open ground in an
enemy's sight ("danger in path costs", fighters.md "not done").

### Unreal (phase 4, needs the PC)

- Swing clips stretched to the new skill-scaled timings (they already follow `meleeStepsLeft`).
- AI parry, sidestep, guard break and roll animations; stagger flinch.
- Lock-on for the player's melee, and the player's parry window feel (already `MeleeCommand Block`).

## Phases

| Phase | What | Where | Size |
| --- | --- | --- | --- |
| 1 | Skill speed and damage; no hit-chance spread; defending by choice with guard and breath; Disciplined profile for drafted colonists; cornered raiders | sim, cloud | this thread |
| 2 | Melee spacing, waiting out guards, AI dodge roll, helping friends | sim, cloud | one thread |
| 3 | Working colonists take cover when shot at; danger-aware paths; profile fields for staying together | sim, cloud | one thread |
| 4 | Animations and feel for all of the above | Unreal, PC | one or two PC sessions |

## Phase 1 as built

Code: `MeleeSystem` (`swingSpeed`, `swingDamage`, `aimWobble`, `reactionSteps`, `guardBroken`, `prepareDefense`),
`FighterRules` `profiles`, `RaidSystem::corner` and `hurt`. Event `PawnAction` `Cornered` (`message` "walled in" or
"caught"); a `MeleeHit` "blocked" with `count` 1 broke the guard. Saves: melee section 2 (guard), raids section 4
(`cornered`). Tests: `MeleeTests` (skill numbers, no dice, damage by skill, sidesteps by reaction, parry and guard
break), `FighterTests` (drafted colonists hold, an attack order sends them), `RaidTests` (caught and walled-in
raiders). Shields keep sneed's catch chance (60/80/95% by size, shields.md); turning that into a physical cover area
is a phase 2 candidate.

## Phase 2 and 3 as built

- **AI dodge roll** (`MeleeSystem::roll`): a fighter that sidesteps reads a **strong** swing (a heavy blow, AN1's
  `strongSwing`) and rolls clear instead, the player's roll (`CombatSystem::dodgeRoll` with `ai`), half across and
  half away from the attacker, to a side with `rollClearance` (2 m) of open ground; else it sidesteps. No defending
  until the roll and `dodgeRecoverySteps` are over. Test: a skill 20 unarmed fighter rolled from every one of 28 heavy
  longsword swings out of 40 and got clear of all 40.
- **Waiting out a guard** (`MeleeSystem::holdSwing`, from the fighter AI's swing): a shield up or a parry raised facing
  the attacker (within 60 degrees, `guardFacingCos`) and not broken: it holds its swing, facing the target, up to
  `guardWaitSteps` (2 s), then presses anyway. A shield-bearer lowers its shield to strike, and that is the opening.
  Melee save section 3 (`guardWaitFrom`).
- **Under fire** (`RaidSystem::takeFire`, phase 3): a colonist who is not fighting and is hurt by an enemy (another
  side, a hostile animal, a berserk colonist) drops its job whatever its role: armed, it becomes a defending fighter
  with its attacker known (cover, shoot back); unarmed, it runs for shelter (`PawnAction` `TakeCover`, "fights back" or
  "runs"). Being shot sounds the alarm, so it stands down with everyone when the alarm stops. Not when the player
  silenced the alarm, nor for a Medic or Firefighter (field care), nor a controlled or drafted pawn
  (`RaidRules` `underFireResponds`). Hurts are gathered by the combat hurt hook and answered once a step after combat.
- Still to do from phase 3: danger-aware paths (avoid open ground in an enemy's sight).

## Tuning later

Every number above lives in `data/defs/Rules/MeleeRules.json` or `FighterRules.json` (and `data/tuning.json`
multipliers), so making skill matter more or less, the AI quicker or slower, or raiders braver is a data edit.

## Skill tiers (sneed 2026-12-04)

sneed: "add to the AI melee 1-4 = amateur meleers, they don't dodge or have good AI. 5-8 they dodge at least once every 30
seconds in combat (roll) but only backwards. 9-12 they dodge at least 3 times, smarter AI and sideways to try and fight in
melee. 13-16 high level AI for melee, good movement to be hard to hit. 17+ best AI you can get for melee. Shooting: 1-4
accuracy is low, 33% hit rate, 5-8 50%, 9-12 66%, 13-16 80%, 17+ flawless. This is independent of the actual advantages.
The melee fighters 1-8 basically just charge you and don't have great self-preservation save rolling; beyond that they are
smart, move around and won't be sitting ducks to people who fire on them."

Only computer-run people (a `Colonist` with skills, not the one the player runs); animals and machines keep the old AI.
Skill still makes swings faster and harder and shots kick less (the "actual advantages"); the tiers are on top.

**Shooting** (`CombatRules.shootingHitTiers`, `CombatSystem::skillTierHit`): each shot of a computer-run person rolls
the tier's chance (33/50/66/80/100%). A hit is aimed dead on (no spread, no recoil; a moving target is still led with the
skill's lead error); a miss is aimed on purpose 0.6 to 1.4 m to the man's side and from 0.2 m below to 0.8 m above his
chest (`shootingTierMiss`), never at his legs, so it flies past (and may hit someone behind him, or the cover). At 20 m
in the test: 29%, 49%, 68%, 81% and 99%. A crouched man or one behind cover is hit less, as he shows less. Empty list:
RimWorld's accuracy by skill, gun and range as before.

**Melee** (`MeleeRules.aiTiers`, `MeleeSystem::aiTier`):

| Melee skill | Tier | Dodges | Movement |
|---|---|---|---|
| 0-4 | amateur | none | charges, no footwork, never backs off, doesn't step out of slow shots |
| 5-8 | trained | rolls straight back, at least once in every 30 s it is fought in (`dodgesPer30s` 1) | charges as above |
| 9-12 | skilled | rolls aside (mostly across, a little back) at least 3 times in 30 s, parries | footwork, backs off when hurt, steps out of slow shots, sidesteps a gun aimed at it while closing in (35%) |
| 13-16 | expert | at least 5 in 30 s: rolls from heavy blows, steps back or aside from the rest, parries; reads blows 15% quicker | more footwork, jukes guns 60% |
| 17+ | master | at least 8 in 30 s, reads 30% quicker, defends 25% more often | most footwork, jukes guns 90% |

The quota: in each 30 s window (`dodgeWindowSteps`) the first `dodgesPer30s` blows it reads in time are dodged for sure;
past that it defends by `defendChanceBySkill` times the tier's `defend`. Rolls keep their cooldown (`rollEverySteps`).
The juke (`FighterSystem::jukeAim`): a melee fighter closing on a gunman aiming at it steps one cell across the line (and
a little forward), at most once a second and a half. Tests: `Tests/SkillTierTests.cpp`.
