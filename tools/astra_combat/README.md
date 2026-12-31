# Combat motion pass with Codex Astra 6.3

sneed 2026-12-14: Astra reviews and fixes every melee attack animation, how every weapon is held and gun spray
patterns, hit reactions/staggers and sliding when hit or interacting. Three jobs run at once on sneed's PC, each in its
own clone `C:\Dev\Rim3D-astra-<area>` so they never touch each other or the game folder:

- `melee.md`: every melee attack clip and moveset.
- `hold_spray.md`: weapon holds and gun spray patterns.
- `hits.md`: hit reactions, staggers and sliding.

Each brief is `_rules.md` (the shared rules) + the area file. `run.ps1` (PowerShell, below normal priority) starts
`run.sh` (Git Bash) from `Rim3D_Codex\_combat\tools`; results land in `Rim3D_Codex\_combat\<area>\` (`<area>.patch`,
`REPORT.md`, previews, `codex.log`). Model `gpt-6.3-astra` only (any other model in the run header is stopped), effort
high. A Claude thread reviews the patches once, merges them on its branch, builds and tests.
