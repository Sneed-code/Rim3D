# Difficulty: how raids and quests grow

sneed 2026-12-23 (corrected the same day). Sim: `RaidSystem::threat(quest)` in `Raids.cpp`. Numbers: `data/defs/Rules/RaidRules.json`
(`difficulty`), `QuestRules.json` (`effort`), and the player's own changes from the settings (below).

## The sum

**10 is one near-naked attacker with a club.** The base always counts in full; the shares apply only to what is added:

    difficulty = (base 10 + level part + colony part) x (1 + 1% x days gone by) x relief

| Part | Quests | Random events |
|---|---|---|
| level: +1 for each level above 1 | x 2/3 | x 1/3 |
| colony: what the colony is worth above the base | x 1/3 | x 2/3 |

So a quest at level 11 is 10 + 2/3 x 10 = 16.66 before the colony and the days.

- **Colony** = people who fight x `perPerson` (6.8) x a factor of 0.4 to 1.8 by wealth a head (1 at 10,000), less the base. Machines count by
  combat power, a guest (travellers.md) not at all. So ten well-off people meet about six or seven attackers.
- **Relief**: events only. After deaths they ease off until the colony is on its feet (RimWorld's adaptation, never above 1).
- **Points** (what raiders are bought with) = difficulty / 10 x the price of one enemy, which follows what your people wear and carry
  (`gearCost`): better gear brings better enemies, not more of them. Times the storyteller difficulty's threat scale.
- **Tactics**: under 90 points raiders just walk in; sappers, sieges and drop pods get up to twice as likely by 1200 points.
- The **level** is the main character's, also for fights on other maps, where the colony counted is whoever is there.

**The first raid** (`FirstRaid`): once, some time on days 3 to 6: one or two drifters with a club or a knife.

## Effort: what a quest pays and who guards it

| Step | XP | Enemies, times the quest difficulty | Offered from day |
|---|---|---|---|
| 1 quick | 5 | 0.6 | 0 |
| 2 fair | 10 | 1 | 0 |
| 3 hard | 20 | 1.8 | 6 |
| 4 grim | 40 | 3 | 15 |
| 5 epic | 80 | 5 | 30 |

A Quests def gives `effort: [least, most]`. `QuestSystem::questPointsFor(effort)` sizes whatever guards a quest; call it when they are made, not before.

## Changing it in the game

Settings > **Difficulty**, or the quest window's "Difficulty and tuning": five presets (Peaceful, Easy, Normal, Hard, Brutal), and sliders for the base,
the level, the day, both shares, attackers a person, raid size, enemies and XP of every step, how often events come and how likely each kind is
(narrator.md, "When things happen"). F10 > Developer options has a button for it too. They work at once in a running game and
are kept for every game (`Saved/QuestTuning.txt`). Presets and sliders are data: `data/defs/Rules/QuestTuning.json`. The "Right now" line shows
the sum with today's numbers. Same machinery as [world-quests.md](world-quests.md), "The tuning menu".

## Checking it

`simrun --difficulty-table 6 [--fights 4]` prints the sum and the average number of attackers for colonies of 1 to 80 people, and how pirate raids end.
It fails when ten people on day 30 get fewer than 5 or more than 8.5. **Run it after any change to raids, gear prices or pawn kinds.**
