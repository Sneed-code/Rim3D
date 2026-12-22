# Letters for what the narrator didn't start

The narrator sends a letter with each incident (`narrator.md` "Letters"). `LetterSystem` (`Letters.h`) sends the same kind
of letter for things that come out of the game by themselves: mental breaks, kidnappings, thieves, addictions and
overdoses, inspirations, illness, slave rebellions, cave-ins, lovers and break-ups, births, talent points, finished
research, finds of the scanners, caravans, pods and shuttles. Unreal needed no change: `ULettersSubsystem` draws every
`Letter` event, whoever sent it.

- **When:** at the very end of each sim step it reads the step's events and adds a `Letter` event for each one a
  `Letters` def wants. It never changes the game, takes no random numbers and isn't in the save or the state hash.
- **The texts are data:** `data/defs/Letters/Letters.json`, one def per letter. `event` is an `EventType` name, `message`
  the start of the event's message if only some of them count, `letter` the colour, `label` the title, `text` the words.
  `who` says whose name it is about (`thing` or `target`); then only our own colonists get the letter. The first def's
  `notes` lists the words the text can use.
- **No floods:** the same news in one step is one letter (`{events}` counts them). After a letter the same one, about the
  same colonist, is quiet for `quietHours` (1 unless set; once-only news like a wedding has 0). The quiet times are not
  saved, so after a load one letter may come a second time.
- **Not everyday things:** `notDefs` names defs that get none (food poisoning, which was most of all letters in the first runs).
- **Not twice:** `notWithIncident` letters (illness, prison break, short circuit) stay away in a step where the narrator
  sent its own.
- **Gone people:** a kidnapped colonist is no longer in the game when the event is read, so the names are looked up once a
  game minute and kept.

Left to the message log, which already shows them: deaths, wounds, lost parts, people going down, quests and the ship's
reactor.

To add one: a def, nothing else, as long as the event exists. `Tests/LetterTests.cpp` tries every def.

## How many

`simrun --scenario year --seed 7 (and 42) --size 256 --days 60 --verbose`, 2026-12-22, food poisoning left out: 70 and
71 letters in 60 days, about 1.2 a day, never more than 5 on one day. About half are the narrator's. Of the rest the most
common are talent points (16) and mental breaks (5 to 9).
