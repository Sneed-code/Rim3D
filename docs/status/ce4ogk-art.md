# Guns and mocap put together (2026-12-22)

sneed (2026-12-22) asked for the finished, parked branches to be fitted together. This is e0y45k (Astra's 26 guns, gun sounds,
polished wall kits) and sqqub6 (96 mocap clips registered) in one branch; each keeps its own note. The only clash was
`assets/codex_art.json` (main gained the star port and workshop pieces beside the guns), merged entry by entry: nothing from
either side is lost. **No PR until the coordinator says the PC line is clear.**

**Before the PR:** the 96 cleaned clips have to be in `C:\Dev\Rim3D\game\Saved\Mocap\<Name>\` on the PC (from project files
`Mocap/clean/`), and Astra's guns in the Codex `_backlog` folder; both art steps read files that aren't in Git. Merge PR 638 first:
it changes the same gun numbers (`assets/guns.json`, Batch16, Weapons, WeaponsMore).
