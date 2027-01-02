# Earlier story text written again with FR1, in the game (2027-01-02)

sneed 2027-01-02: redo all earlier text with FR1 (the AI Studio instruction sneed picked for chapter seven), to compare. Sits on `qivse2` at `a5e8601ff`.

- **All of it is in `data/defs`** (sneed 2027-01-02, decision card: "FR1 everywhere"). The old words are kept as the first of each pair in `tools/story/fr1/<batch>.json`.
- Covered: main quest one to six, temple, the stranger, Tamsin, ship's papers, ruins, side quests, radio jobs, surprises, travellers, peoples,
  newcomers, events, letters, feasts, backstories (nearly 1,500 lines). Not chapter seven (done already).
- To write more: `fr1.py ask`, paste in AI Studio (FR1, Neon, thinking High), `fr1.py take`. `fr1_show.py <folder>` makes the side-by-side pages.
- Pages sneed compared: project files `qn8bss/`.
- Words only: no sim or Unreal code, except one test that quotes a line. Voice lines recorded from the old words, if there are any, no longer match.
- Full run on GitHub at bec9b572b: two causes of failure (one scene line too long to read, one test quoting old words), both mended after it; every other finished group passed. Not run again yet: the PR line had the machines.
