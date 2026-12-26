# Story text rewritten with Neon (2026-12-26)

sneed 2026-12-26: lore and game text come from Neon (Gemini) in AI Studio in the browser, told to swear. Words only: plot, names, facts,
choices and triggers are as they were. No sim or Unreal code. Sits on `claude/project-thread-vxlrzf` (main quest three).

- Rewritten: main quest three (calls, remarks, scene, item), the ship's papers and recordings (`StoryLogs`), the ruins (`SiteTales`), all radio
  jobs with their endings and turns (`QuestTexts`), the small quests and travellers (`Quests/`), what each people says and believes (`Customs`).
- **Left alone**: Tamsin (her scene and `Personas`), backstories, gatherings, convoys, the Party Line's rules, letters.
- Neon's answers were edited by hand: facts it dropped were put back, and the old joke stayed where it was better.
- **New or changed text goes the same way**: `tools/story/neon.py ask <batch> <file>` writes the prompt (brief and notes in `tools/story/neon/`),
  `take <batch> <answer>` checks slots, length and forbidden words, then puts the answer into the defs. `list` shows the batches.
- Voice lines recorded from the old words, if there are any, no longer match.
