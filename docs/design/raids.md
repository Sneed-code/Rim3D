# Raids and colony defense

Code: `ColonySim/Raids.h`, `Private/Raids.cpp`; the fighter side in `Fighters.cpp` (`FightMode`,
`planGoal`). Tests: `Tests/RaidTests.cpp`; `simrun --raid POINTS` (CTest `simrun_raid`). Data:
`data/defs/Factions/Factions.json`, `data/defs/PawnKinds/PawnKinds.json`,
`data/defs/Rules/RaidRules.json`. Task F6. It stands on the fighter AI ([fighters.md](fighters.md),
[aiming.md](aiming.md)), colonists made from a seed ([colonists.md](colonists.md)) and the job
system ([jobs.md](jobs.md)).

A **raid** is a squad of another faction's pawns that walks in at a map edge and goes for the
colony, as RimWorld's "assault colony" raid does. Its pawns are ordinary fighters; the **squad**
decides together whether to advance, hold, fall back or run. The colony answers with the
**alarm**: it sounds by itself when a colonist spots an enemy (or the player sounds it), and every
colonist then does what its **defense role** says. Drafting still works and always wins: a drafted
colonist is the player's, not the alarm's.

## Raid points and who comes

`StartRaidCommand{faction, points, edge}` starts a raid (a dev command until the narrator sends
them). `points` 0 means "what the colony is worth now", RimWorld's rule from the wiki's Raid points
page:

- **Wealth**: items on the map and the gear the player's pawns carry at their `marketValue`, the
  player's own pawns (colonists, tame animals; since T1) at theirs, plus buildings at half theirs
  (`RaidSystem::colonyWealth`). Defs without a `marketValue` count nothing.
- **Points** (since 2026-12-23) = the difficulty (level, colony, days) x the price of one enemy: [difficulty.md](difficulty.md). Kept between 35
  and 10,000. The narrator ([narrator.md](narrator.md)) multiplies this by the difficulty and its own factor.

The points **buy pawns**, as RimWorld does: a pawn kind at random by weight among those the points
left can still pay for (`combatPower`), until none can; at least one. The **Pirate** faction (a
name we keep, see [naming.md](naming.md)) sends three gunner kinds from the wiki: scavenger gunner
(50), pirate gunner (65) and mercenary gunner (85). Each is a whole person made like a colonist
(name, backstory, traits, skills; a backstory that can't fight is drawn again), with looks, a gun
from its kind's list and gear by chance (helmets, flak). Melee kinds, grenadiers, snipers and
heavies wait for melee, grenades and their guns.

They **walk in** a few cells in from the chosen edge (or a random one), at a spot that can reach the
colony, a metre apart. Each gets a `Faction` (the faction's id: 2 for the first faction met, and so
on), a `Raider{squad, kind}` and a `Fighter` that advances, with the squad's target as its **goal**:
a fighter that knows no enemy walks to its goal. That is how raiders "know where the colony is"
(fighters.md): they don't see the colonists until they are in sight, but they head for them.

## The squad (morale)

Each squad thinks once a real second (`squadThinkEvery`, 30 steps):

1. **Rout** (RimWorld's rule, recalled): when half its pawns (`fleeLostFraction`) are downed, dead or
   gone, with the wounded counted as part lost (ours, from the F7 soak: an able pawn counts as
   (1 - pain) x Moving, at most 1, so a squad of hurt pawns that are all still on their feet adds up
   to less and runs too), or when its time is up (`giveUpHours`, RimWorld's 26,000 to 38,000 ticks: 10.4 to 15.2 game
   hours), it runs. Every member that can still walk gets `FightMode::Flee`: no more looking or
   shooting, just the nearest edge cell it can reach. At the edge it **leaves the map** with its gear
   (`PawnLeftMap`, then `ThingDestroyed`). Downed raiders stay where they fell.
   **Cornered** (sneed, [real-time-combat.md](real-time-combat.md)): a running raider that can reach no map edge
   ("walled in"), or that an enemy hurts from within `caughtRange` (4 m, ours: "caught"), turns and fights to the death
   (`Raider::cornered`, `RaidRules` `fightWhenCaught`, `PawnAction` `Cornered`): Fight mode, advancing, never routed
   again and never leaving at the edge. One carrying loot keeps running. Shot from afar, a routed raider keeps running.
2. Otherwise **strength** decides: its able members' strength against the strength of the enemies its
   members know of. A pawn's strength is its health ((1 - pain) x Moving), times 1 with a gun (0.3
   without), times 1 + half its armor's sharp rating. At least as strong (`advanceRatio` 1):
   **Advance** (fighters advance). At least half as strong (`holdRatio`): **Hold** (they stop advancing
   and trade shots from cover). Weaker: **FallBack** (every member falls back, `Fighter::retreat`).
   A margin of 25% (`hysteresis`) favours the state it is in, so it doesn't flip at a threshold.
3. **Target**: the colony's pawn nearest the squad. The goal moves only when that pawn is over 8 m
   from the old target, so raiders don't stop and ask for a new path every second.

The strength rule is ours: RimWorld's raids only count losses. A squad with no member left standing
on the map is over and leaves `RaidSystem::state().squads`.

## The alarm and defense roles

Every half real second (`alarmThinkEvery`, 15 steps) the alarm looks for **enemies**: another
faction's pawns on the map that can act and aren't fleeing. One is **spotted** when a colony fighter
knows of it or one of the colony's pawns sees it within 60 m (line of sight from standing eyes, as
fighters see). Spotting one **sounds the alarm** by itself; the middle of the colony's buildings
(else of its colonists) becomes **home**, and the middle of the spotted enemies the **threat**. The map's own buildings
are not the colony's: ruin walls and steam geysers (`mapFeature` in their defs) and brood mounds don't count
(`RaidSystem::colonyMiddle`). Before, a ruin across the map put home up to 60 m from the barracks in the year run. A colonist on a
Berserk break counts as an enemy too ([mental-breaks.md](mental-breaks.md)).

