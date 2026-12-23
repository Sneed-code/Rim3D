# Hair, one universal rule, with Codex Astra 6.3

sneed 2026-12-15: hair keeps going spastic, flicking, snapping, clipping the body and hanging over the face; one rule
must fix every style and length. `BRIEF.md` is the complete brief for one Codex Astra run (gpt-6.3-astra only, medium
effort). `hair_job.ps1` is the single PC job (through `tools/pcqueue`): fresh clone `C:\Dev\Rim3D-hair` with Content,
Saved and plugins copied, the Astra run, its diff and report to `Rim3D_Codex\_hair\`, then `update.py --no-pull`
(compile, regrow hair) and the `hair` and `feel` smoke tests, results in `Rim3D_Codex\_hair\smoke\`. A Claude thread
reviews the diff once, fixes what it must, merges and queues the game update. `sneed_hair_over_face.jpg` is sneed's
screenshot of the problem.
