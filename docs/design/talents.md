# Talents: the protagonist's talent tree

Code: `ColonySim/Talents.h`, `Private/Talents.cpp`. Data: `data/defs/Talents/`,
`data/defs/Rules/TalentRules.json`. Tests: `Tests/TalentTests.cpp`, `Tests/LevelTests.cpp`. Task P3. All numbers are `ours`
(RimWorld has no talent tree).

Only the protagonist (a `Colonist` with `protagonist` set) has talents. Other pawns have no state and
every stat factor for them is exactly 1.

## Levels, XP and points

sneed (2026-12-23): level 1 is a plain pawn, 100 the top "for now", always 100 XP a level; each level gives 2% of the base hit
points, one talent point and one trait point; quests give the XP (5 to 80 by difficulty, `quests.md`), other things maybe later.

- XP comes in by one call, `TalentSystem::addXp(pawn, amount, events, error)` (the quests' `XpGiver` in `Sim.cpp`). Work and
  fights give none now: `TalentRules.jobXp` and `combatXp` are there, empty, to turn it on again.
- **Level** = points earned + 1. `xpFirstPoint` 100, `xpGrowthPerPoint` 0 (raise it for dearer levels), `maxPoints` 99.
- **Health**: `hpPerLevel` 0.02 of the base a level, not compounding (level 100: x2.98), on every body zone
  (`Health::levelHp`, set by `applyLevel`; not saved, worked out again before a load looks at the wounds). A new level leaves the
  wounds as they are.
- **Trait points**: `traitPointsPerLevel` 1, only counted and shown (`traitPoints(pawn)`), nothing to spend them on yet. They follow from the XP, so
  nothing more is saved.

## Four trees

`TalentRules.trees` lists the trees in the order the screen shows them (`name`, `label`, `description`); a talent's `tree`
names the one it hangs in: cybernetics, biology, psy (magic) and engineering. Combat only at first; since 2026-12-23 also the body,
sight and work. A test keeps the list of stats to ones something asks for.

A Talents def has `tree`, `icon` (a file in `assets/ui/icons`), `description` (`{jump}` becomes that key, `{key}` the talent's own on the action bar), `stats` (`{stat: change to its
factor per rank}`; or one as `stat` and `perRank`), `column` and `row` (its place on the page; with all of a tree's set, moving a talent
to another place or tree is only data), `maxRank`, `cost` (points per rank), optional `requires` (`{talent: rank}`, inside its own tree) and
optional `story`, `when` and `treeRanks`. Factor = 1 + sum of `perRank x rank` (plus what a working move adds), never below `minFactor`. Stats and who asks for them:

| Stat | Used by |
| --- | --- |
| `aimSpread` | `CombatSystem` when a shot is fired (multiplies the gun's spread, not recoil) |
| `swapTime` | `CombatSystem::switchWeapon`: how long a weapon swap takes |
| `openingShot` | `CombatSystem::fire`: the first bullet from a full gun |
| `staminaRegen` | `Souls.cpp`: how fast stamina comes back |
| `moveCooldown` | `TalentSystem::useMove`: the wait of every talent move |
| `fireCooldown` | `CombatSystem`: the wait after a burst and the refill of a gun with a store |
| `recoil` | `CombatSystem`: what a shot adds to the spread and to the player's gun kick |
| `rangedDamage` | `CombatSystem::fire` (every bullet) |
| `blastDamage` | `CombatSystem::explode`: rockets, shells and grenades, by who fired or threw them (`instigator`) |
| `meleeDamage` | `CombatSystem::traitMeleeDamage` (blows, finishers, soul attacks) |
| `damageTaken` | `HealthSystem::hitPart` (every hit on her, after armour) |
| `healSpeed` | `HealthSystem`: the body zones' healing |
| `moveSpeed` | the movement system's speed factor (walking and running) |
| `workSpeed` | `JobSystem::workFactor` (every kind of work), cleaning, rearming |
| `carryCapacity` | `JobSystem::carryCapacity`: what a load may weigh, so the slowdown from it falls too |
| `jumpHeight`, `fallSafe` | the charged jump below; metres she may fall further before it hurts, and before it kills (added, not a factor; `FallRule::setSpare`, `falls.md`) |
| `badEffects` | how long staggers, knockdowns and stuns last and how hard pain, drugs and illness bite (`Sim::geneDebuff`, `CombatSystem::badSteps`, `Resonance::stun`) |
| `poise` | the poise meter (`MeleeSystem::poiseMax`) and the knockdown threshold in `CombatSystem` |
| `magazine` | rounds in a gun's magazine, or in its shot store while it has none (`combatMoreRounds` in `Combat.cpp`): read `magazineSize(pawn)`, never the def |
| `armorPiercing` | `CombatSystem::pierce`: that share off whatever armour the shot, blow or blast doesn't already pierce; nothing where there is none |
| `darkVision` | on or off: no slower walking or working in the dark; in Unreal the light and night vision (`light.md`) |
| `reloadTime`, `buildSpeed`, `tradePrice` | reloads, building, prices: asked for, but no talent changes them now |

| Tree | Talents (root first) |
| --- | --- |
| Cybernetics | TraceNanites, DarkVision; SteadyAim, DeadEye, HotStreak; QuickHands, Gunslinger, SkinPlating; move **Overclock** |
| Biology | HighJump, Resilient, StrongBack, FocusedAim ("steady hand", below); FleetFoot, Sprinter, RememberedStride*; HeavyHands, FastHealing, RememberedStrength*; move **AdrenalSurge** |
| Psy | Focus (shown as "still mind"), SlowedTime, ClearMind; Foresight, OldReflexes*, ForceOfWill*; move **ForceWave** |
| Engineering | DeepMagazines, ArmourPiercing, PractisedHands; HotLoads, PiercingRounds, OpeningShot; RecoilBrace, ShapedCharges, Demolition; move **FieldBarrier** |

\* Locked by the story. FastBuilder, MasterBuilder, PackMule, Haggler and SilverTongue are gone; an old save that had them
gets the points back.

**Never give a talent `reloadTime`** while guns have no reloads: it does nothing (QuickHands and Gunslinger did just that
until 2026-12-22).

sneed's first talents (2026-12-23), by rank: TraceNanites heals 40/80% faster out of a fight; DarkVision; HighJump; Resilient 15/30%
less of bad effects, 15/30% more poise; StrongBack carries 10/20% more; FleetFoot 2% faster, three ranks; DeepMagazines 35/70%;
ArmourPiercing 10/20%; PractisedHands 10/20%.

## High jump

Each rank adds 200% to the usual jump's height (`jumpHeightM` 0.45 m, `ParkourRules.json`: 1.35 m, 2.25 m) and 10 m to a fall that
doesn't hurt. A tap of the jump key (T, or as rebound) is the usual jump; held past 0.16 s it charges, full 0.45 s later (a bar
under the crosshair), and goes on letting go: `JumpCommand{pawn, charge, dx, dy, speed}`. The sim flies it (`ParkourSystem::leap`,
`TraverseKind::Leap`, `parkour.md`): on over fences, sandbags and, with two ranks, walls, up onto a top it nearly reaches (`leapGrabM` 1 m), under a ceiling
no higher than the head fits, never into something. No attacks while in the air.

## Talents that wait for their moment

`when` says when a talent counts; without it, always. `kill`: for `killSeconds` (6) after she kills an enemy (HotStreak).
`still`: after `stillSeconds` (1) without moving (Focus). `hurt`: while her worst of head and torso is under `hurtBelow` (half)
(SlowedTime).

## Moves

A def with a `move` block is used with a key instead of working all the time. One a tree, opened by `treeRanks` (3) ranks in
that tree instead of `requires`. Every number is a list by rank (a short list keeps its last value): `cooldown` and `seconds`
(real seconds at 1x), `stats` (added to the factors while it works), `heal` (share of the wounds mended at once), `barrier` (damage swallowed
before the body, `HealthSystem::hitPart`), `radius` and `knockSeconds` (enemies in sight are knocked down, machines stunned;
friends are left alone, walls stop it), `sound` (a SoundCues def).

| Move | Slot | What it does by rank |
| --- | --- | --- |
| Overclock (Cybernetics) | 1 | 8/10/12 s: guns ready 25/35/45% sooner, 30/40/50% less stray, swaps at once. Every 60/50/40 s |
| AdrenalSurge (Biology) | 2 | mends 25/35/50%; 8/10/12 s: 15/20/25% faster, melee 20/30/40% harder. Every 90/80/70 s |
| ForceWave (Psy) | 3 | 5/6/7 m, down for 2/2.5/3 s. Every 45/38/30 s |
| FieldBarrier (Engineering) | 4 | swallows 60/90/130 damage for 10/12/15 s. Every 75/65/55 s |

`TalentSystem::step()` runs the clocks once a sim step. The body and the enemies are `Sim::talentMoveEffect`, handed over with
`setMoveHook` (not saved, set by the Sim).

On screen (`UTalentMovesSubsystem`): a tile a learned move under the health and stamina bars, with its key, the wait and what is
left of its time; the screen's edges glow while one works; the barrier has a bar; ForceWave throws up a ring of dust. Their
keys are the action bar's (controls.md). On foot, a number key that has a learned move no longer
sets the game speed (`USimSubsystem::HandleKey`); until then, and in the overseer view, it does. Console: `Talents.Bar 0|1`.
Smoke: `profile` learns Overclock on the page and uses it.

## Focus

sneed, 2026-12-26: "slows time while aiming (like the gta focus) to help aim". Def `FocusedAim`, biology, 1 point, shown as "steady hand" since the martial arts have a pool called focus ([martial-arts.md](martial-arts.md)). Its key (5 at first) switches
it on and off while you aim a gun or a bow. The world goes 80% slower, you with it, but the view, the gun coming up and the body
turning after the crosshair keep up with your hand. It ends when the aim is let go, on the key again, when it is used up, when she is down or
stunned, or without a ranged weapon in hand. No wait: 25% goes a second, and 30 seconds fill it from empty; what is left can be used at any time.

A def with a `toggle` block instead of `move`: `drain` (share a second of the **player's** time; 0.25 is 4 s in all), `refill` (seconds),
`worldSpeed`, `sound`. It hangs among the ordinary talents and counts as a rank of its tree. ClearMind fills it sooner. Sim: `TalentSystem::useMove`
starts it, `AbilityAction::EndMove` ends it, `TalentMoveState.spent` is saved. A slowed world runs fewer steps a second, so
the sim uses up `drain / (30 x worldSpeed)` a step.

On screen `UFocusTimeSubsystem`: less colour, the edges close in, a line under the crosshair for what is left (red in the last second), a slow
heartbeat (`tools/make_focus_sounds.py`), all sound deeper. **Anything that slows the world goes through `Rim3DSlowTime`** (`SlowTime.h`): focus and the knell's marking both
do, the slowest wins, and what follows the player's hand takes its frame time from `OwnSeconds`. Smoke: `mind`, last phase.

## Story talents

**Shut until the story opens them (sneed 2026-12-24).** `unlockedBy` in `TalentRules.json` names a story quest
(`Story_ShipCore`). Until it is done nothing can be learned (`TalentView.shut`, the page shows `lockedText`); points from levels are
kept. The quest gives one more point (`talentPoints`), so a level 1 character can learn her first talent. Games without a story
have them open from the start.

`story` names a story quest (its defName). `TalentSystem::storyLocked` holds such a talent back until the gate given with
`setStoryGate(std::function<bool(const std::string&)>)` says that quest is done; with no gate it stays locked. The gate is
not saved: set it again on a loaded sim. `spend` refuses with "you don't remember <label> yet". RememberedStride and
OldReflexes wait for `Story_LongMercy`, RememberedStrength and ForceOfWill for `Story_ColdDeck`.

## Commands, events, snapshot, saves

- `SpendTalentPointCommand{pawn, talent}`: one more rank. Fails for no talents, unknown talent, top rank,
  missing requirement or too few points.
- `UseTalentMoveCommand{pawn, talent}`: uses a learned move. Fails when it isn't learned or ready, or she is down.
- `AddTalentXpCommand{pawn, amount}`: dev command.
- Event `TalentPoint` (`thing`, `amount` = points free); `TalentMoveUsed` (`thing`, `def`, `amount` = reach in m, `count` = steps it
  works, `x`, `y`, `cell`).
- `Snapshot::talents`: per living protagonist (also one with no XP yet) `level`, `maxLevel`, `xp`, `xpForThisLevel`,
  `xpForNextPoint`, `pointsFree`, `traitPoints`, `hpFactor`, `chargedJump` (1: no charging), `darkVision`, ranks, `storyLocked`, `moves` (time and wait left), `barrier`. The screen is `character-profile.md`.
- Save section `talents` (version 2 adds the moves' clocks, barrier and kill streak; version 1 still loads); in the state hash.
