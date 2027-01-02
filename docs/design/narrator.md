# Narrator, incidents and threat points

Code: `ColonySim/Narrator.h`, `Private/Narrator.cpp`; colony wealth and raid points in `Raids.cpp`
(`colonyWealth`, `threatPoints`). Tests: `Tests/NarratorTests.cpp`; `simrun --narrator NAME`
(CTest `simrun_narrator`). Data: D10's `Narrators/`, `Difficulties/`, `Incidents/` and
`Rules/NarratorRules.json` ([narrator-data.md](narrator-data.md)), F6's `Rules/RaidRules.json`.
Task T1.

The **narrator** decides when something happens to the colony, as RimWorld's storyteller does.
Orrin is RimWorld's Cassandra (a steady build-up), Maren is Phoebe (long calm spells), Jinx is
Randy (anything at any time). The player picks one and a **difficulty** at game start.

## On and off

The narrator is **off** until a `SetNarratorCommand{narrator, difficulty}` picks one (`""` turns it
off again; an empty difficulty keeps the current one, Strive to survive by default). U20 sends it from
the new-game screen; `simrun --narrator Orrin [--difficulty LosingIsFun]` sends it at the first step.
Being off by default keeps every test, scenario and old save free of raids they never asked for.
Changing narrator throws away the old one's waits; the new one draws its own at its next check.

## When things happen

sneed 2026-12-23: **a hostile event about every two days, a friendly one daily, and never two things at once.** Numbers: `pace` in
`Rules/NarratorRules.json`. (Until then the narrators followed RimWorld's mean times and threat cycles.)

Two clocks run, one for hostile events (raids, packs, mad animals, diseases, incidents with a negative letter) and one for friendly ones (the
rest: traders, visitors, wanderers, nature). The narrator looks at them every 24 game minutes. When one runs out, one event of that
side comes and a new wait is drawn: `hostileDays` 2 or `friendlyDays` 1, times the narrator's own `pace` (Orrin steady, +-25%; Maren
hostile ones half as rare again, +-40%; Jinx no rhythm, +-90%). If nothing of that side can happen, it looks again 6 hours later.

**Which event**: by weight. How the categories weigh against each other is still RimWorld's: a category's rate is 1 / `mtbDays` (big threats of Orrin
and Maren: what their `threatCycle` comes to), diseases by the **biome's** `diseaseMtbDays` and the difficulty's `diseaseFrequency`, and
which disease by the biome's `diseases`. No big threat before `firstThreatDay` (Orrin 11, Maren 13); the first raid has its own days (difficulty.md).

**Monsters have a pot of their own** (sneed 2027-01-01): category `Monster`, every Incidents def with a `haunt` or `rift`. While they shared the big threats'
pot, 40 of them left only 2 raids in the first 60 days where there had been 7. Now:

- Their rate is `mtbDays.Monster` of the narrator (Orrin and Jinx 18, Maren 27), from `firstThreatDay` on.
- It comes off bad luck (weather, sickness, mad animals), never off big threats, so raids come as often as if there were no monsters.
- One that couldn't come now (too few points, not its hours, no water: `ready`) is not in the draw at all.
- The hostile clock is the same, so there is no more trouble altogether.

Jinx's roll never takes a monster below its `minPoints` once the colony has reached them. A new monster only adds variety, not more attacks.

### Quest offers have a clock of their own

`QuestOffer` is never drawn with the other events: a third clock (`pace.offerDays` 1.5, varied like the others, `offerLeft`) brings one every day and a
half, 40 in 60 days, and takes nothing from traders, visitors and luck. It runs while the main character is away or on a quest, since an offer is only
word from outside, and waits while the colony is attacked. With 6 offers waiting it looks again 6 hours later. Sliders: `offers.chance` (how often),
`offers.gapDays`, `offers.firstDay`, `offers.maxWaiting`.

### One thing at a time

Both clocks stand still while (`Sim::eventsHeld`):

