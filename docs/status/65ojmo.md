# 65ojmo: gore on every race (2026-12-24)

Branch on top of `claude/project-thread-mks6fz-bodies` (49b91b59); no PR until the line is clear. Design: `docs/design/body-health.md`, Grown parts.

- **Asked** (sneed): "also i assume the new models ie furries etc get gore too?"
- **What was wrong:** blood on a muzzle or a big body landed in the wrong place or not at all; fur, scales, feathers and tails showed no blood or
  dirt; stumps and severed pieces had the plain body's size; severed heads lost ears and teeth; a burst body dropped its tail and wings.
- **Now:** shared rules do all of it for harpies and panther-, wolf- and fox-kin on every build. A new race (lizard-kin, drow, orcoid, impoid) needs only
  `GrownMaterials::AddGore` in its own materials, if it has any.
- **Found on the way:** shoulder and hip stumps on obese and massive bodies stood out up to 14 cm like a log, for every race; now they lean against
  the body (`mh_stumps.py`).
- **Second pass** (sneed: "feathers spray off", "is that gore cut off as realistic as it can be", "review the existing gore too"): a harpy can lose a wing, live, and
  never fly again (sim, tested; new save section `wings`); feathers on hits; torn cut ends in place of flat discs on pieces, heads and living stumps; burst trunks
  torn open with guts, ribs and scraps, and the hollow hip piece closed; soft pieces slap and slide; later bursts in a crowd get lighter.
  Lizard-kin checked: nothing of their own needed.
- **Third pass** (sneed: "its kinda low res and clean cut", "pelvis is preserved", "edges of clothes are sharp ... frayed torn"): clothes tear by material
  (cloth, knit, leather, armour) on bursts and lost limbs; organs and guts got per-pixel detail; hips stay one heavy piece on all 12 bodies measured.
  **Fixed a build stopper** in the second pass (5157a0ad): `GoreSliceTorso` used an undeclared `Up`.
- **Fourth pass** (2026-12-25, sneed: "buteos, serptentrix etc ... both have gore etc same deal"): now on top of `claude/project-thread-4b78f7`. Scales, snake head,
  tail and both kinds of wing follow the shared rules already. New for all winged races: a hurt wing shows it (holes and rips in leather, gaps shot in feathers), and
  mends ([flight.md](../design/flight.md), "A hurt wing"). Checked with the remade
  Serpentrix head. Fixed: a broken wing never mended once all other wounds had closed; severed kin heads were hollow (now cut with their neck).
  Two CTest runs fail: `simrun_visit` ("the caravan never came home"; the same hash with this pass's sim change taken out) and `townplan_sound` (two PartyLine
  size 3 towns have no room for a machine shop; this pass touches no town code).
- **Fifth pass** (2026-12-25, sneed: "angled with a gap and doesn't rest on the ground ... mouth should be open ... with tongue"): the gap in the picture was a pose set by
  hand, but the game had faults of its own: kin heads and big or slim builds were measured as a plain human, a wolf's fur and whiskers would have held its head up, the torn end wasn't
  counted. All loose parts now lie on their real skin, on slopes too; jaw, tongue and ears hang and swing by one rule ([loose-things.md](../design/loose-things.md), "What hangs").
  `gore` smoke (headoff) now fails on a shut jaw or a missing tongue and notes a head more than 2 cm above bare ground. **Look at:** a human, wolf-kin, Serpentrix and a real
  animal's head up close: jaw, tongue, ears; a head on a slope; ten heads at once (frame rate).
- **Checked:** pictures drawn in Blender with the game's own shader code and cut maths; `uecheck`, defs and tool tests. **Never compiled in Unreal.**
- **Needs on the PC:** art steps `stumps-fit` (needs `assets/raw/kin`), makehuman-bodies, makehuman-garments, kin-art, harpy-art, blood-art; run them
  with the bodies group's own art run. Smokes: `gore`, `flight`, `clothes`.
- **Look at first in Unreal:** a cut arm's stump up close (does the torn face sit on the skin collar, is the old wound hidden), a harpy losing a wing, a wing at half its hit points (holes, gaps), the frame
  rate with ten bursts at once, blood on a kin's face, a cut arm on a giant kin, a kin and a harpy burst by a blast (limp tail, wings), cost of the extra materials, a torn sleeve
  on a living pawn (does the cuff sit on the cloth), torn trousers and a leather or flak vest on a burst.
- **Shared code touched:** `SkinBloodMaterial.h` (blood stays the top layer), `SeveredPieceActor`, `GoreTorso`, `GrimeSubsystem`, `mh_stumps.py`.
- **Not in:** a tail lost while the pawn lives.
- **When packing with the new races** (n528qn, races-look): one clash in `PawnActor.h` (keep both sides). Their horns, tails and tusks count as grown parts by
  themselves; add `GrownMaterials::AddGore(Material, nullptr)` last in `RaceArtSolid` (RaceArtCommandlet.cpp), `RaceSkin` for a race in
  `GetSkinColour`, and in MakeHumanArtCommandlet keep `SkinBloodMaterial::PutOnTop` after `RaceMaterials::AddSkin`. Lizard-kin that use KinSolid/KinFur need nothing.
