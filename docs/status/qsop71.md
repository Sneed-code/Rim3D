# qsop71: eyes that look (2026-12-23)

Branch on top of `claude/project-thread-t39zkd` (kin, harpies, body builds; empire up to 3ace5926); no PR until the line is clear. Design: `docs/design/eyes.md`.

- **What:** everybody's eyes move: they jump to things before the head, hop between eyes and mouth in a talk, look away, blink on their own time
  and with big looks; lids follow; fright opens the pupils (a fox's slit too). One rule for people, harpies and kin.
- **Before:** eyes near the camera drifted with the recorded actor's, aimed at nothing. Pupils already followed the light.
- **Also mended:** captured looks and expressions no longer push the eyeballs through the lids (up to 6 mm).
- **Checked in the cloud:** BodyLife tests, `check_defs`, `uecheck`, the shader maths through a shader compiler and against the real meshes; lids and
  eyes at the extremes on both bodies, all kins and every eye slider (nothing worse than at rest). The full test suite was not run (only `BodyLife` changed in
  the sim). **Never compiled in Unreal; seen only in Blender.**
- **Needs on the PC:** `makehuman-bodies` (makes `M_MH_Eye` again) and `metahuman-eyes`; the kin and harpies need the first anyway. No body is remade.
- **Look at first in Unreal:** an eye up close, still and turned (is the shell drawn in, no white rim, the glint on the turned cornea); far-off
  faces (the shell must survive the lower detail levels); a talk from 1 m; a bang near a fox-kin; "MetaHuman eyes" ticked; cost of 20 near faces.
- **Not in:** the character screen's people do not look at the player; one's own body in a mirror or photo mode looks where the camera looks.
