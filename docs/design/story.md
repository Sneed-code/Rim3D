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
| 4 | `Story_ColdDeck` | travel 2 to 4 tiles to the rear half (Remnant guards); read two records | effort 3, 20 XP |
| 5 to 7 | not built | the listening post; the door under the hill; off world | BACKLOG.md |

The Vigil comes in bigger numbers each time: scouts, a capture squad, several squads, a siege, an army. It is a faction that
is `secret` (no goodwill line), holds no towns (`settlements: false`) and is never picked by the narrator (`canRaid: false`).

Chapters 2 and 4 each open two talents inside the four trees (`story` on a Talents def; [talents.md](talents.md)).

**Data pads.** Twelve pads lie about the wreck besides the three logs the quest asks for: short, optional, each somebody's own (the
cook, the nurse, the man with the key), and three parts of the Ordo Historia, the history of the known worlds. They are read where they lie and kept in the log book. No chapter needs them.

**The ship's core.** The ship's persona, Tamsin, lived in it. She is taken along for good, is no item, and from then on guides through the
story from her own page. An older save past chapter 2 gets the core in its wreck and this chapter next.

**Side quests with steps** (`"side": true`, e.g. `Side_DataPack`) run on the same rules, are begun by something else (a talk with
Tamsin) and don't hold up the chapters. `teaches` lists research projects the colony knows once one is done.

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
| `Clear` | the place's guards are beaten |
| `Use` | the main character has put her hand on the thing `use` there (`uses` of the site); before its chapter the player reads `notYet` |

- `sites` are the places it needs, asked of the site system ([explore-sites.md](explore-sites.md), `Sim::askSite`) by `key`: on the home map between two
  distances, or on the world between two hop counts. `fromStart` ones are made with the new game. One that is refused is asked
  for again every hour. What is read at a place before its chapter still counts.
- `logs` are given at its start, `doneLogs` at its end, `then` starts raids that follow (their size is `points`, or
  `threatShare` of the colony's own raid points if that is more).
- `talentPoints` gives points at the end; `unlockedBy` in `TalentRules.json` names the chapter that opens the talents page.
- StoryLogs def: `label`, `kind` (`primer`, `log`, `pad` or `record`), `from`, `date`, `text`.

Commands (`QuestCommand`): `readLog`; for tests `beginStory`, `advanceStory`. Events `StoryStepDone`, `StoryLogFound`, and
`Letter` when a chapter begins and ends. Snapshot: `QuestView` (`story`, `chapter`, `steps`, `site...`), `storyPlaces`,
`storyLogs`. Save section `quests` 2. While you look at another map the quests shown are still the colony's (`Sim::writeQuests`), and
a chapter finished out there pays its XP to the main character wherever she is.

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