- a raid is on the colony's map (`homeAttacked`);
- anything else is after the colony (`homeFought`): a monster, a mad pack or a mad animal, roused insects, Remnant machines walking in or a woken
  cluster that attacks. Not: a cluster asleep or at its post, calm insects in their mound, what lies in wait, whoever is on the way out;
- the main character is away: on another map, in a caravan or flying;
- a quest is under way at its place, or a quest's own raid is due within 6 hours.

**A fight that is no raid holds events for 36 hours at most** (`fightHoldHours`), so something stuck behind a wall, or a mound beside a corridor,
can't stop them for good. 4 hours without one (`fightLullHours`) and the next counts from its own start. Raids have no such limit: they end by
themselves. A quest may still be started by hand during such a fight, not during a raid.

An event counts as under way for at least 4 hours (friendly: 1): the clocks run on, but nothing else starts.

**A quest begins at its place**: accepting it holds nothing. It is under way once somebody of the colony is within 15 m of the place (or on its
map), until an hour after they left. **"Start now"** (`QuestCommand "start"`) puts it under way from anywhere; a quest whose raid comes to the
colony sends it at once. Refused while the colony is under attack or another quest is under way. However it began, a quest holds events for 36
hours at most, and can do so again a day later, so nobody hides from raids by camping at a wreck.

**A quest place reached during an attack on the colony** stays asleep (no guards wake) until the attack is over, unless somebody walks right in. A
quest's raids (refugees, defend, the traveller's two raiders, what errands leave behind) wait while anything is under way, and their deadline with them.

**What was held off builds up**: the clocks then tick faster, up to `overhang` 50% after 2 days held, until the lost time is caught up. After
whatever held them, nothing hostile starts for `breatherHours` 8.

**Sliders** (Settings > Difficulty, "When things happen" and "How likely each event is"): `events.hostileRate`, `events.friendlyRate`
(1 = the above, 0 = none), `events.overhang`, `events.breatherHours`, and `incident.<defName>` for every incident with a `baseChance`.

An event made by hand (`FireIncidentCommand`, the developer menu) skips all of this. The Events window (L) shows when the next ones are due or
what holds them.

One **incident** is picked by weight among those that can happen now:

- the day is at least its `earliestDay`, and `cooldownDays` have passed since it last happened;
- the colony has at least `minColonists` living colonists;
- something can carry it out: it has a **worker** (below).

Its weight is `baseChance`, times the **population factor** for incidents marked `populationScaled`
(wanderers, crashed survivors): the wiki's population-intent curve by colonists (8 with none, 1 at
five, 0.4 at nine, below 0 from twelve), faded in over the first ten days from a neutral 1
(`populationIntentByDay`; our reading of "fades in"), never below `minIncidentChanceFactor` (0.05;
Jinx 0.2). A worker that says it can't after all (no hostile faction, no way in) is dropped and
another drawn. With none left the clock looks again later.

## Threat points

A threat's points are the colony's raid points (F6, [raids.md](raids.md)) times the difficulty's
`threatScale` (Peaceful 0.1 to Losing is fun 2.2) and the narrator's `pointsFactor` (Maren 0.85),
times the incident's `points.factor` and capped by its `points.max`, kept between RaidRules'
35 and 10,000. Jinx also scales each threat by a random 0.5 to 1.5.

The raid points themselves follow the wiki's "Raid points" page: **colony wealth** is items on the
map and carried by the player's pawns, plus the player's own pawns (colonists and tame animals, T1:
"creatures count in full"), at their market value, plus buildings at half theirs. How they make
raid points is ours since 2026-12-23: [difficulty.md](difficulty.md). Adaptation only ever makes events easier.

