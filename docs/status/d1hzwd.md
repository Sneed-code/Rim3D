# Skin rules (2026-12-23, branch d1hzwd, on top of mks6fz-empire)

Every pawn gets nails, knuckle and palm creases, veins, redder fingertips, knees, elbows, ears and nose, freckles, moles, arm and
leg hair, age lines and a little sheen, by one set of shared rules (`docs/design/skin-rules.md`). Five new face sliders. Sunlight now
shines through ears and fingers. No scars, tattoos or jewellery by chance.

- **PC:** new art step `skin-rules` (about 2 minutes, after `makehuman-bodies`). No body, garment or other step has to run again for it.
- **Smokes:** `creator`, `newgame`. Look at a hand, a foot and a face up close, at 10 m, and an ear against the sun.
- **Not compiled in Unreal yet.** `uecheck` passes and the shader text compiles as HLSL in the cloud; looks were checked in Blender.
- Sun transmission is the one change that touches every scene; if it costs frames, it is one line in `SkySubsystem.cpp`.
- **Tick box** "New skin detail" (character screen and Settings, `Pawns.SkinDetail`): live, off is the old skin exactly.
- **Second round, all inside the tick box:** sharp mottling, no white doll skin, softer nails that differ per person, lip colour over the
  inner lip edge into wet gum pink.
- **Before and after pictures (promised to sneed):** smoke `newgame`, phases `newgame_skin_*_old` and `newgame_skin_*_new` (face with
  MetaHuman eyes, lips, hand, foot; fair and dark; about 45 s more). Put the pairs side by side and send them to sneed. Check the
  camera really frames the hand and foot: the aim is by bone and has never run.
- Hook for body builds: `MuscleNormal` and `MuscleDefinition`.
