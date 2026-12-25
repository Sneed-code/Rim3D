# The ship's persona: a scene, its page, the quest that opens talents, data pads (2026-12-24)

sneed 2026-12-24: the quest after investigating the ship opens the talents and gives the first point even at level 1. The ship's AI is
a persona in the ship's core, taken along for good, with its own page on the character screen, and guides the story; the Ordo
Historia is a text on data pads. On top of `mks6fz-progress`. Built and tested in the cloud, **never compiled in Unreal**. No PR until
the line is clear. Design: `docs/design/persona.md`, `scenes.md`, `story.md`, `talents.md`.

- **Replaces** the first version of this branch (a gynoid called the Ordo Historia): her model stays in `tools/story/` unused, her entries are out of
  `codex_art.json`, Solids, Things. A copy of the branch packed earlier must be merged again, not kept.
- **Standing**: the player's character never speaks; a woman narrator says her thoughts. The persona is **Sabine**, a she with a woman's voice
  (sneed 2026-12-25; first version "Dunnage").
- Sim: story chapter 3 `Story_ShipCore`, side quest `Side_DataPack` (`side`, `teaches`), `Personas` defs, `Persona.h/.cpp`, `use.becomes`, event
  `PersonaSpoke`, save sections quests 6 and sites 4 (older saves load).
- Unreal: `UFilmSubsystem` (parts can also be lifted and taken away), `UPersonaSpeechSubsystem` and `CharacterProfilePersona.cpp` (new), sixth tab on
  the profile.
- Models: `tools/story/core.py`. **Before the PC test** unpack `9fzws3/ship-core-models.tar.gz` (project files) into `Rim3D_Codex` (not
  `ordo-models.tar.gz`); art steps codex-models and codex-art make the rest.
- Smokes: profile quests load. Look at: `Scene.Play ShipCore` from start to end; the moving copy stands exactly where the still one was;
  the shutters open outwards; the core is gone after the scene; the page's three columns at 1080p and on a wide screen; a line on
  screen when it speaks by itself, clear of the health and weapon boxes; hold Space; a save made just after.
- Voices: each line can name a sound with `voice`.
