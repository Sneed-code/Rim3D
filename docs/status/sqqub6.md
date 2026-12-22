# Status: video mocap clips (branch claude/project-thread-sqqub6)

2026-12-21. Omni and Muse dummy videos turned into game clips, all in the cloud (no PC GPU).

- FlowHMR (RGB MoCap) runs on cloud CPU: `tools/mocap/cloud/` (kit in project files `Mocap/cloudkit/`), about 22 min
  per take. All 59 videos done (3 cloud machines, about 9.5 h). Results in project files `Mocap/cloud_out/`.
- `tools/mocap/clip_clean.py` + `assets/mocap_clips.json`: cut, centred, loops seamless and in place, pairs keep
  their offset. Cleaned FBX (with body mesh) in project files `Mocap/clean/<Name>/`; one contact sheet per batch in
  `Mocap/cloud_checks/batch1..8*.jpg`.
- 96 clips registered in `assets/animations.json` (`tools/mocap/register_clips.py`), check_defs passes.
- Dropped after the sheets: MechClimbInOut (mech hides the body), PairRescueCarry (bodies tangle, lift never
  solves), LieDownBed + SleepBed (solve tumbles under the sheet; Mixamo sleep clips stay), WatchTv (seated part never
  settles; Mixamo sitting idles cover it). Horseshoes and Shower are one-shots.
- Still to do at PR time: copy `Mocap/clean/<Name>/<Name>.fbx` to `C:\Dev\Rim3D\game\Saved\Mocap\<Name>\` on the
  PC before the art step runs, and the Unreal hook-up table (planned in `docs/design/mocap-clips.md`, needs a PC
  compile). No PR until the PR line is clear.
