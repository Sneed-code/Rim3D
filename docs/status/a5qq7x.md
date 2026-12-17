# Status: PR tests failing all day (2026-12-17)

**Cause.** Blender was upgraded from 5.2 to 5.3. `tools/update.py` (and the MakeHuman tools) looked only for
`Blender 5.2\blender.exe`, so the `codex-models` and `makehuman-bodies` art steps quietly "waited" (needs blender)
instead of running. New Codex building art (Batch 24 decor, Biosculpter arms, ...) was never made on the PC, so the
`buildings` smoke failed on main itself, and every game PR tested on the PC failed that smoke, whatever it changed.

**Fix.** `update.py` finds the newest installed Blender (or `BLENDER` if set), and a step that cannot run because a
tool is missing now counts as a failed art step (loud `ERROR:` line, update exits 1) instead of a silent skip.

**Queue simplified for good (runner v16, sneed's decision).** PR tests run one PR at a time: test, merge in the same
job, check GitHub shows it merged, queue the game update, next. No batches, compile gate, blame reruns or idle main
builds. A passed PR that can't be merged fails loudly (`PASSED BUT NOT MERGED` in problems.log and a PR comment).
GitHub calls use the stored git token (no 60-an-hour limit). `docs/setup/pcqueue.md` describes it.

**Next.** After merge: update `C:\Dev\Rim3D` (runs codex-models, codex-art, makehuman-bodies), then retest the queued
game PRs.
