# The main story

sneed (2026-12-22): "the player was modified by super intelligent archotech and has amnesia - humans found out wanted to
send her somewhere special to study her ... the first quest is to build a base ... finding a crashed ship you were on ...
later details of the player (subject) in parts. your goals to get off world". Names in [naming.md](naming.md), setting in
[lore.md](lore.md).

Code: `Private/Story.cpp` (methods of `QuestSystem`, `Quests.h`); data `data/defs/Quests/Story.json`,
`data/defs/StoryLogs/`, `Rules/StoryOpening.json`; tests `Tests/StoryTests.cpp`; screen `UQuestPanelSubsystem`,
`UStoryOpeningSubsystem`. All numbers are ours.

## What happened (the player finds this out in parts)

A Sleeper changed a woman. The Vigil, a secret order inside the Concord that hunts whatever the Sleepers touch, took her and
froze her on the *Long Mercy*, a fake hospital ship, bound for the Still House, where such people are studied. The ship broke
up over this world. She woke with no memory of herself, but with the Cold Primer in her head: the lessons every sleeper is
played while frozen. The crew's papers only ever say "the subject". That the subject is the player comes last.

## Chapters

| # | Def | Steps | Then |
| --- | --- | --- | --- |
| 1 | `Story_PlaceToStand` "establish a colony" | a place to sleep for everybody in bedrooms (closed and roofed rooms), 20 storage cells under a roof, 100 cells growing food (any order) | the Primer's four entries are in the log book from the start; effort 1, 5 XP |
| 2 | `Story_LongMercy` "find and investigate the ship you came on" | walk to the wreck on the home map, past one to five of its own broken security machines (`ShipSecurity`); read three logs | effort 2, 10 XP; the beacon calls the Vigil: `Story_VigilScouts`, two or three days later |
| 3 | `Story_ShipCore` "the voice in the wreck" | find the records room in the wreck and put a hand on the casing in it; the scene plays ([scenes.md](scenes.md)) | **talents open, and the first point comes, at any level; Tamsin comes along** ([persona.md](persona.md)); effort 1 |
| 4 | `Story_Stranger` "somebody who knows the ship" | ask Tamsin who might know (topic `radio`); call from the radio in the wreck; 8 to 20 hours later somebody answers; have nine people; get to the village of Bask within three days, or it comes to you; kill Marl Longnoon; take the head; answer the call (scene `TheChip`) | the head becomes the chip; effort 3 |
| 5 | `Story_ColdDeck` | travel one tile to the rear half, there and back in a day (Remnant guards); read two records | effort 3, 20 XP |
| 6 | `Story_OpenEye` | the old temple nearby, through its bronze door into the great temple: two seals, the tombs, the old Onlooker, the white room under it all; a hand in the mould; insectoids out of the floor; download the mould's data; home with everybody ([great-temple.md](great-temple.md)) | effort 4 |
| 7 | `Story_Signature` "the count of Thalassa" | some hours after the temple the voice calls: the records carry an imperial seal; go to the Palatine in Thalassa alone; the Count's price for her help is a job, alone and hard: a tower full of somebody else's guards, one woman out of it on one's back, the hunted drive home ("The mission" below) | the Count answers for the seal |
| 8 | not built | the *Courtesy* at Kyrene, or the listening post; off world | BACKLOG.md |

The Vigil comes in bigger numbers each time: scouts, a capture squad, several squads, a siege, an army. It is a faction that
is `secret` (no goodwill line), holds no towns (`settlements: false`) and is never picked by the narrator (`canRaid: false`).

`Story_LongMercy` and `Story_ColdDeck` each open two talents inside the four trees (`story` on a Talents def; [talents.md](talents.md)).

**Data pads.** Twelve pads lie about the wreck besides the three logs the quest asks for: short, optional, each somebody's own (the
cook, the nurse, the man with the key), and three parts of the Ordo Historia, the history of the known worlds. They are read where they lie and kept in the log book. No chapter needs them.

**The ship's core.** The ship's persona, Tamsin, lived in it. She is taken along for good, is no item, and from then on guides through the
story from her own page. An older save past chapter 2 gets the core in its wreck and this chapter next.

