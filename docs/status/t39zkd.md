# t39zkd: panther-kin, wolf-kin and fox-kin (2026-12-23)

Branch on top of `claude/project-thread-mks6fz-empire` and the harpies (x9nzvn); no PR until the line is clear. Design: `docs/design/kin.md`.

- **What:** any pawn, woman or man, can be a panther-kin, wolf-kin or fox-kin: animal head with the full set of face units, short fur in the
  skin, ears, tail, claws, paws, own skin tones; twelve coats; sliders and colours on the character screens. Three lineages (looks only).
- **Second art pass** (sneed: "blocky", "they need ear canals"): heads nearer the scans, real ears, bodies of their own, longer fur.
- **Merged in:** the finished body builds (3ior03, 97b91c95). Heads looked at on the obese and massive bodies: necks join.
- **Ears, third pass** (sneed: "no canal tho. just the skull"): the skull opens under each ear into a lip and a funnel.
- **Fox-kin and one eye rule** (sneed: "do a fox-kin variety", "are the eyes realistic i cant tell?"): fox head from a real fox model, tall ears,
  black stockings, thick white-tipped tail, four coats. All kin eyes now have fibres, two colours, a dark rim, a wet dome and dark moist lids;
  slit pupils on the fox, round on the others (`docs/design/kin.md`, Eyes).
- **Tongues** (sneed: "do those furries have long tongues? need panting animations ... licking"): long tongue that moves, panting when spent or
  hot, licking the lips and a hand, all by one rule (`kin.md`, Tongue). Found on the way: three of the leopard's claws floated behind every
  panther-kin. The wolf's was remade after sneed's look (even width, hangs over one side); and a smile would have pulled the teeth along with the mouth's corner; both fixed.
- **Ears in the game mesh** now match the approved picture: a furred foot over the seam, the coat's hairs on the ears' backs (new texture
  `Hairs` in `M_KinSolid`, normal `KinSolidNormal`). All previews go through `tools/kin/preview.sh`, which draws the game's own mesh.
- **Emotes** (sneed: "i assume furry emotes will work?"): all 39 faces drawn on the six heads. Fixed by rule: lips that folded or peeled, strong
  expressions coming apart, a jaw that opened too far. New: ears and tail move with mood (`kin.md`, Emotes). Kisses allow for the muzzle.
- **Fox model is private use only (CC BY-NC):** swap it before selling or sharing a game with fox-kin.
- **Checked in the cloud:** sim build and tests, `check_defs`, `uecheck`, the parts build in Blender for both bodies. **Never compiled in Unreal; seen only in Blender pictures.**
- **Needs on the PC:** `assets/raw/kin` (not in Git; `t39zkd/kin_pack.zip` in the project files), then creator-bodies, garments-fit,
  kin-parts, makehuman-bodies, makehuman-garments, kin-art, suit-art. The long ones are the harpies' too: run them once for both.
- **Look at first in Unreal:** ears and tail by mood (scare one, make one happy), a kiss between two kin; the tongue while panting (stand a kin in the heat or sprint it) and the hand at the mouth; the kin's eyes (new part of the eye material: pupil upright, iris filling the eye), coat close up and at 10 m, lids over the eyes, mouth while talking, locks at collars and cuffs, claws on a
  gun grip, tail under coats and when sitting, headgear over the ears, cost of a crowd of kin.
- **Shared code touched:** the skin material (`AddFur`), `PawnActor` (kin parts follow the body's shapes), and `CreatorApply` now calls
  `SetHarpy`: on the harpy branch nothing called it, so harpies would not have shown.
- **Not in yet:** strengths and weaknesses, kin in the world or among joiners.
