# Talents: the protagonist's talent tree

Code: `ColonySim/Talents.h`, `Private/Talents.cpp`. Data: `data/defs/Talents/`,
`data/defs/Rules/TalentRules.json`. Tests: `Tests/TalentTests.cpp`. Task P3. All numbers are `ours`
(RimWorld has no talent tree).

Only the protagonist (a `Colonist` with `protagonist` set) has talents. Other pawns have no state and
every stat factor for them is exactly 1.

## XP and points

The protagonist earns XP when a job ends "done" (`TalentRules.jobXp`, by job type: building 6,
bills 5, research 12, mining 3, hauling 1, ...). The n-th point costs `xpFirstPoint + xpGrowthPerPoint x
(n - 1)` (100, 125, 150, ...), up to `maxPoints` (40). Each point gives a `TalentPoint` event.
Combat XP (`TalentRules.combatXp`): 1 per shot fired (`ShotFired`), 2 per melee blow that lands on a pawn or its armor
(`MeleeHit`). Kills give nothing (the death event does not say who killed).

The character's **level** is the points earned plus one (level 1 with none, 41 at the top).

## Four trees

`TalentRules.trees` lists the trees in the order the screen shows them (`name`, `label`, `description`); a talent's `tree`
names the one it hangs in. sneed (2026-12-22): cybernetics, biology, psy (magic) and engineering, **only about fighting for
now**. Engineering may help crafting later; that is not decided, so nothing does yet. A test keeps the list of stats to
fighting ones.

A Talents def has `tree`, `icon` (a file in `assets/ui/icons`), `description`, `stat`, `perRank` (change to the stat's
factor per rank), `maxRank`, `cost` (points per rank), optional `requires` (`{talent: rank}`, inside its own tree) and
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
| `reloadTime`, `buildSpeed`, `carryCapacity`, `tradePrice` | reloads (guns have none any more), building, loads, prices: still asked for, but no talent changes them now |

| Tree | Talents (root first) |
| --- | --- |
| Cybernetics | SteadyAim, DeadEye, HotStreak; QuickHands, Gunslinger, SkinPlating; move **Overclock** |
| Biology | FleetFoot, Sprinter, RememberedStride*; HeavyHands, FastHealing, RememberedStrength*; move **AdrenalSurge** |
| Psy | Focus, SlowedTime, ClearMind; Foresight, OldReflexes*, ForceOfWill*; move **ForceWave** |
| Engineering | HotLoads, PiercingRounds, OpeningShot; RecoilBrace, ShapedCharges, Demolition; move **FieldBarrier** |

\* Locked by the story. FastBuilder, MasterBuilder, PackMule, Haggler and SilverTongue are gone; an old save that had them
gets the points back.

**Never give a talent `reloadTime`**: guns have no reloads, so it does nothing (QuickHands and Gunslinger did just that
until 2026-12-22).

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

| Move | Default key | What it does by rank |
| --- | --- | --- |
| Overclock (Cybernetics) | 1 | 8/10/12 s: guns ready 25/35/45% sooner, 30/40/50% less stray, swaps at once. Every 60/50/40 s |
| AdrenalSurge (Biology) | 2 | mends 25/35/50%; 8/10/12 s: 15/20/25% faster, melee 20/30/40% harder. Every 90/80/70 s |
| ForceWave (Psy) | 3 | 5/6/7 m, down for 2/2.5/3 s. Every 45/38/30 s |
| FieldBarrier (Engineering) | 4 | swallows 60/90/130 damage for 10/12/15 s. Every 75/65/55 s |

`TalentSystem::step()` runs the clocks once a sim step. The body and the enemies are `Sim::talentMoveEffect`, handed over with
`setMoveHook` (not saved, set by the Sim).

On screen (`UTalentMovesSubsystem`): a tile a learned move under the health and stamina bars, with its key, the wait and what is
left of its time; the screen's edges glow while one works; the barrier has a bar; ForceWave throws up a ring of dust. The
keys are the actions `TalentMove1..4`, in the order of `TalentRules.trees`. On foot, a number key that has a learned move no longer
sets the game speed (`USimSubsystem::HandleKey`); until then, and in the overseer view, it does. Console: `Talents.Bar 0|1`.
Smoke: `profile` learns Overclock on the page and uses it.

## Story talents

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
  `xpForNextPoint`, `pointsFree`, ranks, `storyLocked`, `moves` (time and wait left), `barrier`. The screen is `character-profile.md`.
- Save section `talents` (version 2 adds the moves' clocks, barrier and kill streak; version 1 still loads); in the state hash.