**Side quests with steps** (`"side": true`, e.g. `Side_DataPack`) run on the same rules, are begun by something else (a talk with
Tamsin) and don't hold up the chapters. `teaches` lists research projects the colony knows once one is done.

## The stranger (sneed 2026-12-25)

sneed's words: find somebody who might know something about the ship, by radio, on the machine's advice; "they (they remain anonymous) say you cannot
do it alone as its part of a longer path quest"; "we have the same interests even if you don't know it yet"; at nine people a village
nearby "that spawns you don't see it prior", three days, else "you are attacked by said village"; kill the leader, take the head, which is
indestructible; the chip in it is "a retrofitted joywire" and its contents go to the benefactor.

- **Nobody knows who the stranger is.** The voice is masked: no name, no side, no word that says a man or a woman, always "they". Tamsin and the
  narrator keep to it too, and never guess right. What they want is left open; that they look for *the one who walked out* is as near as it gets
  to who the player is. `StrangerTests.cpp` looks for the words that would give it away.
- **Nine people** (`People`): the colony's own, the player counted, wherever they are (home, road, another map), no guests, prisoners or slaves. Once
  there have been nine the mission is given for good, however many are left. A colony that has nine already still waits three hours
  (`afterHours`), so that two calls don't come at once.
- **It can't be lost.** Too late: the village comes with Longnoon in front, and the head can be won at home. Longnoon gets away from there: back in
  the village, no hurry any more. The body burns, falls apart or is left behind: she has the head all the same. The village is razed
  with Longnoon in it: the same.

## A village that comes up

`village` of a Quests def: `faction`, `name`, `minHops` and `maxHops` from home, `days` until its people come, `points` (at least this much raid),
`raidText`, `awayText`, `prefer` (a world tile to take if it is free and near enough). The first step with the goal `Reach` asks for it: it is put
on the world as a settlement like any other (`World::addSettlement`), on the nearest free tile that nobody has been to, off every road, so
nobody can have seen that the place was empty and nothing pops into a view. It is saved with the quests and put back into the world after loading.
The people, their town and their chief are the faction's: `chief` in Factions names one person (`first`, `nick`, `last`, `kind`), who is there
once and never twice (`StoryChief`); `townTier` fixes how big its places are. The faction of Bask is `LowWater`: tribal lizard-kin, grown up, who
build as the Sluice Board does, `secret` and enemies for good.

## Quest items

`data/defs/QuestItems/`, one rule for all of them (sneed 2026-12-25): a thing of the story is **no thing on a map**. It is a name in the quests' state
(`QuestSystem::giveItem`, `hasItem`), so it can't be dropped, sold, stolen, burnt, shot to pieces or lost with the one who carried it, and nothing that
is done to things in the game needs to know about it. A step gives one with `gives`, a chapter turns one into another with `itemsTurn`. They are
shown under "Quest items" beside the bag with their own model as the picture. Use this for any quest that would break if something got lost.

## How a chapter works

- The scenario names the first one (`"story"` in Scenarios; only CrashLanded has it). It begins on the first step of the
  clock, also in a save from before there was a story. The next is the one whose `after` names the finished one. A chapter
  is never offered, declined, timed out or trimmed, and doesn't count against the everyday quests' limits.
- `steps`, each a `goal` and a `label`. `inOrder` shows only up to the first open one. A step once done stays done. They are
  looked at every 10 game seconds.

