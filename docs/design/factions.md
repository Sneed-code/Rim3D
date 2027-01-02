# Factions: who is out there, and what they want

sneed, 2026-12-23. Everything here is data in `data/defs/Factions/Factions.json` unless another file is named.

## Reputation

-100 to 100 (`Rules/FactionRules`). A friendly faction starts at **10**, at **50** it is an ally, at **-50** it is at war with the colony.

- What was earned stays. A grudge fades by 0.2 a day back toward the faction's start, but never ends a war by itself: gifts, quests and released
  prisoners do.
- **Striking a faction's people** (guests at home, or a town being visited): two stray shots in 6 hours are forgiven; more, or an ordered attack, makes the
  people **on that map** fight back for a day after the last hit, and costs 20 (5 more for each hour it goes on). Reputation at -50 makes it a real war.
- **The Concord** (`neverHostile`) can't be made an enemy for now. Strike its people and the guards there hit back hard, and up to three more squads come to
  that place, an hour apart (`justice`). At -50 it stops visiting and trading.
- **Armed company in Thalassa** while the main quest's seventh chapter runs (sneed 2027-01-01, "at least atm"): a warning, then the guards shoot. Reputation stays as it is, but for **1 off for
  each of theirs killed**. Numbers: `company` in `Quests/Story.json` ([story.md](story.md) "In the city").
- **Survivor colonies** have no reputation (`noReputation`). They defend themselves when struck and forget it after a day.
- **Always enemies** (`permanentEnemy`) stay at -100.

## Who there is

