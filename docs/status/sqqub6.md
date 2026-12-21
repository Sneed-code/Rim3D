# Status: video mocap clips (branch claude/project-thread-sqqub6)

2026-12-21. Omni and Muse dummy videos turned into game clips, all in the cloud (no PC GPU).

- FlowHMR (RGB MoCap) runs on cloud CPU: `tools/mocap/cloud/` (kit in project files `Mocap/cloudkit/`), about 22 min
  per take. Results in project files `Mocap/cloud_out/`, check videos in `Mocap/cloud_checks/`.
- `tools/mocap/clip_clean.py` + `assets/mocap_clips.json`: 59 videos cut into 102 game clips (loops seamless and in
  place, pairs keep their offset). Design: `docs/design/mocap-clips.md`.
- Not yet: registering the cleaned clips in `assets/animations.json`, copying them to `game/Saved/Mocap/` on the PC,
  and the Unreal hook-up table (planned in the design doc). No PR until the PR line is clear.
