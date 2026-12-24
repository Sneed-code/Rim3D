# klsapb: lizard-kin (2026-12-24)

Branch on top of `claude/project-thread-mks6fz-bodies` (kin, harpies, builds, eyes); no PR until the line is clear. Design: `docs/design/kin.md`, "Scales".

- **What:** any pawn, woman or man, can be a lizard-kin: head shaped on a real lizard scan, 87,000 to 90,000 scales in the skin, slit eyes, claws, horn crest,
  forked tongue, heavy tail, no hair; four colourings (green, sand, black, rainbow agama). Lineage `LizardKin`, looks only. The pawn's body is unchanged.
- **Shared code touched:** `KinMaterials.h` and `M_KinSolid` have a `KinScales` switch (fur is as before when it is 0); `KinArt.h` rows have `bScales`;
  `mh_kin.py` lets a kin have its own hands and feet. Headgear now keeps its own shape on every kin's head (`fitted`), and scaled kin can get no hairstyle,
  body hair or pubic hair (`CreatorHairless`).
- **Checked in the cloud:** both sexes in all four colours from far, 10 m, 2 m and eye distance; tank top, trousers and the M1 helmet; thin, heavy and muscular
  builds; blink, smile, funnel, frown, wide eyes, open jaw; every claw rooted in its finger or toe; sim tests, `check_defs.py`, `uecheck.py`. **Never compiled in Unreal; seen only in Blender pictures** (`tools/kin/preview.sh`).
- **Needs on the PC:** `klsapb/lizard_pack.zip` from the project files, unzipped at the repo root (gives `assets/raw/kin`, not in Git), beside `kin_pack.zip`; then the
  same art steps as the other kin, once for all.
- **Look at first in Unreal:** scales close up and at 10 m (glitter would mean the height fades too late), the seam of tail and back, eyes glancing to the
  side, the crest under hats.
- **Not in yet:** strengths and weaknesses, lizard-kin among joiners or in the world. Gore on scales is checked by the thread "Check gore on every race".
