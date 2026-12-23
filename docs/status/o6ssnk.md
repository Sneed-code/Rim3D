# o6ssnk: stop the Codex art chain rerunning in every PR test (2026-12-21)

- Measured on the PC line's logs (PRs 646 649 678 705 709): each PR test spent ~35 min rerunning codex-models,
  then codex-art, solid-shapes, breakables (and animal-art, gun-art after them), whatever the PR changed. Cause:
  codex-models fingerprinted the whole Rim3D_Codex folder, which Megascans and the Astra `_backlog/_polish/_cloud`
  work folders change all day (20,000+ files in 2 days). It even reran on a retest in the same copy.
- Fix: art step key `rawSubdirsFrom` (tools/update.py `raw_subdirs`); codex-models lists only the model folders
  `assets/codex_art.json` "prep" names (and their "from"). Unreadable table = list everything (rerun, never skip).
- Checked read-only on the PC: 502 of 601 named folders present, 16.8k of 69k files listed, none changed since 12-17.
- Runs codex-models once more (new fingerprint), then only when a used model or the table changes. Also speeds up
  sneed's game updates.
- Timing facts: fresh-copy compile 9-12 min, incremental ~2 min, Content mirror < 1 min. A reused test folder
  alone would save ~10 min per PR (plus disk: failed/closed PRs' copies pile up on C:).

## Second push (after the first PC test, 2026-12-21 night)
- The PC test failed on `makehuman-clips`: Unreal died 1 s after start on its busy cache state (Zen), not on this fix.
- Found with it: test copies never had game/Saved/Mocap (748 hand-made clip files, only in C:\Dev\Rim3D), so
  makehuman-clips deleted the game's clips folder and imported nothing, "passing", in every test copy (sleep-poses and
  melee-clips too). Smokes in copies ran without any animation clips.
- Fixes in tools/update.py: `playFolderOnly` copies missing hand-made files from the game folder into a copy (never
  overwrites); a step that ends well without its `makes` fails loudly; Unreal steps 15 s apart, retried only on the Zen
  busy-state crash. Line code (backlog.py) unchanged.

## Third push (2026-12-22)
- Second PC test: sleep-poses, melee-clips, makehuman-clips failed: the seeded mixamo.json lists clips by absolute path
  into the deleted C:\Dev\Rim3D-bodies (the scripts write absolute paths). update.py now makes such paths relative
  to the repo in every folder before steps run (backup <file>.before-relative, times kept, idempotent).
