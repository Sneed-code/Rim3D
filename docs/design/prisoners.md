# Prisoners

Code: `ColonySim/Prisoners.h`, `Private/Prisoners.cpp` (the component, the numbers, capture, talks, recruiting, release),
`Private/PrisonerJobs.cpp` (the Warden scanners, the three jobs, a prisoner's day). Tests: `Tests/PrisonerTests.cpp`.
Task C22. Data: `Rules/PrisonerRules`, `Thoughts/Thoughts3.json`, the Warden work type's `tasks`.

A downed enemy is carried to a prison bed by a warden and becomes a prisoner. Wardens feed it and talk to it; what the
talk does is the prisoner's mode: wear its resistance down, recruit it once the resistance is gone, or set it free.

## Prison beds

`SetPrisonBedCommand{bed, on}` marks a bed (`PrisonBed` on the building) as a prison bed. Prison beds are for prisoners and
nobody else: `findBed` and `findPatientBed` skip them for everyone who is not a prisoner and skip every other bed for a
prisoner, and `assignBed` refuses the wrong pairing. A bed with a colonist in it can't be marked, and one with a prisoner in
it can't be unmarked. A prison cell is whatever room the bed is in, and **it must be fully enclosed**, as in RimWorld:
`PrisonerSystem::cellEnclosed` is true when the cell is in a room that is not the outdoors (walls and doors all round, roofed
over every cell; a door counts as closed). `findPrisonBed` skips every bed that fails this, so a downed enemy is not carried
into an open yard. Marking a bed is allowed anywhere (the cell may be built later). Nothing happens to a prisoner already
inside if a wall is later knocked out. Prisoners never leave their cell on their own, because nothing sends them anywhere: they sleep, rest
and stand.

## Capture

`CapturePrisoners` (Warden): a downed enemy (`PrisonerSystem::capturable`: alive, downed, on the map, another side than the
player's and than the wild animals, no animal) goes to the nearest free prison bed (`findPrisonBed`). The job is the Rescue
job's steps (`JobType::CapturePrisoner`: walk, lift, carry, lay), so the enemy's position follows the warden's. **A warden
leaves it alone while an able enemy is within `captureSafeRadius` (25 m) of it** (ours; RimWorld wardens would walk into the
fight). Raiders must be downed first, as in RimWorld; nothing is arrested.

`PrisonerSystem::imprison` at the end of the lay-down: the enemy's weapons go on the floor of the cell, it stops fighting
(`FighterSystem::standDown`) and leaves its raid squad (`RaidSystem::forget`, the `Raider` component goes), it becomes a worker
with needs (food, rest, a standard schedule) but with no Work tab row, the bed becomes its own, and a `Prisoner` component
holds its mode, resistance and the times. It keeps its `Faction` (so a recruit or a release knows where it came from, and its
old side is still its side). Event `PrisonerCaptured`.

**Nobody shoots a prisoner**: fighters (`PawnInfo::animal`), turrets and the alarm treat a pawn with `Prisoner` as nobody's
enemy; raid squads don't count it.

## Arrest

`ArrestCommand{pawn, on}` orders a colonist or a visitor arrested (`on` false cancels it). It works on a pawn of the player's side
that is not the protagonist, not the pawn the player is walking, no animal and no prisoner, and on a visitor or trader of a faction
(`Visitor`, C23) (`PrisonerSystem::arrestable`); raiders are refused (a raider has to be downed and captured), and so are wild men. The pawn gets an `ArrestOrder`. The same `CapturePrisoners`
scanner then sends a warden (`carryable` = a downed enemy, or an arrest order), with the same Rescue-job steps and the same
free, closed prison bed. When the warden lifts the pawn (`PrisonerSystem::seize`) its own job ends, it stands down and the job
system leaves it alone (`ArrestOrder::by` is the warden carrying it) until the lay-down; if the warden drops the job, the next
15 s check frees it. At the lay-down it becomes a prisoner as in Capture, with event `PrisonerCaptured` (`message` "arrested").
A prisoner of the player's own side starts with **resistance 0 and mode NoInteraction** (it stays locked up until the player
says otherwise), cannot be set to ReduceResistance or AttemptRecruit, and on `Release` goes back to work (its Work tab row
returns) instead of walking off the map. `Execute` works on it as on any innocent prisoner. **Nothing here makes a colonist
resist or break out**, and there is no "was imprisoned" thought beyond `Captured` and `Captive`.

**A visitor arrested.** When the warden lifts a visitor (`seize`), `TradeSystem::noteArrested` takes it out of its visit and
turns its faction hostile at once: goodwill drops to `hostileAtOrBelow` (-75), as RimWorld's `Faction.Notify_MemberCaptured`
makes a faction hostile when the player captures one of its people; the rest of its visit then leaves (`sendAwayIfHostile`). It
keeps its `Visitor` part while it is carried, so turrets and fighters leave it alone, and loses it at the lay-down. It becomes an
ordinary prisoner of its faction (rolled resistance, can be recruited, released or executed). If the player cancels the arrest
after the seizing, it is no visitor any more and walks off the map (`PrisonerSystem::letGo`). Tests in `PrisonerTests`.

## Feeding and rest

A prisoner thinks only in `JobSystem::stepPrisoner`: sleep in its prison bed when tired (the schedule's Sleep hours as for a
colonist), lie in it while a wound is healing (`BedRest`), else wait. It **never looks for food**: `FeedPrisoners` sends a warden
with the best food the prisoner may eat (`findFoodForPrisoner`, the choice a hungry colonist makes for itself) when its food
is under `feedBelow` (0.3). `JobType::FeedPrisoner`: pick the food up, walk to the prisoner, hand it over (`feedWorkSeconds` 120,
`PawnAction::FeedPawn`); its food rises by the nutrition, `PawnAte` (`message` "fed", so no table thought). Doctors tend
prisoners (`medicalColonist`) and carry a downed prisoner to its prison bed (`needsRescue`).

## Talks

`ChatWithPrisoners` (Warden): a prisoner is due when its mode wants a talk, `chatIntervalSeconds` have passed since the last
(`Prisoner::nextChat`), it is not downed, and (Reduce Resistance) its resistance is above 0. `JobType::WardenInteract`: walk up,
talk for `chatWorkSeconds` (360, longer for a warden who can't talk well), then `PrisonerSystem::interact`. The warden gets
`chatXp` of Social.

| Mode | What a talk does |
| --- | --- |
| NoInteraction | nobody talks to it |
| ReduceResistance | resistance falls by one talk's worth, down to 0, then nobody talks to it |
| AttemptRecruit | the same; at resistance 0 each talk tries to recruit it |
| Release | the next talk sets it free (only if it can walk) |

`SetPrisonerModeCommand{pawn, mode}` sets it; a new prisoner is on ReduceResistance.

```
reduction = resistancePerChat (1.0) x opinion factor (1 until C20) x mood factor x negotiation
mood factor: 0.2 at mood 0, 1.0 at 50, 1.5 at 100 (read in between)
negotiation: (0.5 + 0.05 x Social level) x the Talking capacity           (ours)
start resistance: a random 5 to 9 (the wiki's Warrior example)
recruit chance: 0.5 x the mood factor, between 5% and 95%                 (ours)
```

RimWorld's wiki gives the first line and the mood factors; "every several hours" for the interval, the recruit chance and the
negotiation formula are ours (6 game hours; see `PrisonerRules.json`, `ours`). The roll for a recruit attempt comes from the
second and the two pawns, not the shared stream. Events `PrisonerChatted` (`message` "reduced" or "recruit failed", `amount` the
resistance left).

## Recruit, release, prison break

`recruit`: the prisoner's side becomes the player's (`FighterSystem::setFaction`), it gets a default Work tab row, its bed is let
go; event `PrisonerRecruited`. `release`: it stops being a prisoner, becomes a fleeing fighter heading for the nearest reachable
map edge and leaves the map there (`PrisonerSystem::step` finds fleeing pawns of another side with no raid squad at the edge and
calls `RaidSystem::leaveMap`); event `PrisonerReleased`. RimWorld's wardens escort the prisoner out and release gives goodwill
with its faction; **neither is here** (goodwill waits for C23).

**The prison break hook for T3**: `PrisonerSystem::breakOut(why)` frees every prisoner who can walk the way a release does
(they run for the edge; RimWorld's escapees fight) and sends a `PrisonBreak` event with `count`. `prisoners()` and `count()`
say who and how many there are. The `PrisonBreak` incident def has `needsPrisoners`.

## Executions

`SetPrisonerModeCommand{pawn, "Execute"}` marks a prisoner for execution (a fifth mode). The Warden work type's
`ChatWithPrisoners` offers it like a talk; the warden walks up, works `executeWorkSeconds` (60, **ours**; RimWorld's is
instant), and `PrisonerSystem::execute` kills it at once (`DeathCause::Executed`). A downed prisoner can be executed. The
prisoner stops being a prisoner and its bed is free. Switch the mode back before the cut and nothing happens. The warden gets
no Social experience.

**Guilty or not** (RimWorld wiki: guilty if it harmed the colony in the past 24 hours): a prisoner captured out of a raid
(it carried `Raider`) has `Prisoner::guiltyUntil` = capture time + `guiltyHours` (24); anyone else was only caught and is
innocent. `PrisonerSystem::guilty`. Ours: there is no "harmed the colony" record, so a raider counts as guilty until a day
after the capture.

Event `PrisonerExecuted` (`thing` the prisoner, `target` the warden, `message` "guilty" or "innocent") comes before the
death. Every living colonist except Psychopath, Bloodlust and Cannibal ones remembers it: `KnowPrisonerExecutedGuilty` (-2,
6 days) or `KnowPrisonerExecuted` (-5, 6 days) (RimWorld wiki, Thoughts/Memory Death); for an arrested colonist of the
colony's own these are `KnowColonistExecutedGuilty` and `KnowColonistExecuted` ("colonist executed"), the same numbers on the wiki. The wiki has no faction goodwill loss
for an execution; ours is a house rule: `execute` calls `TradeSystem::noteExecuted`, -10 with the prisoner's faction (`trade.md`).

## Organ harvesting

The surgery `HarvestOrgan` (`surgery.md`) calls `PrisonerSystem::noteOrganHarvested(victim, surgeon, part)` when it works. It
raises `OrganHarvested` (`message` "colonist" for one of ours, "prisoner" for anyone else), the operation
that takes a healthy organ from a living pawn (not a prosthetic). The colony's moods are in (RimWorld wiki): the victim, if
a colonist, gets `MyOrganHarvested` (-30, 8 days); other colonists get `KnowColonistOrganHarvested` (-6, 6 days; not
Psychopath or Bloodlust) for a colonist victim, or `KnowGuestOrganHarvested` (-6, 6 days; not Psychopath, Bloodlust or
Cannibal) for anyone else; a Bloodlust colonist gets `BloodlustOrganHarvested` (+4, 4 days) instead. The wiki's two pages
disagree on the stranger's thought (-5 for 8 days against -6 for 6); the second is used. Tests `ExecutionTests`.

## Thoughts

`Thoughts3.json`, all ours (RimWorld's prisoner thoughts are mostly about colonists): `Captive` (-3 while a prisoner, a situation
set by `addSituation("isPrisoner")`), `Captured` (-5 for 3 days), `WardenTalk` (+2 for a day after a talk). The prisoner's mood
feeds the two mood factors above.

## Slaves

Slavery as in RimWorld's Ideology (sneed, 2026-11-19). Code: `Prisoners.h`, `Prisoners.cpp` (Slaves), the suppression talk in
`PrisonerJobs.cpp`. Tests: `Tests/SlaveTests.cpp`. Numbers: `PrisonerRules` `slaves` (each marked wiki or ours).

- **Will.** A captured prisoner of another side gets a will of 1 to 3 (ours; the wiki says only that it starts much lower
  than resistance), rolled from the pawn and the second so older recordings play as before. Two more modes:
  `Enslave` (each talk lowers the will by the resistance formula; once it is 0 the next talk enslaves) and `ReduceWill`
  (lowers it to 0 and stops). The modes come after `Execute` in `PrisonerMode`, so the numbers the UI uses for the first five
  stay the same.
- **A slave** (`Slave` component) is on the player's side and works, but can't do Warden, Hunting, Art or Research (work
  tags Social, Violent, Artistic, Intellectual are off and can't be turned on), works at 85% speed (`JobSystem::workFactor`)
  and can't be drafted. It remembers the side it was taken from.
- **Suppression** starts at 50% (ours) and falls by itself, asleep too: 20% a day from 30%, 10% from 15%, 5% below (wiki).
  A warden suppresses a slave under 70% (ours), at most every 3 hours (ours), in a 259 s talk (the wiki's 180 ticks): it
  rises by (0.08 + 0.02 x Social) x Talking (fitted to the wiki's Social 10 = 28%) times a factor of 2 at 0%, 1 at 50% and 0.5
  at 100% (only the 2x is the wiki's). Event `SlaveSuppressed`.
- **Rebellion.** Every 15 s each awake slave who can walk rolls against a mean time of 45 days divided by the wiki's factors:
  suppression (5x at 0%, 1.5x at 33%, 1x at 50%, 0.25x at 100%), slave count (1x for one, 0.75 for two, 0.5 for five, 0.3 for
  ten, 0.2 for twenty), mood (1.5x at 0, 1 at 50, 0.8 at 100) and 20x when no free colonist able to stand is on the map. When one
  rises, every slave who can walk does: each goes back to its old side and runs for the map edge (`SlaveRebellion`). The wiki's
  moving, room-edge and weapon factors are not modelled.
- **Freeing.** `SetPrisonerModeCommand` on a slave takes `Emancipate` (it becomes a free colonist with its full work) or
  `Release` (it goes back to its side and walks off the map). `SlaveEmancipated`, `PrisonerReleased` "slave".
- **Snapshot:** `ThingView::will`, `slave`, `suppression`. **Save:** section `prisoners` version 4 adds `will` and the `slave` part.
- **Buying and selling:** `slave-market.md`.
- Not here: slave collars and body straps (suppression gear), the slave mood bonus and the "shares a bedroom with a slave" thought,
  the Slavery precept, goodwill for emancipating, slaves fighting in a rebellion (they only run), melee suppression.

## Save

Section `prisoners` (version 2 adds `guiltyUntil`, version 3 the `arrest` part): the `prisoner` part of every prisoner (mode,
resistance, `capturedAt`, `nextChat`), the `prisonBed` part of every marked bed and the `arrest` part (`ArrestOrder::by`) of
every pawn ordered arrested. The jobs are saved in the job (`JobType` check now ends at `WardenInteract`; the three
jobs reuse `thing`, `site`, `chair`, `cell`, `count`). Commands `SetPrisonerMode`, `SetPrisonBed` and `Arrest` by name.

## Not here

A "was imprisoned" thought of its own, colonists who resist arrest, the rest of an arrested visitor's group turning on the colony (here they just leave),
euthanasia, the "innocent prisoner died" thought, wardens escorting a freed prisoner out, goodwill from a release, prisoners eating from a dispenser or
food lying in their cell, the warden's opinion in the resistance formula and prisoner traits (C20), the prisoner tab in the
panels (U18), prisoners breaking out by themselves (T3 calls `breakOut`), a prisoner's mental breaks (C19).

## Resisting arrest (sneed 2026-12-05)

When the warden lifts a pawn on its feet for an arrest it rolls RimWorld's Arrest Success Chance: `arrestSuccessBase` 60%
plus `arrestSuccessPerLevel` 7.5% per Social level of the warden, 60% to 100% (wiki). On a failure the order is off and an
`ArrestResisted` event goes out: a colonist goes berserk, a visitor breaks free (its faction takes it as an arrest) and
leaves. Drafted colonists can be told to arrest someone themselves (fighters.md "Drafted orders").
