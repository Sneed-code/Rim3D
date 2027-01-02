# Feasts, weddings and holidays

sneed, 2026-12-24: feasts, weddings, a harvest party and yearly holidays that colonists prepare for, attend and remember, with
effects on mood and friendships, guests from friendly factions, and things that can go wrong. Few, short, optional, one at a time.

Code: `ColonySim/Gatherings.h` (the system), `GatherPrepJobs.cpp` (laying the table, hanging bunting), `FeastDressSubsystem`
(Unreal), `ColonyHudGatherings.cpp` (the Feasts page of the Colony tab). Data: `data/defs/Gatherings`, `Rules/GatheringRules.json`,
`Thoughts/Gatherings.json`, the `Party*` entries of `Motions.json`.

## What there is

| Kind | When | What happens |
|---|---|---|
| Feast | the player asks for it, at least 5 days after the last gathering | eat, dance, talk |
| Wedding | two agree to marry and a table or campfire is there, three people or more | vows, eat, dance |
| Harvest supper | enough crop brought in (60 plants, or 10 a head), 20 days apart | eat, dance, talk; the best grower gets the first plate |
| Bucket Day | day 22 of the year | everyone soaks everyone, and is clean after it; eat; talk |
| Count Night | day 44 | one reads out every name, the dead too: it eases grief, and some who disliked each other make up |
| Dent Day | day 0, the landing's own day (not in the first year) | they throw bolts at a pod's hull plate, best dent wins; eat; dance |

A gathering goes in the book a day or a few hours ahead with a letter. Holidays, weddings and harvest suppers come by themselves;
each has its own tick box on the Feasts page. A wedding with the box off, or called off, marries the two on the spot, as before.

## How one runs

1. **Planned.** It can be put off a day, called off, moved to another table, and friends can be asked.
2. **Preparing**, from 6 hours before. Two hauling jobs: `LayTable` carries meals and drinks to the table (a gathering nobody asked
   for leaves one meal a head in store), `HangBunting` puts up poles round the open floor beside it.
3. **Underway.** Everyone awake, well and free walks over; then the acts, 20 to 70 game minutes each. Chairs first, the rest on their
   feet. The best at Artistic plays if they are at a chair. Slaves and prisoners are not asked.
4. **Clearing.** What was not eaten goes back beside the table. The poles come down some hours later.

It holds nobody the player steers, has called up, or who is ill. The player may walk over and raise a cup once (no words: the
protagonist is silent).

## One thing at a time

`Sim::homeBusy` and `Sim::eventsHeld` ask `gatheringHolds()`: no raid or chance event is sent while people sit at the table or guests
are on the map. The other way round, nothing starts during a raid, a break, a fire or a quest: it is put off by an evening, twice at most,
then dropped. The same goes for air below -5 or above 45 degrees round the table: roof it over and heat it. Enemies who do turn up end it at once, and everybody is free that second.

## How it went

Quality 0 to 1: food 0.35, share of the colony who came 0.2, the place 0.2, music 0.15, drink 0.1; a raised cup +0.1, guests
+0.05, rain up to -0.25. The outcome is drawn as RimWorld draws its rituals' (5, 15, 60 and 20 in 100, the good ones scaled by quality).
A quarter of them has one thing go wrong: a brawl over the seating, a bad pot, the table going over, somebody drunk early, an old
flame's speech, or an insult to the guests. At a wedding with an opinion under 55 one may walk away at the vows.

| Outcome | Mood | Guests' goodwill |
|---|---|---|
| Sour | -4, 3 days | -4 |
| Flat | +1, 2 days | 0 |
| Good | +5, 5 days | +3 |
| Great | +9, 8 days | +6 |

Those who came like each other a little better for 20 days. All numbers but the ritual odds are ours.

## Guests and other peoples' holidays

The fondest faction with 10 goodwill or more is asked (the player may pick, or ask nobody). Three or so come as a visit that doesn't
trade, bring a gift, eat, and leave after. A brawl or a sour evening costs goodwill.

A faction's own days are **not** listed here. `GatheringSystem::factionHoliday` reads them from the `Customs` defs of the beliefs work:

```json
{"defName": "...", "faction": "<Factions defName>", "holidays": [{"day": 0, "name": "..."}]}
```

`faction` may be left out if the defName is the faction's; `label` works for `name`; `day` is 0 to 59. Guests fed at our table on a day they
keep at home give 4 more goodwill, and the book says so. Without such defs nothing changes.


## Music, juggling and slow dances (sneed, 2027-01-02)

Nothing is needed for these, the flute and the balls are only for show.

- At a dance somebody plays: on a chair if there is one, else on their feet with a flute (`GatherRole::Musician` with a facing). With six or
  more left over one juggles (`GatherRole::Juggler`); when people mingle, five or more, both. The most artistic do it (skill 2 and up), never
  the speaker, the couple, or one whose partner is there to dance with.
- Two who are together dance close at every second tune (`SlowDance`, 12 minutes of the game a tune); all others dance as before.
- In free time: `PlayFlute` and `Juggle` in RecreationActivities (outdoors, by the same choice as any pastime), and a couple at the lightball
  stand next to each other and dance close (`couples`).
- Who is hit, called up or called away stops at once; what was in their hands falls or is put away (body-motion.md "What is in the hand").

## Adding one

An entry in `Gatherings.json`: `when` `holiday` and a `day`, `acts` out of Eat, Vows, Names, Dance, Throw, Splash, Mingle, and
`standsThere` for a model in the middle of the floor. The developer menu lists it under "Feasts and holidays" by itself.

## In the picture

`Snapshot::gathering` has the poles, which runs to which, the plates and the act. `UFeastDressSubsystem` draws poles and lanterns
(`tools/towns/feast.py`), bunting (`PR_Line_Flags_*` of the pirate towns, stretched to fit, moving by the cloth rule), the meals' own models on the
table, and light from the lanterns after dark. `Feast.Dress 0` turns it off.

Moves that play: eating at a table and on one's feet, sitting, two talking, guitar, throwing (the horseshoe clip), reading out, cheering, dancing
alone (three kinds) and two dancing face to face. The dances, the speech and the cheer are from the CMU library (branch 58ea81).

**Clips we lack.** Until we have them people stand and face each other:

- a slow dance for two holding each other, for the couple,
- clapping,
- throwing a bucket of water, and being hit by one.

Recorded but not used yet: `DrinkStanding` needs a cup that sits right in the hand, `PlayViolin` and `PlayDrums` need the instruments.
