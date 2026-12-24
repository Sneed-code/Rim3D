# Motion capture clips play in the game (2026-12-22)

sneed 12-22: "do 1 2 4", 1 being "use the new motion captures". 73 clips now play for what pawns do: work at every bench,
mining, felling, building, roofs, digging with a shovel, sweeping with a broom, eating at a table and on foot, going to
bed and getting up, looking after wounds, bringing food to patients and prisoners, training and feeding animals, chess, poker, billiards, horseshoes, praying,
campfire, tantrum, grief, and four in pairs: chat, argument, hug, proposal.
Second round: television and sofas (people pick a seat that faces the set, two fit on a couch), stretching at the desk,
holding up the cloth, cooling hot metal, picking crops by hand, lifting and laying down the wounded, couples close on a
couch, cowering in the shelter, drunk and sick; three new pastimes, all of the stroll's kind so no recreation balance
changes: working out, fishing at the water's edge (no catch) and strumming a ukulele. An alarm, a fire at home or by the
bed gets sleepers up at once. On equal joy pawns now vary their pastime instead of always taking the nearest. Parts: sim (`WorkMotions`, `SimMotions`,
`LayDown` step Rise), Unreal (`PawnActor`, `PawnSubsystem`, `WorkToolSubsystem`), data (`Motions`, `MotionTakes`, seat
and mattress heights), art (broom, fishing rod, ukulele; 18 clips cut by `tools/mocap/game_prep.py`). Detail:
`docs/design/mocap-clips.md` "In the game". Contains branch 58ea81 (the clips' registrations): don't merge that one again.

Third round (12-24), on top of `mks6fz-sky` and 58ea81 (6d59fbbc): petting a dog or cat (it stands side on, the person kneels and strokes its
back at any height; the visit lasts 10 seconds at 1x instead of 5), hands on the table while chatting at one, and the remade
operation with hands on the patient. The ten festival clips are only registered here; claude/project-thread-8739yj plays them.

**No PR until the coordinator says the line is clear. Never compiled in Unreal, never seen in the game.**

**Tests:** the related tests pass locally (298 cases, animals, motions, recreation, jobs, saves), `uecheck` and `check_defs` clean. Full Linux
and Windows run: see the last run of `sim.yml` on this branch.

**Before the PC test**, copy to `C:\Dev\Rim3D` (and the tested folder):
- project files `Mocap/clean/<Name>/<Name>.fbx` to `game\Saved\Mocap\<Name>\` (all, incl. the 18 cut for the game: `Bed*`,
  `FloorGetUp`, `SitDown`, `StandUp`, `Pair*B`, `PairHugA`, `Sofa*`, `*Long`, `LiftWounded`);
- project files `bc2w0h/Tool_Broom`, `Tool_FishingRod` and `Tool_Ukulele` to `assets\raw\codex\`.
- **copied again** (same names, new files 12-24): `PairSurgery` and `PairSurgeryPartner`. The PC has the old ones from 12-23. New: `PetAnimal`,
  `SeatedIdle` and the ten festival clips.
Then the art steps for clips and codex art run by themselves. Without the files the old motions play.

**Only Unreal can prove:** the hand on a real dog's or cat's back and the step up to it, hands on a table's top, the surgeon's reach
from beside the bed, the hips' height over seats and mattresses on the MetaHuman body (`PawnHipsOverSeatCm`), the
broom and shovel in both fists, the rod's float on the water and the ukulele in the hands, a wounded pawn riding up on the
new lift, the pick and hammer in the new swings, blends between clip and walk, tall and short
bodies at a bench, clothes in the new poses. Smokes: `load`, `hud`, `newgame`, `motion`.

**Overlaps with other jobs** (dry-run merges 12-22, only what this branch adds to a merge):
- Clean: 716 (ef3uyw), 650 (3gj9u7), 1xmd9u, ymm3x2, cqaosk, ce4ogk, ce4ogk-looks, ce4ogk-city, hiry0r, g1dxmi, dugvkj, bhmdtz, c8ivgi, v48lmi, eetunu.
- 638 (tob2st): no text conflict, but the same functions: `UpdateFromSim` (its bed approach `bBedApproach`,
  `bCarriedStep`) and `UpdateMoreMoves` (`bBusy`). Its new `bBusy` also stops our clips while it walks a pawn to its bed,
  which is right; read both functions once after merging.
- 7n9xzd (riding): `PawnActor.cpp` (both insert before `UpdateMoreMoves`: keep both), rows in `assets/animations.json`
  (keep one of each name).
- wmwmr7: `PawnSubsystem.h`; one include each: keep both.
- 2v93nl, nwsebb, ttf5kw: end of `RecreationActivities.json`: keep the rows of both.
- 80c2db, xziuoc: an include line in `RecreationJobs.cpp`: keep both.
- ce4ogk-art, tzogm3 (`assets/codex_art.json`), btlxe6 (`assets/polyhaven_models.json`): rows added side by side: keep both.
- sqqub6 and 58ea81 are inside this branch.
