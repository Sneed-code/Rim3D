# Tamsin, the ship's persona

sneed 2026-12-24: the ship's AI is a persona in the ship's core. The player finds her, talks to her and takes her along **for good**: no
item in the bag, a page of her own on the character screen, like the talents. She is on the player's side, honest, damaged, has a will
and an aim of her own, and guides through the story. sneed 2026-12-25: a woman's name and a woman's voice (she was "Dunnage", an it).

## Who it is

- **She.** The name was stencilled on a crate the loaders set down beside her. Other personae may be he, she or it; the *kind* is "it" in
  the books, and the Vigil's papers say "it" of the subject, which she notices.
- **Voice** (recorded later, one file a line, `voice` in the scene): a woman's, dry and unhurried, never the narrator's, who is a woman too.
- Dry, short, concrete. She says when she thinks something is stupid. She counts people. No speeches, no "as an AI".
- **She never lies.** What she can't know she says she doesn't know. The player counts as her administrator because the file is empty, until
  somebody with a better claim turns up, and she would say so. She holds the player for one of the *Long Mercy*'s sleepers; that the
  papers' "subject" is the player she may suspect, but doesn't say before the story does.
- Her logs were wiped: she has the ship's first hour and the morning she was found. The core is damaged, so she can't be put to other
  work. Her aim was that everybody arrives. She has lost where, and everybody is the player.
- She has no drawings (not her job; that shelf went with the power). Data packs with drawings lie all over the world.

## Her name

`label` of `ShipPersona` in `Personas.json`, and nowhere else: every text (Quests, Scenes, StoryLogs, Personas) writes `{persona:ShipPersona}`, which is
filled in as the files are read. To rename her, change that one word. She was called after a word on a crate, so any name fits.

## The file

`data/defs/Personas/Personas.json`, everything she says after the scene ([scenes.md](scenes.md)):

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

A quest's step can wait for a talk: goal `Ask` with the `topic`'s id ([story.md](story.md)).

## In the game

- Found when the quest whose def has `"persona": "ShipPersona"` is done (`Story_ShipCore`). Saved with the quests.
- **Its page** (`CharacterProfilePersona.cpp`): the last tab, there once it is found, with the number of things not read yet. Left: who it
  is and what next. Middle: everything it has said, with the day. Right: what it can be asked; an answered question moves to the
  middle for good.
- **On the screen** (`UPersonaSpeechSubsystem`): what it says by itself stands low in the middle for as long as it takes to read, in
  both views, never over a scene or a menu. `Persona.UI 0` hides it.
- Sim: `Persona.h/.cpp` (methods of `QuestSystem`), `Snapshot::persona`, `QuestCommand` with `ask` (`kind` = topic), `heard`, `givePersona`; event
  `PersonaSpoke`. Tests `PersonaTests.cpp`; smoke `profile` opens the page and asks one question.
