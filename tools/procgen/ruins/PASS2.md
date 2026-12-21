# RW pass 2 (last pass) — review of pass 1 by Claude

Pass 1 is good: clean build, 7/7 tests, sensible archetypes and data. Fix these, keep everything else.

Answers to your open questions:
1. Roads first: yes, ruins avoid roads (`placeMapRoads` before features); write it in integration.md as the plan.
2. Yes: truncated walls seed BuildingHoles hits at map-gen so wall holes/rebar show on load.
3. Yes: add multi-storey ruined shells (collapsed upper floors, broken stairs, slab hanging on rebar) for
   prewar_bunker and industrial_yard, plus a 3-4 storey city tenement shell (Thalassa outskirts).

Look (previews 01-06):
- Colony house reads as isolated spiky pillars. Real collapse: long runs of wall broken to ragged stepped tops,
  door/window openings still legible, one or two gable ends standing, roof timbers/sheet fallen INSIDE, rubble
  cones at the foot of breaks (volume roughly equal to missing wall), not scattered cubes.
- Crash site: the trench must read: deeper gouge (1.5-3 m) with ploughed soil berms, hull broken in 2-3 sections
  along the track, scorched ground fan, uprooted/snapped trees at the entry, small debris thinning with distance.
- Battlefield: too sparse. Add trench lines (zigzag), foxholes, sandbag walls, wire, shell craters overlapping in
  clusters, burnt vehicle, spent casings decals, a destroyed bunker; age decides overgrowth.
- Overgrowth: tropical — vines up walls, saplings/palms through floors, moss on north-shaded faces, roots lifting slabs.
- Variety: each archetype should give clearly different results per seed (shape, size, orientation, state).

Previews:
- Camera too far, sites are tiny. Frame each site to fill ~70% of the image; 3/4 view at ~35 deg plus one top view.
- Use real scan colours: download 1K diffuse maps of the Poly Haven sets you chose (dl.polyhaven.org works from this
  machine) and use them on the stand-ins (box-projected), so the look can be judged. Keep render time modest.
- Make a pass1 vs pass2 side-by-side sheet `out/previews/pass1_vs_pass2.jpg`.
Update REPORT.md (what changed in pass 2) at the end.
