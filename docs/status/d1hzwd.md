# Skin rules (2026-12-23, branch d1hzwd, on top of mks6fz-empire)

Every pawn gets nails, knuckle and palm creases, veins, redder fingertips, knees, elbows, ears and nose, freckles, moles, arm and
leg hair, age lines and a little sheen, by one set of shared rules (`docs/design/skin-rules.md`). Five new face sliders. Sunlight now
shines through ears and fingers. No scars, tattoos or jewellery by chance.

- **PC:** new art step `skin-rules` (about 2 minutes, after `makehuman-bodies`). No body, garment or other step has to run again for it.
- **Smokes:** `creator`, `newgame`. Look at a hand, a foot and a face up close, at 10 m, and an ear against the sun.
- **Not compiled in Unreal yet.** `uecheck` passes and the shader text compiles as HLSL in the cloud; looks were checked in Blender.
- Sun transmission is the one change that touches every scene; if it costs frames, it is one line in `SkySubsystem.cpp`.
- Hook for body builds: `MuscleNormal` and `MuscleDefinition`.
