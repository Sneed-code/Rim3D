# t39zkd: panther-kin and wolf-kin (2026-12-23)

Branch on top of `claude/project-thread-mks6fz-empire` and the harpies (x9nzvn); no PR until the line is clear. Design: `docs/design/kin.md`.

- **What:** any pawn, woman or man, can be a panther-kin or wolf-kin: animal head with the full set of face units, short fur in the
  skin, ears, tail, claws, paws, own skin tones; eight coats; sliders and colours on the character screens. Two lineages (looks only).
- **Second art pass** (sneed: "blocky", "they need ear canals"): heads nearer the scans, real ears, bodies of their own, longer fur.
- **Merged in:** the finished body builds (3ior03, 97b91c95). Heads looked at on the obese and massive bodies: necks join.
- **Ears, third pass** (sneed: "no canal tho. just the skull"): the skull opens under each ear into a lip and a funnel.
- **Checked in the cloud:** sim build and tests, `check_defs`, `uecheck`, the parts build in Blender for both bodies. **Never compiled in Unreal; seen only in Blender pictures.**
- **Needs on the PC:** `assets/raw/kin` (not in Git; `t39zkd/kin_pack.zip` in the project files), then creator-bodies, garments-fit,
  kin-parts, makehuman-bodies, makehuman-garments, kin-art, suit-art. The long ones are the harpies' too: run them once for both.
- **Look at first in Unreal:** coat close up and at 10 m, lids over the eyes, mouth while talking, locks at collars and cuffs, claws on a
  gun grip, tail under coats and when sitting, headgear over the ears, cost of a crowd of kin.
- **Shared code touched:** the skin material (`AddFur`), `PawnActor` (kin parts follow the body's shapes), and `CreatorApply` now calls
  `SetHarpy`: on the harpy branch nothing called it, so harpies would not have shown.
- **Not in yet:** strengths and weaknesses, kin in the world or among joiners, tail and ear motion of their own.
