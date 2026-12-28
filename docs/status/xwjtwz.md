# White tree trunks (2026-12-25)

sneed's playtest pictures: every oak and poplar had a plain white trunk. Unreal only (`TerrainSubsystem`, `SmokeTest`); no data,
no art step, nothing to rerun or copy on the PC.

- **Cause**: since the wind for simple-shape plants (b71f8acc, 2026-12-14) `LoadPlantVisuals` put `M_PlantShapes` on the first
  material of every plant with a single `visual.mesh` (oak, poplar, berry bush). That material draws vertex colours, which a model
  doesn't have: white bark, while the leaves (second material) kept their picture. Not the parameter collections fixed in 727: that
  was a second fault with the same look. The plant library (730) hides it for most trees, not for the share that keeps the old look.
- **Fix**: only plants made from shapes get it (`FPlantVisual::bShapes`).
- **Check**: `UTerrainSubsystem::CheckPlantPictures` lists plant and rock materials drawn without a colour picture; every smoke
  test with a map fails on the list (`docs/design/terrain.md`).
- **Not compiled in Unreal, not seen in the game yet.** To look at on the PC: brown bark on oaks and poplars in any smoke picture
  with trees; "Plant drawn plain" and "Plant picture not known" lines in the log. If the new check fails a test, the named
  material really has no picture: fix that one, don't loosen the check.
- The oak and poplar are old Poly Haven stand-ins without wind sway; their leaves never swayed.

Gate (pr-lessons): 1 none of the numbers or rules changed; 2, 20, 21 no new scene; 3 to 5 no timing; 9 no new engine header,
`GetTextureParameterValue` is used the same way in `WreckSubsystem.cpp`; 10 pointers read at once, none kept; others don't apply.