Tech is what they carry, strength is something else: `troops` gives skill, quality of gear, `nerve` (the share lost before they run) and `cost` (how much of a
raid's budget one of them takes). `tactics` 0 just comes at you, 1 uses memory and regroups, 2 also sends scouts.

| Faction | Tech | Start | Strength |
| --- | --- | --- | --- |
| Gentle clan (`ClanGentle`) | tribal | 10 | skilled, good simple weapons |
| Vale Wardens (`ValeWardens`) | medieval | 10 | well drilled, shields, horses |
| Fray Compact (`FrayCompact`) | industrial | 10 | guns, but untrained militia with poor ones; cheap, so many |
| The Seven Shores (`SevenShores`, Thalassa's people) | modern | 0 | solid professionals |
| The Concord (`Concord`) | spacer, the only one | 0 | the best there is |
| The Regency (`Regency`), secret | spacer | -100 for good | only in the main story's seventh chapter; an offshoot of the broken old empire, no towns, no raids |
| Survivors (`Survivors`) | mixed per colony | none | 4 to 16 people like the player's |
| Savage clan (`ClanSavage`) | tribal | war | many, unskilled, no plan at all |
| Fierce clan (`ClanFierce`) | tribal | war | few masters with excellent weapons; as dangerous as gunmen, and clever |
| Black Banner (`BlackBanner`) | medieval | war | mirror of the Wardens: robber knights |
| Free hold (`FreeHold`) | industrial | war | mirror of the Compact: hard scavengers |
| The Breakaway (`Breakaway`) | modern | war | deserters of the Shores with army tactics; from day 8 |
| **Pirates** (`Pirate`) | modern | always | from day 12 |
| **The Party Line** (`PartyLine`), cultists | modern | always | from day 15 |
| **The Red Ledger** (`RedLedger`), mercenaries | modern | always | from day 18; the most skilled |
| **The Gorewired** (`Gorewired`), cyberpsychotic cannibals | modern | always | from day 22; cost 1.2 a head |
| **The races' own peoples**: Third Shift, Ninth Dock, Stokehold, Ropewalk, Gamekeepers, Overland Post, Sixpenny Fair, Sluice Board, and in the air Pantiles and Weather Office ([sky-towns.md](sky-towns.md)) | medieval to industrial | rolled per game, friend or enemy | [race-towns.md](race-towns.md) |

Factions that are at war from the start (not the last four) can be won over. `emerges`: the day **and** the raid points that must be reached, or `anyway` (three times
the day) for a colony that stays small. Until then `beforeThen` stands in for them, in raids and in quests (`RaidSystem::foeNow`).
`firstFriend` marks the three the first day's traveller can come from, `rival` who chases them ([travellers.md](travellers.md)).

Older saves: a world made before this cast keeps who lived where (`firstCastWeight`, `World::kFirstCastPlanet`); the new factions still raid, but have no towns there.

## What each enemy comes for

`goals` weighs the ways a raid can come ([raid-strategies.md](raid-strategies.md)).

- **Pirates steal.** Everybody lifts what they can; when the haul is big enough for the raid's size (`haulPerPoint` × `haul`), or nothing is left, all leave.
- **Mercenaries have one job**: blow up one thing (reactor, workshop, generator, battery, gun: `RaidRules.sabotage`). The letter names it. Charge set, they leave, also
  when the thing is gone before they reach it.
- **The Gorewired hunt.** They never flee, never regroup and don't fear losses. They go for whoever is alone, and eat the fallen where they lie.
- **The Party Line takes people.** They come at night without a letter, unseen until somebody is near (20 m at night, 34 by day) or they are hit, use sleeping and blinding gas,
  carry off whoever is down and go. Their operators have three powers that grow with the door they build; one monster is only a drawing so far ([party-line.md](party-line.md)).
- The others fight, besiege, dig, steal or kidnap by their own weights.

The letter says who came and what for; once the job is done or given up, another says they are leaving.

What each faction believes, likes, wears and celebrates, and how it wants its dead treated: [customs.md](customs.md).

## How they think

There is one commander, not two: `CommanderSystem` ([commander.md](commander.md), "Plans and memory").

1. **Scouts.** From 350 points a `tactics` 2 faction often sends two people first, who circle at a distance and go home. The raid follows 5 to 14 hours later. Kill the scouts and it comes
   blind. What they saw is kept for 6 days.
2. **The way in** is weighed from what is known: guns seen, places where their own fell, distance and walls. Nothing the raiders haven't seen counts.
3. **Memory.** Every faction remembers for 25 days where it lost people and what shot them, and comes another way, or with another plan.
4. **Regrouping.** After 22% losses, if it isn't hopeless (three to one), they fall back once, gather and come again. The Gorewired never do.
   Whoever gets away with loot is no loss, and nobody takes an old shirt while there is silver (loads under a tenth of the best one are left).
5. **Small raids** (under 14) stay together: splitting six people loses. They use 1 to 4.

**One thing at a time**: a raid waiting for its scouts or for the night waits while something else goes on at home (`Sim::homeBusy`), and the narrator starts nothing in the 6 hours before it.

## Proof

`simrun --faction-raids N [--raid-faction X] [--faction-points P] [--seed S]`: each faction raids four bases (an open camp, a walled one with one gate, one with guns on
one side, a wide one with guns on three sides and none on the north) three times in a row, with plans on and off. Off means the same people with the same goal, without scouts, memory, chosen way in and regrouping.
Results on 2026-12-23, all nine raiding groups. A raid "works" when it gets what it came for (loot, a captive, the blown-up building, a beaten colony or a meal):

| Raids | Plans off: works / raiders lost | Plans on: works / raiders lost |
|---|---|---|
| 900 points, 540 raids each | 76.1% / 20.2% | 79.2% / 19.2% |
| the wide base with a bare side | 63.0% / 27.0% | 71.1% / 22.5% |
| 2500 points, 324 raids each | 82.1% / 25.0% | 82.4% / 24.3% |
| the wide base with a bare side | 71.7% / 25.0% | 79.0% / 24.3% |

What to read from it: planning pays where there is something to plan round. With a side left without guns, 48 of 60 raids came from that side with plans, 11 of 60 without. In a small base guns reach
every side, so the way in hardly matters there, and at 2500 points an open camp falls slightly less often with plans (97.6% to 91.4%). Savage clans never plan, so their two columns are the same.
The bench is an armed colony without a player: a player who reacts will do better.