**Strays call up only those near them** (ours; RimWorld has no automatic alarm). When every spotted enemy is an animal or a roused guard of
an old place, only colonists within `sightRange` (60 m) of one are called up; the rest work on. One scout in sight of a temple's guards
kept 98 of 123 people on the line for a day (soak). Whoever would only run from an
animal (see "Unarmed colonists run"), and whoever is on its way to somebody hurt, is called up only once it is within `keepWorkingRadius`
(20 m), and let go again beyond 60 m: one beetle left in the lair kept the helpers away until four people had bled to death (soak). Raiders, and an alarm the player sounds, still call everybody.

While the alarm is on, every colonist that isn't drafted or controlled by the player does what its
`DefensePlan` says (`SetDefenseRoleCommand`; none is a Defender):

| Role | What it does |
| --- | --- |
| **Defender** | Its job ends and it becomes a fighter (`defending`). With a **defense spot** it holds that spot, choosing cover within 3 m. Without one it goes to **the line**: a point 15 m (`defenseLine`, at most half way) from home toward the threat, pulled back home until it is 20 m from every brood mound, choosing cover within 10 m of it; the line moves when the threat has moved it over 6 m. **Once it knows of an enemy it leaves the line** and fights like any fighter (cover, range, falling back), so an enemy out of range of the line can't shoot it from afar; with no enemy known again it goes back to the line. |
| **Shelter** | Goes to the shelter room (`MarkShelterCommand`) and stays there, each in its own cell; with no shelter marked, the nearest roofed cell; with none, 25 m away from the threat (or from the nearest danger). Never a cell within 20 m of an enemy or a brood mound (`shelterDanger`, ours): overhead mountain counts as indoors and infestations come up under it. It never shoots. **It keeps moving while chased:** at each alarm check, an enemy fighter aiming at it, or one within `shelterDanger` that can see it, makes it pick a new place: a safe roofed cell if there is one, else 25 m straight away from that enemy (in the year run raiders walked through the base to unarmed colonists waiting in the open and shot them where they stood). |
| **Keep working** | Works on, until a spotted enemy comes within 20 m (`keepWorkingRadius`); then it defends itself where it is, until the alarm stops. |
| **Medic**, **Firefighter** | F10, [field-care.md](field-care.md): only Doctor or Firefighter work, on targets out of the enemies' sight, else waiting behind the line; fights only when an enemy comes within 8 m. |

**Unarmed colonists run.** A colonist with no defense plan of its own and no weapon in its hands (`Gear::weapon`
empty) is a Shelter, not a Defender, like RimWorld's default of fleeing when unarmed: it would otherwise punch a
wolf with its fists (found by the year run, `colony-scenario.md`). The moment it carries a weapon it defends.
A colonist the player gave a plan (`SetDefenseRoleCommand`) does what the plan says, armed or not.

**Out of sight for hours.** An alarm nobody sounded by hand also ends when no enemy has been seen for 2 game hours
(`alarmUnseenHours`, ours); it sounds again as soon as one is. Three mad monkeys that stood in a far corner of the map kept
a colony at its posts for a day, until it dropped from exhaustion (soak run, tropical swamp seed 6, day 13).

