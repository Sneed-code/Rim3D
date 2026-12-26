# Force field bubbles

sneed 2026-12-26: "largely transparent like a force field as bubble spherical around them. when a projectile hits it it lightens the
point to stop it, focusing the energy like in RimWorld". One look for every force field: shield belts ([shield-belts.md](shield-belts.md)),
war machines' and clusters' domes ([mech-warfare.md](mech-warfare.md)), the seraph's magnetic field ([monsters.md](monsters.md)).

- **Drawn by** `UFieldBubbleSubsystem`. Whoever draws the owner calls `Hold(owner, centre, radius, up, fill, tint)` every frame, up or
  not and also while paused; not told for two frames, the bubble goes. Use the sim's own middle and radius, so that shots stop where it is seen.
- **Hits, breaks, coming up** it takes itself from the sim's `Belt*` and `Dome*` events. A field without events calls `StrikeAt`.
- **Look** = `Rim3DEditor/FieldBubbleShader.hlsl`, the whole code of `M_FieldBubble`: added light on a smooth ball, nearly clear, a soft
  round rim, faint lines of force and six-sided cells about 12 cm wide whatever the size. A hit draws the field together to that point, holds
  it white hot a moment and lets go in a ring (the last four hits). Coming up it closes from the ground to the top in 0.9 s; broken, it
  flares and falls apart cell by cell in 1.1 s from where it was struck last. Nearly empty, it flickers and turns greener.
- **As bright at noon as at night** (EyeAdaptationInverse). `FieldBubble.Gain` and `FieldBubble.Far` are console variables.
- **Art step** `belt-art` (`-run=BeltArt`): `M_FieldBubble`, `SM_FieldBubble`, the belts' webbing.
- **Film it without Unreal**: `python3 tools/fieldbubble/film.py <scene.npz> <out.mp4|png> <script.json>` compiles the same shader for the
  processor. The scene (picture, depth, camera) comes from `tools/shieldbelt/look.py` with `SCENE=<file>` set.
- **Smoke** `belts` (Debug, "Shield belts").
