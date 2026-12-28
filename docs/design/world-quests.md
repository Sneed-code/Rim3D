# Quests that use the world (errands)

Sim: `Errands.h` / `Errands.cpp` on top of `Quests` (quests.md) and `Sites` (explore-sites.md). Data: `data/defs/Quests/Errands.json`
(the jobs), `ErrandTwists/`, `Rules/ErrandRules.json`, and **all wording in `QuestTexts/QuestTexts.json`**. Tests: `ErrandTests.cpp`.

## Rules, not a list

An offer is drawn, not picked from finished quests: **job x place or town x who holds it x who asks x what it is about x twist**.
The quest keeps only what was drawn (`Errand`) and a word seed; its title, text, steps and hints are put together when they are asked for.

| Job | Steps | Goes to |
| --- | --- | --- |
| Rescue | reach whoever is held, bring them home | place |
| Salvage | take it, have it at home | place |
| Hunt | clear it (the leader is in the deepest room) | place |
| Investigate | read the papers | place |
| Raid | take it, clear it, have it at home | place |
| Defend | stand in it while it is attacked | place, empty |
| Escort | bring the guest | friendly town |
| Deliver | bring the goods | friendly town |
| Trade | bring the colony's own goods, get a prize | friendly town |
| Break a town | beat its people down | hostile town |

- When the steps are done the quest asks how it ends (`endings`): keep your word, keep the goods, sell somebody out, ask for a favour.
- About three in four get one **twist** (`ErrandTwists`) on the way, at `when`: `accepted`, `guest`, `entered` or `taken`.
- A choice is a list of **effects**: `pay goodwill raid guards xp cost silver cargo guestLeaves guestStays newcomer sicken mark next
  days claim lose end`, any with a `chance`. The hint beside a button is made from its effects, so it can't promise something else.
- No answer in time (`twistHours`, `endingHours`): the first answer that can be done is taken, so the safe one is first.
- `next` offers another job from the same people later, paying a little more each time. `mark` tells of a new place.
- Remnant machines and Chitinids hold places but have no raiders, so a raid they would send is Pirates.
- `rewardCurve` is RimWorld's as remembered (marked `unverified`); the other numbers are ours. Item worth is `stats.marketValue`.

## Changing the wording

Only `QuestTexts.json`. Every list is a set of alternatives and one is drawn; `{place} {giver} {foe} {guest} {cargo} {town}` and the
like are filled in. Keep the keys, change the words. The tests fail on a missing text, an empty slot, or a word that would give the
story away: errands never mention the subject, the Vigil's hunt or who the player is. A quest under way changes its wording too.

## Adding to it

A new job, twist or ending from the effects above is data plus its words. A new effect or step goes in `Errands.cpp` and needs a
`tells` or `steps` text. `tools/check_defs.py` follows the references.

## The tuning menu

Settings > Difficulty, or the quest window's "Difficulty and tuning" (`UQuestTuningSubsystem`), so sneed can change side quests without code:
- **Knobs**: `Rules/QuestTuning.json` lists the general ones (wait between offers, first day, enemy strength and its cap, revenge raids,
  pay, goodwill, experience, twists, distance, loads). Every side quest (the six older ones too), twist, enemy, place and ending gets
  its own by itself; 0 is never. Story quests have none. `QuestTuning.h`.
- **In the sim**: `QuestTuningCommand` replaces the whole set; a game keeps only what differs (`QuestSystemState::tuning`, saved). Read
  one with `quests().tuned("pay.factor")`. New offers use it at once; an offer already made keeps its enemies and pay.
- An ending switched off is left out, unless none that can be done would be left.
- **Kept** in `Saved/QuestTuning.txt` for every game started or loaded (it wins over what a save holds). Copy and Paste give the same text.
- **Making it the game's own**: `python3 tools/quest_defaults.py settings.txt` writes `shipped` in the def (`--clear` undoes it).
- "Offer now" is `QuestCommand` "offerNow": skips the day, the colony's size and the limits.

## Claiming a place

A cleared place, home or away, can be made yours (`ClaimPlaceCommand`, "Make it yours" in the quest window, or a quest's `claim`):
its buildings, beds, stores and traps become the colony's and it joins that map's home area. Whoever held it may come back
(`returnChance` 0.5, after `returnDays` 2 to 6, `Rules/SiteRules.json`).

## Markers

`Snapshot::knownPlaces` lists every place heard of, found, entered, cleared or claimed, and towns a quest is about.

- **World map**: a mark on each tile, with the travel panel's button to plan the trip there.
- **Small map** (`UOverseerMapSubsystem`, overseer view, bottom right): the ground, your people, raiders and a mark for each place;
  click or drag to look there. `OverseerMap.UI 0` turns it off.
- **Quest window**: "Places you know", with "Show it" and "Make it yours". Walking, a quest's place has a marker over it.
