# 65ojmo: gore on every race (2026-12-24)

Branch on top of `claude/project-thread-mks6fz-bodies` (49b91b59); no PR until the line is clear. Design: `docs/design/body-health.md`, Grown parts.

- **Asked** (sneed): "also i assume the new models ie furries etc get gore too?"
- **What was wrong:** blood on a muzzle or a big body landed in the wrong place or not at all; fur, scales, feathers and tails showed no blood or
  dirt; stumps and severed pieces had the plain body's size; severed heads lost ears and teeth; a burst body dropped its tail and wings.
- **Now:** shared rules do all of it for harpies and panther-, wolf- and fox-kin on every build. A new race (lizard-kin, drow, orcoid, impoid) needs only
  `GrownMaterials::AddGore` in its own materials, if it has any.
- **Found on the way:** shoulder and hip stumps on obese and massive bodies stood out up to 14 cm like a log, for every race; now they lean against
  the body (`mh_stumps.py`).
- **Checked:** pictures drawn in Blender with the game's own shader code and cut maths; `uecheck`, defs and tool tests. **Never compiled in Unreal.**
- **Needs on the PC:** art steps `stumps-fit` (needs `assets/raw/kin`), makehuman-bodies, makehuman-garments, kin-art, harpy-art, blood-art; run them
  with the bodies group's own art run. Smoke: `gore`.
- **Look at first in Unreal:** blood on a kin's face, a cut arm on a giant kin, a kin and a harpy burst by a blast (limp tail, wings), cost of the extra materials.
- **Shared code touched:** `SkinBloodMaterial.h` (blood stays the top layer), `SeveredPieceActor`, `GoreTorso`, `GrimeSubsystem`, `mh_stumps.py`.
- **Not in:** a wing or tail lost while the pawn lives (needs a body part in the sim, and loss of flight).
- **When packing with the new races** (n528qn, races-look): one clash in `PawnActor.h` (keep both sides). Their horns, tails and tusks count as grown parts by
  themselves; add `GrownMaterials::AddGore(Material, nullptr)` last in `RaceArtSolid` (RaceArtCommandlet.cpp), `RaceSkin` for a race in
  `GetSkinColour`, and in MakeHumanArtCommandlet keep `SkinBloodMaterial::PutOnTop` after `RaceMaterials::AddSkin`. Lizard-kin that use KinSolid/KinFur need nothing.
