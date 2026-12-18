# Rules for every Astra backlog job  [Codex Astra 6.3, HIGH]

You work alone and nobody will answer questions: make every decision yourself. Finish the whole job to final quality
(the "FINAL QUALITY" rules appended to this brief win over everything else): take the time it needs, iterate until it
is finished, never hand in a draft. Keep your final report terse.

## The game
Rim3D is a 3D colony game (RimWorld-like, Unreal 5 with Nanite) on a hot, wet tropical frontier world in the far
future. Look: **photoreal, AAA current-gen, NOT stylised, NOT low-poly, NOT toy-like**. Original design: copy no game.
No text or logos except small generic stencils and numbers.

Realism checklist: real bevels on every edge; bolts, rivets, hinges, welds and grates as geometry where seen within
3 m (normal map beyond); real thickness on sheet metal, glass and fabric; no floating parts; no flat untextured areas;
roughness variation (wet glossy, dusty matte); believable wear for the place (rain streaks, mould and algae low down,
red-dust splash near the ground, rust at fixings, chipped paint on edges); no baked lighting or AO in base colour; no
visible tiling at 3 m or 30 m.

## Files
- Blender (installed on this PC; call it from the command line, no GUI). Units metres, Blender +Z up, front faces
  -Y, origin at the centre of the footprint at the bottom (z 0) unless the job says otherwise. Export glTF binary
  (`.glb`) with Blender's exporter at default settings (Y-up in the file), transforms applied (scale 1).
- Never let Blender or any other program open a window on this PC (it steals the owner's typing). Start Blender from Python with `subprocess.run([...], creationflags=0x08000000)` (CREATE_NO_WINDOW), or in PowerShell with `& $blender ...` inline; never `Start-Process` without `-WindowStyle Hidden`, never `start`.
- Textures you make yourself (Blender nodes baked to images, numpy/Pillow); no downloads. PNG sets per material:
  `T_<Name>_BaseColor.png` (sRGB), `_Normal.png` (OpenGL +Y), `_ORM.png` (R AO, G roughness, B metallic),
  `_Emissive.png` only where something glows. 2048 px for small items, 4096 px for anything a metre or larger;
  texel density at least 1024 px per metre on surfaces seen from 1-3 m. Embed the images in the GLB too.
- Every mesh watertight with outward normals, no n-gons, clean non-overlapping UV0.
- **Collision**: the game measures each model's solid shape itself after import, so keep geometry closed and
  avoid thin hanging bits outside the main silhouette; list in `manifest.json` `"solid"` a short description of the
  solid parts (boxes/cylinders in metres) the measurer should end up with.
- **Breakage**: every building piece also ships pre-fractured chunks `<Object>__C01`, `__C02`, ... (closed, origin at
  its own centre, together rebuilding the intact piece) breaking like the real material (concrete into lumps with
  bent rebar, timber along the grain, steel bending and tearing). 4-12 chunks by size. Weapons and mechs don't need it.
- Sounds (only where the job asks): 48 kHz 16-bit WAV, made yourself (synthesis, layering, filtering in Python/numpy);
  no downloads; 3 or more variations per cue, named `<Cue>_01.wav` ...; peak -1 dBFS, no clicks at start/end; loops
  loop seamlessly.

## Deliver (in this folder; the game's import scripts read these names)
- the GLB(s), `textures/` (or the PNGs beside the GLB if the job says so), `manifest.json` (every model: file, size in
  metres, objects/parts with pivots and what they do, animations with frame ranges, sockets, materials, solid, chunks),
  `contact_sheet.jpg` (Cycles renders of the re-imported export: front, back, side, 3/4, full-resolution close-ups of
  the most detailed areas, a game-distance view, the three inspection lights, and a person-height 1.8 m scale figure
  beside it; one sheet for the whole job), `critique.md` (the refinement passes), `REPORT.md` (max 40 lines: what you made, triangle counts,
  anything you could not do). Put your scripts in `scripts/` so the job can be rerun.
- Triangle budgets: small item up to 60k, weapon up to 150k, building piece up to 120k, large machine up to 300k.
- Keep the run's working files tidy; delete temporary renders bigger than 50 MB.
