# Dunnage, the ship's persona

sneed 2026-12-24: the ship's AI is a persona in the ship's core. The player finds it, talks to it and takes it along **for good**: no
item in the bag, a page of its own on the character screen, like the talents. It is on the player's side, honest, damaged, has a will
and an aim of its own, and guides through the story.

## Who it is

- **It**, never he or she. The loaders called it Dunnage: the rough stuff packed round cargo so nothing breaks.
- Dry, short, concrete. It says when it thinks something is stupid. It counts people. No speeches, no "as an AI".
- **It never lies.** What it can't know it says it doesn't know. The player counts as its administrator because the file is empty, until
  somebody with a better claim turns up, and it would say so. It holds the player for one of the *Long Mercy*'s sleepers; that the
  papers' "subject" is the player it may suspect, but doesn't say before the story does.
- Its logs were wiped: it has the ship's first hour and the morning it was found. The core is damaged, so it can't be put to other
  work. Its aim was that everybody arrives. It has lost where, and everybody is the player.
- It has no drawings (not its job; that shelf went with the power). Data packs with drawings lie all over the world.

## The file

`data/defs/Personas/Personas.json`, everything it says after the scene ([scenes.md](scenes.md)):

| Part | What |
| --- | --- |
| `topics` | what it can be asked: `id`, `ask` (the button), `text`; `needs` (all of them) before it is offered; `starts` a quest when asked |
| `comments` | what it says by itself, each once: `on` when it may, `now` true if it can't wait its turn |
| `guide` | for each `quest`, a line for every step: "What next" on its page, for the first open one of the list under way |
| `idle` | said there when no quest of the list is under way |
| `gapMinutes` | game minutes between two things it says by itself |

`needs` and `on` know: `start`, `days:2` (since it was found), `topic:what` (asked), `log:<StoryLogs def>` (found), `chapter:<quest>` (begun),
`done:<quest>`, `step:<quest>:<number from 0>` (done), and `event:` with `raid`, `death`, `remnant`, `trader`, `research`, `slave`, `executed`,
`keel`. The test "persona: every one in the data can be talked to" says in words what is wrong with the file.

A new event: call `QuestSystem::personaNews("<name>")` from `Sim::personaHears` and add the name to the list in `Persona.cpp`.

## In the game

- Found when the quest whose def has `"persona": "Dunnage"` is done (`Story_ShipCore`). Saved with the quests.
- **Its page** (`CharacterProfilePersona.cpp`): the last tab, there once it is found, with the number of things not read yet. Left: who it
  is and what next. Middle: everything it has said, with the day. Right: what it can be asked; an answered question moves to the
  middle for good.
- **On the screen** (`UPersonaSpeechSubsystem`): what it says by itself stands low in the middle for as long as it takes to read, in
  both views, never over a scene or a menu. `Persona.UI 0` hides it.
- Sim: `Persona.h/.cpp` (methods of `QuestSystem`), `Snapshot::persona`, `QuestCommand` with `ask` (`kind` = topic), `heard`, `givePersona`; event
  `PersonaSpoke`. Tests `PersonaTests.cpp`; smoke `profile` opens the page and asks one question.
