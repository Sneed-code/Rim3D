# Wall kits (sneed 2026-12-14; docs/design/wall-kits.md)

Briefs for the photoreal wall kits. Each kit is a set of pieces (blocks, planks, logs, steel sheets, frame members) that
the game lays out piece by piece (`ColonySim/WallKit.h`).

- Neon (gemini-4-neon-high): `WallKit_WoodPlank`, `WallKit_WoodLog`, `WallKit_Sandstone`, `WallKit_Granite`,
  `WallKit_Limestone`, `WallKit_Marble`, `WallKit_Slate`.
- Codex Astra 6.3 (gpt-6.3-astra, reasoning high, sneed's call for this kit): `WallKit_Steel` and the steel wall sounds
  `WallSounds_Steel`.

`make_briefs.py` joins `_wallkit.md` (+ `_masonry.md` for stone) and the kit's own brief into the full brief each run gets.
`run_walls.ps1` runs them on the PC (Neon 4 at a time and Astra 2 at a time, below normal priority) and copies the
results into the Codex models folder.
