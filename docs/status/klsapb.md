# klsapb: lizard-kin (2026-12-24)

Branch on top of `claude/project-thread-mks6fz-bodies` (kin, harpies, builds, eyes); no PR until the line is clear. Design: `docs/design/kin.md`, "Scales".

- **What:** any pawn, woman or man, can be a lizard-kin: head shaped on a real lizard scan, 82,000 to 86,000 scales in mixed sizes in the skin, slit eyes, claws, horn crest,
  forked tongue, heavy tail, no hair; six colourings (green, sand, black, rainbow agama, gold, bronze). Lineage `LizardKin`, looks only. The pawn's body is unchanged.
- **Second pass (same day):** women have a head frill that spreads in anger, fear or surprise and folds when calm (`docs/design/kin.md`, "Frill"); ridges and small
  spines on the forehead, deeper scales, skin folds, wet lids. Contains `t39zkd` (kin emotes, moving ears and tails), merged in.
- **Shared code touched:** `M_KinSolid` is now two-sided foliage (light through the frill) on every kin; claws, teeth and eyes get no light through. `KinMaterials.h` and `M_KinSolid` have a `KinScales` switch (fur is as before when it is 0); `KinArt.h` rows have `bScales`;
  `mh_kin.py` lets a kin have its own hands and feet. Headgear now keeps its own shape on every kin's head (`fitted`), and scaled kin can get no hairstyle,
  body hair or pubic hair (`CreatorHairless`).
- **Checked in the cloud:** both sexes in the first four colours, a gold woman and a green man again after the second pass, from far, 10 m, 2 m and eye distance; tank top, trousers and the M1 helmet; thin, heavy and muscular
  builds; blink, smile, funnel, frown, wide eyes, open jaw; every claw rooted in its finger or toe; sim tests, `check_defs.py`, `uecheck.py`. **Never compiled in Unreal; seen only in Blender pictures** (`tools/kin/preview.sh`).
- **Needs on the PC:** `klsapb/lizard_pack.zip` from the project files, unzipped at the repo root (gives `assets/raw/kin`, not in Git), beside `kin_pack.zip`; then the
  same art steps as the other kin, once for all.
- **Look at first in Unreal:** the frill against the sun, and that claws, teeth and eyes of all kin look as before with the new shading model; scales close up and at 10 m (glitter would mean the height fades too late), the seam of tail and back, eyes glancing to the
  side, the crest under hats.
- **Second face (12-25, sneed: "great job on lizard face"):** a face close to a person's, women and men, beside the lizard's head; a sixth colouring, bronze
  (`docs/design/kin.md`, "Two faces"). In the game files as kin 5 `Skink`: the creators' kin list, the eye material's `KinEyeWhite`, `mh_kin.py`, the kin steps. Lizard-kin people
  get either face by their own number. Look at in Unreal: the white of the eyes, the lids closing on spines.
- **Not in yet:** strengths and weaknesses, lizard-kin among joiners or in the world. Gore on scales is checked by the thread "Check gore on every race".