The alarm **stops by itself** when no enemy is left on the map that can still fight (all dead, downed
or fleeing), and everyone it called up goes back to work. One the player sounded
(`SoundAlarmCommand{true}`) stays on until the player stops it; stopping it while enemies are about
keeps it from sounding again by itself until they are gone.

**Hunger beats the alarm (C25).** A colonist whose food is under `alarmEatBelow` (NeedRules
`food.ravenousBelow`, 0.125) is let off: the alarm stands it down (`RaidSystem::excusedToEat`), a Medic or Firefighter
leaves its duty, and it goes to eat; once fed it is called up again at the next check. In the year run an infestation
kept the alarm on for days and the colonists starved at their posts. RimWorld has no automatic alarm, so this is ours.
Not while an enemy that can see it stands within `keepWorkingRadius` (20 m): then it fights on hungry (the eighth year
pass found colonists eating while a raider shot them from 1 to 6 m).

**So does being dead tired.** With no rest left (`alarmSleepBelow`, 0.001) it is let off to sleep in the same way, and
isn't called back before it has `alarmSleptEnough` (0.3, ours).

**The sick stay in bed (C25 ninth pass).** A colonist on a bed rest job (`BedRest`: getting over an illness or wounds) when
the alarm sounds is not called up; it stays in bed, as a player leaves the sick undrafted. In the year run a raid two days
after plague and malaria called the sick out of bed, and eight died fighting at a fraction of their strength. One already
called up stays in the fight.

**Drafting a called-up colonist** hands it to the player where it stands; undrafting it gives it back
to the alarm at the next check while the alarm is on.

## Snapshot, saves, hash

- **Snapshot**: `alarm`, `alarmManual` and `squads` (id, faction, state, members, started, target);
  per pawn `defenseRole` (colonists), `defending`, `sheltering`, `fleeing` and `squad` (raiders).
  The overseer view (U8) can show the alarm button and roles, U11 can show routs.
- **Events**: `RaidArrived`, `SquadChanged`, `AlarmChanged`, `PawnLeftMap` (bridge.md).
- **Saves** (section `raids`, and `fighters` 2): the whole `RaidState`, `Raider` and `DefensePlan` components and the new
  fighter fields. A raid goes on the same after a save and load (test).
- All of it is in `Sim::stateHash`; the four commands are in replays.

## Numbers

RimWorld's (wiki, Raid points): the wealth and per-colonist curves, threat scale, days-passed
factor, minimum and maximum points; combat power and the gunner kinds' guns and headgear chances
(wiki pawn kind pages). Recalled, not verified: the rout share (half), the give-up time and the
straight line of the days-passed factor between day 10 and 40. Ours: everything about strength,
morale thresholds, the alarm, the line, roles and timings (`RaidRules`, all marked in the def).

## What a raid looks like now

`simrun --seed 1 --size 256 --days 0.25 --start Crashlanded --raid 300 --armed` (the six colonists with
assault rifles against 300 points of pirates, 4 or 5 of them, on open ground): the raiders walk in,
the alarm sounds when they are seen 12 to 26 game minutes later, the fight runs from a few minutes
to a few game hours, and in most seeds the raid routs after losing half its pawns and the rest run
off the map. On open ground with no cover the shooting is slow and both sides lose people: crouched
pawns in the open are hit about 1 shot in 100 at 20 to 30 m in these fights, and downed colonists
bleed out because nobody rescues or tends them yet. F7 measures and tunes this over many seeds.

## Strategies

How a raid comes (walking in, drop pods, at night) and what it goes for (the colony, a wall to dig
through, loose items, downed colonists) is F12's: [raid-strategies.md](raid-strategies.md).

## On screen

Roles, posts and the shelter room are set in the Defence window (Assign tab): [defence-screen.md](defence-screen.md).

## Not done yet

- The narrator sending raids by itself, raid warnings and other strategies (siege, sappers, drop
  pods, kidnapping and stealing); RimWorld's `PawnGroupMaker` subtleties (the most expensive pawn
  limited by the points).
- Adaptation (the factor stays at 0.8), market values for guns, apparel and buildings.
- Fallback lines and using the F3 threat map to choose the safe side. (Medic and Firefighter roles and dragging the
  downed to cover came with F10, [field-care.md](field-care.md).)
- Market values for guns, apparel and buildings.
- Medic and Firefighter roles (with medicine and fire, Stage 2), rescuing the downed, fallback lines
  and using the F3 threat map to choose the safe side.
- Raiders don't yet use squad-level tactics like flanking; each fighter picks its own cover.
