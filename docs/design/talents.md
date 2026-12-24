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
optional `story`. Factor = 1 + sum of `perRank x rank`, never below `minFactor`. Stats and who asks for them:

| Stat | Used by |
| --- | --- |
| `aimSpread` | `CombatSystem` when a shot is fired (multiplies the gun's spread, not recoil) |
| `reloadTime` | `CombatSystem::startReload` (multiplies the reload steps) |
| `fireCooldown` | `CombatSystem`: the wait after a burst and the refill of a gun with a store |
| `recoil` | `CombatSystem`: what a shot adds to the spread and to the player's gun kick |
| `rangedDamage` | `CombatSystem::fire` (every bullet) |
| `blastDamage` | `CombatSystem::explode`: rockets, shells and grenades, by who fired or threw them (`instigator`) |
| `meleeDamage` | `CombatSystem::traitMeleeDamage` (blows, finishers, soul attacks) |
| `damageTaken` | `HealthSystem::hitPart` (every hit on her, after armour) |
| `healSpeed` | `HealthSystem`: the body zones' healing |
| `moveSpeed` | the movement system's speed factor (walking and running) |
| `buildSpeed`, `carryCapacity`, `tradePrice` | building, loads, prices: still asked for, but no talent changes them now |

| Tree | Talents (root first) |
| --- | --- |
| Cybernetics | SteadyAim, DeadEye; QuickHands, Gunslinger, SkinPlating |
| Biology | FleetFoot, Sprinter, RememberedStride*; HeavyHands, FastHealing, RememberedStrength* |
| Psy | Focus, SlowedTime; Foresight, OldReflexes*, ForceOfWill* |
| Engineering | HotLoads, PiercingRounds; RecoilBrace, ShapedCharges, Demolition |

\* Locked by the story. FastBuilder, MasterBuilder, PackMule, Haggler and SilverTongue are gone; an old save that had them
gets the points back.

## Story talents

`story` names a story quest (its defName). `TalentSystem::storyLocked` holds such a talent back until the gate given with
`setStoryGate(std::function<bool(const std::string&)>)` says that quest is done; with no gate it stays locked. The gate is
not saved: set it again on a loaded sim. `spend` refuses with "you don't remember <label> yet". RememberedStride and
OldReflexes wait for `Story_LongMercy`, RememberedStrength and ForceOfWill for `Story_ColdDeck`.

## Commands, events, snapshot, saves

- `SpendTalentPointCommand{pawn, talent}`: one more rank. Fails for no talents, unknown talent, top rank,
  missing requirement or too few points.
- `AddTalentXpCommand{pawn, amount}`: dev command.
- Event `TalentPoint` (`thing`, `amount` = points free).
- `Snapshot::talents`: per living protagonist (also one with no XP yet) `level`, `maxLevel`, `xp`, `xpForThisLevel`,
  `xpForNextPoint`, `pointsFree`, ranks, `storyLocked`. The screen is `character-profile.md`.
- Save section `talents` (version 1, format stays 20); in the state hash.
