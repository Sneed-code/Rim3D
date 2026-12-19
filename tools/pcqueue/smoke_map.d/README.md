# Extra smoke rules, one file per PR

Add a new smoke rule here in a file of its own (for example `wall-holes.json`), not in `../smoke_map.json`:
every PR editing that one file made the next PRs clash on merge. The PR test line reads `smoke_map.json` and then
every `*.json` here in name order (`ptSmokeMap` in `../prtest.py`). Same shape as `smoke_map.json`:

```json
{"rules": [{"paths": ["game/Source/Rim3D/*WallHole*"], "smokes": ["holes"]}]}
```

A file may also add names to `"full"` (the nightly set). The same rules apply as in `smoke_map.json`: game code and a few
data files only, globs tied to a folder and a real file name, and never a play mode (`gunrange` only with
`-GunRangeScript`, `battle` only with `-BattleMinutes=3`, never `creator`, `showcase` or `duel`). `tools/tests/test_prtest.py` checks it.
