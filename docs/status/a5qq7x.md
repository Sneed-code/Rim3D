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

## Part 2: the buildings smoke failed on main by itself (2026-12-17 evening)

With the art rebuilt, `buildings` still failed on main for two reasons that no PR could fix:
- The Biosculpter pod def listed an `Arms` moving part, but the Codex model has no Arms object (codex-models said
  "no object for part Arms"), so `SM_BiosculpterPod_Arms` never existed. Removed the part from the def and
  `assets/codex_art.json`.
- `Shuttle_Flyer`'s `visual.mesh` names the shuttle's art folder (aircraft are built from parts), so the item-mesh
  check always reported it missing. The check now skips aircraft (the aircraft smoke covers them).

Also in the game folder (not in Git): three old MakeHuman bodies (Woman, PetitePale, Imp) had `materials.json` paths
into a deleted copy `C:\Dev\Rim3D-bodies`, which made `makehuman-bodies` fail on the PC since November, so every PR
test redid it. Repointed to `C:\Dev\Rim3D` (backups `materials.json.bak-a5qq7x`).
