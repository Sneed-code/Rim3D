# Status: motion clips and references from Grok videos (branch claude/project-thread-i36rct, on top of 58ea81)

2026-12-27. sneed has a free Grok plan (about 100 ten-second videos a week). Used for motion capture source videos and for reference
videos (weather, fire, collapse, water, vehicles, animals). Which clip is for what: `docs/design/mocap-clips.md`, "Grok batch".

- Source videos: project files `Mocap/grok/`, and on the PC `D:\Archive\Projects\Rimworld-Rim3D\Grok-clips\mocap-videos`. Prompts: `Mocap/prompts/grok1.md`.
- Reference videos: project files `grok-reference/`, PC `...\Grok-clips\reference-videos`. AI pictures: good for look and timing, not proof of physics.
- Cuts: `assets/mocap_clips.json` (`grok_100` onwards). Only clips also listed in `assets/animations.json` are tracked, cleaned and checked.
- `clip_clean.py`: `hold` and `reverse` now work together (DismountTall is MountTall played backwards).
- Every registered clip passes `tools/clipping/check.py` (branch uqvyde) on its 7 bodies.

Nothing here plays in the game yet: it needs the FBX files copied to `game\Saved\Mocap\<Name>\` on the PC, the art step, and the Unreal hook-up.
No PR until the line is clear.
