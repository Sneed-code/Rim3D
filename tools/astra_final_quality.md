# FINAL QUALITY: how every Astra/Neon art job works  [sneed's standing rule, 2026-12-15; wins over anything else]

sneed rejected a set of rushed drafts (angular cushions, pinched fabric, repetitive wood grain, flat panels, thin
detail). This job is not a draft and has no deadline. **Make it to the standard of a current AAA photoreal game and
keep working until it is finished.** There is no "lower detail to finish the batch", no "do the review once", no
placeholder, no "simplified" or "approximate" part. Do not stop early to save time or tokens; save them only by not
redoing work that is already good. Never write a missing quality into the report as an excuse: fix it instead.

## 1. References first
Before modelling, study how the real thing is built: proportions, parts, materials, joints, fixings, how it wears.
Use reference pictures in this folder; if this machine has internet, look at real photographs too (do not copy any
game or product, no logos). Write a short `refs.md`: real sizes, how it is made, what wears where.

## Reference images are the target (sneed's standing rule)
When this job gives reference or concept images (ref.png, concept.png, concepts/, reference pictures, an approved
picture of any name), **the result must look like them**: same shapes, proportions, parts, colours, materials and
mood, at photoreal quality. Every refinement pass starts with a **side-by-side render** of your asset next to each
reference, from the same angle and similar light (save them as `compare_<pass>.png`), then a list in `critique.md` of
every visible difference, then the fixes. Keep iterating until a viewer would say it is the thing in the picture.
Change something from the reference only where the brief or the game's rules require it (size, footprint, sockets),
and say so in `critique.md`. A job with references is not finished while a visible difference remains.

## 2. Build
- **Geometry**: accurate real proportions; every real part its own piece (frames, panels, cushions, legs, hinges,
  bolts, welds, seams, stitching lines); real bevels on every edge (no razor edges, no blocky boxes); real thickness on
  sheet, glass and fabric; believable joints (mitres, welds, dowels, brackets); no floating or intersecting parts.
- **Soft things are sculpted**: cushions and mattresses with rounded volume, compression where sat or leant on,
  piping, seams, wrinkles and folds that follow the load; draped fabric falls with gravity; asymmetry and
  imperfection, never pinched or angular.
- **Materials (PBR)**: physically correct values (metal is metal, wood is wood), correct texture scale for the real
  object (no stretched or giant grain), **texel density at least 1024 px per metre** on anything seen from 1-3 m.
- **Textures**: detailed colour, normal and roughness maps (ORM), height/displacement detail baked into the normal
  where it matters; no visible repetition at 1 m, 3 m or 30 m (break tiling with macro variation, unique bakes or
  masks); no baked lighting in base colour.
- **Weathering where it really happens**: dirt in recesses, wear on edges and where hands and bodies touch, scratches,
  sun fade, rust at fixings, mould/algae low down and in shade (hot, wet tropical world).
- **Wet**: a `T_<Name>_WetMask.png` (white where rain wets and darkens the surface, black under cover and on
  glass/inside), or the job's own wet rule if it gives one; the game makes surfaces glossy and dark in rain.

## 3. Refine: passes A, B, C, then stop unless something visible is left
After the first full build, run this loop. Each pass must have a named purpose and a list of specific defects to fix.
- **Pass A, form**: geometry, proportions, construction, silhouette, bevels, joints, soft-body shapes.
- **Pass B, surface**: materials, texture scale and resolution, normal/roughness detail, tiling, weathering, wet mask.
- **Pass C, inspection**: render each asset (Cycles) in **three lights** (hard noon sun, overcast/soft, warm interior
  or dusk), **close-ups at full resolution** of the most detailed and the most exposed areas (open the PNGs at 100 %),
  and a **game-distance** view (the player's camera at 3-8 m, plus 30 m for big things). Look as a picky AAA art
  director. Write **every** defect you see into `critique.md` (pass number, defect, fix) and fix them **all in this
  pass**, including the small ones only visible at 100 %: batch them, do not save them for later passes.
- **After pass C, decide in one line in `critique.md`** ("Pass D needed: ..." or "Stop: ..."). A pass D (and E) is
  for a defect that **is still there after the C fixes** and is one of:
  1. visible in the three-light renders or at game distance (shape, proportion, material, colour, tiling, weathering);
  2. a visible difference from the reference images;
  3. a functional fault: floating or disconnected parts, clipping or gaps, out of bounds, broken sockets, pivots,
     break groups, export or re-import fault, a failed acceptance check.
  A defect that only shows in a 100 % crop and is cosmetic (a scratch direction, one stray strand, a tiny seam) is
  fixed in the pass where you found it, with **no new full review round** for it.
- **Later passes re-render only what changed**: re-render the pieces you touched (same angles and lights) and reuse
  the accepted renders of the rest; do not rebuild or re-render the whole set for one piece.
- **Cap: 5 passes (A-E) per job or part.** More only for a failed acceptance check or a functional fault (item 3),
  and say which in `critique.md`. Polishing past the cap does not happen: if something visible still needs work at
  the cap, write it in `critique.md` under "Left for a follow-up" so Claude can queue a small focused job.
- **Stop when**: no visible defects; it matches the reference images in shape, look and quality; it looks
  convincing at its viewing distances. Never regenerate parts that already pass; change only what the critique names.
- This is not a lower bar: every flaw you can see still gets fixed. It only stops repeat review rounds that change
  nothing visible (sneed's 2026-12-16 audit: passes after the third changed under 0.3 % of the compare sheets in most
  parts while costing about a fifth of the Astra quota).

## 4. Final validation
Export as the job says, **re-import the exported files into a fresh Blender scene** and render them again (the
contact sheet comes from these re-imported files): materials, textures, normals, scale, pivots and parts must survive
export. Then run the job's own acceptance checks. `critique.md` stays in the delivery (sneed's record of the passes).

## 5. If the job stops before finishing
If this folder already holds your work from an earlier run (progress notes, scripts, renders, critique.md), read it
and carry on from where it stopped instead of starting again.