| Goal | Done when |
| --- | --- |
| `Build` | `count` finished buildings of the player's out of `things`, or whose def has the flag `having`; `countAs` a number of the def's to count instead of one; `roofed` |
| `Crops` | `count` growing-zone cells have their crop in them |
| `Enter` | somebody has been at the place `site` |
| `Read` | every one of `clues` has been read there |
| `Ask` | she has asked the persona about `topic` |
| `Wait` | so many `hours` (lowest, highest) have gone by since the step before |
| `People` | the colony has `count` people |
| `Reach` | somebody is in the chapter's village, or its people have set out |
| `Kill` | the village's chief is dead |
| `Head` | the head is taken: F at the body |
| `Scene` | she has taken the call: the scene `scene` plays where she stands; `button` is what the quest window says (or F with nothing in front of her) |
| `Clear` | the place's guards are beaten |
| `Visit` | the main character is in the city's district `district` |
| `Talk` | she has spoken to `who` of the chapter's `cast`: F at them; `scene` plays |
| `Choose` | she has given one of the `options` (`label`, `does`, `silver`, `logs`) standing before `who`, who asks `asks` |
| `Leave` | she is out of the city |
| `Use` | the main character has put her hand on the thing `use` there (`uses` of the site); before its chapter the player reads `notYet`. A thing whose def has `use.again {id, label}` can be used a second time under that id |
| `Fight` | the ground opened near the main character (`fight`: `rift` a Rifts def, `side` whose they are, `holes`, `nearM` [from, to], `share` of the quest's raid points, at least `least` points a hole) and everybody who climbed out is dead or down. Waits until she is at `site` |
| `Return` | everybody who came along is home: the fade and the way home ([fast-travel.md](fast-travel.md)). Done at once if nobody is away |

- A step with `if` is only there when that option was chosen earlier; the others count as passed and aren't listed.
- Any step may have `logs` and `doneText` (given when it is done), `gives` (a quest item) and `afterHours` (never sooner after the step before).
- `checkpoint` on a step, with `checkpointText` ("before the bronze door"): the game is saved just before it ([saves.md](saves.md) "Checkpoints").
- `party` [from, to] and `advice` on the quest: who should come, where its effort doesn't say it well ([quests.md](quests.md)).
- `bare` on a site or its PlaceKind: nothing to carry off in there.
- `sites` are the places it needs, asked of the site system ([explore-sites.md](explore-sites.md), `Sim::askSite`) by `key`: on the home map between two
  distances, or on the world between two hop counts. `fromStart` ones are made with the new game. One that is refused is asked
  for again every hour. What is read at a place before its chapter still counts.
- `logs` are given at its start, `doneLogs` at its end, `then` starts raids that follow (their size is `points`, or
  `threatShare` of the colony's own raid points if that is more).
- `held` on a chapter: it isn't finished and never begins by itself; tests and the developer menu can begin it. Take it out with the last text.
- `talentPoints` gives points at the end; `unlockedBy` in `TalentRules.json` names the chapter that opens the talents page.
- StoryLogs def: `label`, `kind` (`primer`, `log`, `pad`, `record`, or `call`: heard over the radio, "Speaker: words" with an empty line
  between, shown on the screen one after the other; `inScene`: heard in a scene already), `from`, `date`, `text`.

Commands (`QuestCommand`): `readLog`; `scene` takes a call; for tests `beginStory`, `advanceStory`, `advanceStep`. Events `StoryStepDone`, `StoryLogFound`, and
`Letter` when a chapter begins and ends. Snapshot: `QuestView` (`story`, `chapter`, `steps`, `site...`), `storyPlaces`,
`storyLogs`. Save section `quests` 2. While you look at another map the quests shown are still the colony's (`Sim::writeQuests`), and
a chapter finished out there pays its XP to the main character wherever she is.

## In the city (sneed 2027-01-01)

"I can't just barge in, so you gotta think about how that works": the city's lord is a count with a petition hall before her door, and everybody waits.
`StoryCity.cpp`, `Story.cpp`; data in `Story.json`. A chapter with `inCity` is left out in a world without the big city.

- **The people** (`cast`): key, district, PawnKind, name, age, and the steps `from` and `until` which they are there. Each has a place of their own in a room made for it
  ([city-rooms.md](city-rooms.md) "Rooms of the story"). They come and go only while nobody of the player's is within 30 m, stay at their place, can't be hurt and take no
  part in a fight (`StoryPerson`). F speaks to them from 3.4 m, over a counter. Only the one the step is about answers.
- **What they say** is a talk scene that films itself ([scenes.md](scenes.md) "Talks"): `scene` on a `Talk` step or on an option. If it can't be played now (an enemy near), the same words
  from `logs` are heard instead. The words are written once, in `StoryLogs/Thalassa.json`; `tools/story/talks.py` makes the scenes of them, with the moods in `tools/story/thalassa_moods.json`.
- **Chapter 7's people**: Registrar Lionel Hobday at the counter, Sergeant Bren Malpas at the door, the Count, **Thekla Drummond**, 61, a vassal of the Concord, her driver Ossie Tench at the
  kerb, and **Wren Kessock**, 26, who works for the Count and sells her papers to the Regency.
- **Nobody says who was in the crate.** The Count sees it and keeps it to herself.
- **Company** (`company`): armed company is taken for an attack. With anybody of the colony within `withM` of the main character next to or in the city the player is told once; still
  there `graceSeconds` later inside it, the guards of that district shoot. It costs **no reputation**, but `perKill` (-1) for each of theirs who dies. It ends `quietSeconds` after
  they are gone, and then she can carry on. Only while this chapter runs, and never for a caravan without her. `Sim::companyWarning(tile)` is the same words for whoever travels fast.
- On screen: the question and its answers stand low in the middle while she is before whoever asks; the wheel or the arrow keys pick, F answers. The overseer's quest window has them too.
- Tests: `ThalassaTests.cpp`.

## The mission (sneed 2027-01-01)

"its a solo mission in the city ... a combat mission (by yourself) against alot of forces, its a gear / level etc check and its difficult." `StoryMission.cpp`, `RideFit.cpp`; the block `mission` of the
chapter's def holds every number and place. Steps: `tower`, `find`, `seize`, `carry`, `drive`, `verdict`. Checkpoints before the tower, after the capture, before the chase.

- **The tower** is Regency House in the Lanterns: four real storeys (`data/blueprints/story/FT_RegencyTower.json`, written by `tools/story/tower.py`) with 46 storeys of the city's kind above it (`over` at a
  venue, [city-rooms.md](city-rooms.md) "Whole buildings"). 25 guards at ease on four floors, posted once (`SiteSystem::postGuard`); they wake like any site's guards.
- **Seize**: F at her when nobody of theirs is in the room. She is tied (hediff `StoryBound`: awake, can't get up) and searched: her clothes go into the player's bag, hers to keep. She looks as any stripped
  prisoner does; the camera's rules are those of every talk.
- **Carry**: on the back like anybody who is down. Three waves come for her through the front door: after a while, and when the player is down in the street.
- **The car** (`Vehicle_Getaway`) stands at the kerb from the first. Getting in, or putting her down beside it, seats her first (`storySeat`); thrown out of it she lies tied again. No fast travel with her.
- **The chase**: cars and motorcycles of theirs on every tile of the way but the Count's, at most three at once and nine in all, only from streets that lead to her. Whoever stays at the wheel takes a way that
  the machine fits through (`rideFitting`), which every raider who stays in a vehicle now does too.
- **Deliver**: stopped within 30 m of the Count's door with her, nobody of theirs near: both get out and the scene at the kerb plays; then `bring` stands the player before the Count, where the prisoner kneels.
- **The Regency** (secret faction): what is left of one branch of the old empire. Only a name and hints so far; the narrator never sends it.
- In a world whose tiles aren't joined there is no road between the districts: going to the Palatine counts as having driven her.
- Draft words: a log or line with `"draft": true` or "DRAFT:" keeps its chapter `held`; `check_defs.py` fails otherwise.
- Tests: `ThalassaTests.cpp` (the whole mission; the drive over four tiles of the joined city).

## On screen

- Quest window: the chapter and its ticked steps on top, where its place is ("Show it" moves the camera), and the log book.
- Walking: the open steps under the health bar, a marker over the place with the distance, and a page just found held up to
  read for as long as it takes.
- Smoke test `quests`: phases `quests_story`, `quests_chapter`.

## The opening

sneed: "the ship crashes in the distance and as the game starts random chunks fall delayed with photorealistic fire etc and
make distance crash noises", and it must not take much time to build. `UStoryOpeningSubsystem`, looks and sounds only, after
the landing film: the ship streaks over the map on fire and goes down where the wreck lies, then nine pieces of hull fall over
about three minutes, away from people and buildings, and burn where they lie. Each crash is heard as late as sound takes to come
that far (343 m/s). The wreck smokes until somebody has walked up to it. It uses `UEntryFxSubsystem` when that is in the build,
else the photographed fire and smoke. Console `Story.PlayOpening`, `Story.Opening 0`.

**A place as a quest**: a Story quest with `whenFound: <site key>` starts by itself once somebody has been near that place (`Place_InsectLair`, key
`lair.home`, effort 4). `ofTheMap` on its site: the map makes the place, nobody asks for it. `side`: it is listed as a side quest.
