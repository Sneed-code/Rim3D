# Newcomers: people who ask to live with the colony

sneed 2027-01-01. Sim: `Newcomers.h/.cpp`. Data: `data/defs/Rules/NewcomerRules.json`, `data/defs/Quests/Newcomers.json` (the kinds),
`data/defs/NewcomerTales/` (the stories). Tests: `NewcomerTests.cpp`.

**The rule.** Every day that passes adds one to a number, up to 25 (`cap`). On each day the colony is smaller than it (its people and slaves, wherever
they are; not guests or prisoners), somebody may come: 35% when one is missing, 8% more for each further one, at most 90%. Once a day, at an hour
between 8:00 and 18:00 drawn for that day. While something else is going on (`homeBusy`, `eventsHeld`) they wait until 21:00, then that day is lost.
One at a time. They are **no incidents**: the narrator's clocks don't know about them. A game without a narrator has none.

**In place of** `WandererJoin` and `RefugeePodCrash` by chance (baseChance 0; both still work from the developer menu, and the pod is one of the kinds
below) and of the quest `WandererAsks` (`onlyAsked`: never drawn, can be offered by name).

| Kind (`case`) | Weight | What comes |
|---|---|---|
| `Joins` | 5 | one person, or two of a race, with a story |
| `Hunted` | 0.5, from day 4 | a fighter with their people's best gear and training; the letter says who is after them. Yes: a hard raid (effort 3) half an hour to an hour and a half later. No: both are gone |
| `Mate` | 0.4, from day 3 | a harpy looking for a man of her own; only if a free man lives here |
| `Kin` | never by chance | one or two more harpies who want the same, 7 days after a harpy found her man, as soon as there is room under the day's number |
| `Slavers` | 0.5, from day 3 | a caravan (`PassingSlaver`) with 1 to 3 people of any race at 0.45 of the usual price; it buys none |
| `Pod` | 0.3, from day 5 | the crashed pod with a hurt survivor |

- **They are quests** of the type `Newcomer`: offered, saved, answered and shown like one, but outside the limits on waiting and active quests.
  Until the answer (one day) they stand near the camp as visitors of a side the colony has no quarrel with (`hosts`).
- **Races**: `races` has a weight for each of the 16 lineages, what they wear (pawn kinds of their own people) and who the strong ones are (`strong`).
- **Mates**: she courts four times as often as others (`asksMore`), men only, by the ordinary rules: both adults, both free, both willing. Nothing
  explicit, no pregnancies. When she finds one, `dueAt` is set; each who comes after her is looking too.
- **Stories**: one def each: `lineage`, `case`, `people`, `label`, `scene` (the narrator), `said` (their own words), `accepted`, `declined`, `voice`.
  Slots: {name}, {other}, {he}, {him}, {his}, {He}, {His}, {foe}. Nothing may claim a skill. The ones not told for longest come first.
  Written by Neon (`tools/story/neon/newcomers*.md` is the brief), edited by hand. **Harpies leave words out.**
- **A voice later**: give a story the field `voice` with a SoundCues name; it is the sound of `said`, and comes through as `QuestView::voice`. Nothing plays it yet.
- **Tuning menu**: "People who want to join": how often, until how many. The kinds are in the list of quests.

Another kind: a Quests def with `questType` Newcomer and a `case`, tales for that case, and, if it does more than join, a branch in `NewcomerSystem`.