**Adaptation** (`RaidSystem::thinkAdaptation`, `adaptationFactor`) follows the wiki. The colony has
*AdaptDays*, starting at 0 (factor 0.8) and kept between -60 and 100. Every 12 hours they grow
(3 a day below 0, 1 from 0, 0.5 from 60, 0.25 from 120, each times the difficulty's
`adaptationGrowth`), but never above 0 in the first 30 days. Each colonist who goes down costs 8 days
(6 with 2 or 3 colonists, 5 with 11, 3.5 with 20) and each who dies costs 30 (20 at 20 colonists); the
colony's books are checked every 5 game seconds, so a colonist counts once per going down, and a
newcomer already down costs nothing. The factor is the wiki's curve of AdaptDays (-30: 0.4, 0: 0.8,
30: 1.0, 60: 1.2, 120: 1.6, 180: 2.0), blended with 1 by the difficulty's `adaptationImpact` (Losing
is fun 0.4 gives 0.75 to 1.19). The narrator hands the difficulty's two numbers to the raid system
when a narrator is picked or a save loads. The wiki's growth table is unclear on per check or per
day; we took per day (unverified, in `RaidRules.json`). Saved in `raids` 2.

## Incidents and workers

An incident happens through its worker, set by name with `NarratorSystem::setWorker(name, fn)`.
The worker gets an `IncidentFiring` (name, points, whether a dev command forced it), does the thing,
fills in the letter's text and place, and returns true; or returns false with a reason, having
changed nothing. Incidents without a worker never come. The event tasks add theirs (T2 good news and
nature, T3 trouble, C23 visitors and traders).

**The raid (`RaidEnemy`) is the first**, built in: it picks at random a faction that is always the
colony's enemy (`permanentEnemy`), can raid and has pawn kinds (now the Pirates and the savage
clan), and starts F6's raid with the points, at a random edge. Goodwill (C23) will let others turn
hostile.

`FireIncidentCommand{incident, points}` makes an incident happen now whatever its timing (points 0:
the colony's), for testing and for U20's debug menu. It works with the narrator off, and fails
in plain words for an unknown incident or one with no worker ("nothing can make a aurora happen yet").

## Letters

What happens without the narrator (a mental break, a kidnapping) sends its letters through `letters.md`.

Each incident that happens sends a **`Letter` event**: `def` the Incidents def, `message` the letter's
text ("Raid: 2 raiders from the pirates have come to attack the colony."), `count` its `LetterKind`
(ThreatBig red, NegativeEvent orange, NeutralEvent grey, PositiveEvent blue: the incident's `letter`),
`amount` the threat points, `cell` where it happened if it has a place (the raid's entry: the
jump-to button), `squad` a raid's squad. U20 shows them; U8's log can list them too.

The snapshot's `narrator` has the narrator and difficulty (invalid while off), the wealth and threat
points as of the last check, and the incidents so far.

## On screen

sneed (2026-12-01): `ULettersSubsystem` shows each letter as a banner across the top for 6 s in its colour, then as a tab
in a stack at the right edge (newest on top, 8 shown; hover for the text, right-click to put it away). **L** (rebindable,
"EventsWindow") opens the **Events** window: the narrator and difficulty, the colony wealth and threat points (what the
next threat is scaled to), RaidSystem's adaptation days, when the next events are due or what holds them, the spells in force, the last 10
letters, and a button per Incidents def that fires it now (`FireIncidentCommand`, points 0 = the colony's own). The
letters list is not saved: a load starts it empty.

**Scaling** already follows the colony: threat points come from wealth (items, buildings, and weapons and armour on
colonists) and colonist count by RimWorld's curves, times days passed, adaptation and the difficulty; each raid, pack or
machine cluster buys its members by `combatPower` with those points (see "Threat points").

## Saved

Section `narrator` (version 2, [saves.md](saves.md)): the narrator and difficulty by name, its random
stream, the two clocks, the time held off and the breather, the last time each incident
happened (for cooldowns), the count, and the last wealth and points. A save from before T1 loads with
the narrator off. It is all in `Sim::stateHash`.

## Not yet

Peaceful turning big
threats off (the data has only its 0.1 threat scale); the difficulty's `infestationRate` (for T3's
infestation); goodwill-hostile factions (C23); letters kept in a list after loading (the events are
the letters for now). The chances, days and cooldowns are D10's recalled numbers: tune them with
`tuning.json`.
