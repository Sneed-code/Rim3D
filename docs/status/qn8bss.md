# Earlier story text written again with FR1, kept beside the old (2027-01-02)

sneed 2027-01-02: redo all earlier text with FR1 (the AI Studio instruction sneed picked for chapter seven), to compare. Sits on `qivse2` at `a5e8601ff`.

- **Nothing in the game has changed**: `data/defs` holds the old words until sneed has picked. The new ones wait in `tools/story/fr1/<batch>.json` as old/new pairs.
- Covered: main quest one to six, temple, the stranger, Tamsin, ship's papers, ruins, side quests, radio jobs, surprises, travellers, peoples,
  newcomers, events, letters, feasts, backstories (nearly 1,500 lines). Not chapter seven (done already).
- **To put a part in**: `python3 tools/story/fr1.py apply <batch ...>` (`list` names the batches). It only touches a line that still has its old words. Then
  `check_defs.py` and the tests. Checked once with every batch in: `check_defs.py` passes. No sim build or tests run with the new words.
- To write more: `fr1.py ask`, paste in AI Studio (FR1, Neon, thinking High), `fr1.py take`. `fr1_show.py <folder>` makes the side-by-side pages.
- Pages for sneed: project files `qn8bss/`. Suggested: FR1 for quests, calls, ruins, jobs, newcomers, backstories; old words for the scene in the wreck,
  monsters and letters, peoples' sayings and feasts.
