# x9nzvn: harpies (2026-12-23)

Branch on top of `claude/project-thread-mks6fz-empire`; no PR until the line is clear. Design: `docs/design/harpies.md`.

- **What:** any woman pawn can be a harpy: wings, bird legs with bending toes (flat foot or raised ankle), ears swept back, scales in the skin. She stays the
  pawn; every body slider, garment and motion still applies. Women only. New leg and arm length sliders for every pawn.
- **Not in yet:** flying, foot attacks, harpies in the world or in random joiners.
- **Checked in the cloud (12-23):** the sim build and its tests, `check_defs`, `uecheck`, `check_follow.py` (17 body settings and every
  harpy slider). **Never compiled in Unreal; seen only in Blender pictures**, and the leg was fitted by `mh_limbs.py` but not yet through the
  whole garments step.
- **Needs on the PC:** `assets/raw/harpy` (not in Git; the pack is in the project files, `x9nzvn/harpy_pack.zip`), then the art steps
  creator-bodies, garments-fit, makehuman-bodies, makehuman-garments, harpy-art and suit-art. The first two take long: every body
  slider and garment is made again because `mh_export.py`, `mh_garments.py` and `mh_limbs.py` changed.
- **Look at first in Unreal:** the wing seat on the back while walking and sitting, the scale line under trousers and power armour,
  toes closing as a foot lifts, height of the hips with longer shins and with a raised ankle, how a raised foot bends while walking, headgear over the ears.
- **Touches shared code:** `MakeHumanAnimInstance` (limb lengths for all pawns), the garment and suit materials (the cut line).
