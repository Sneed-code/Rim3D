# Motion capture clips play in the game (2026-12-22)

sneed 12-22: "do 1 2 4", 1 being "use the new motion captures". 60 clips now play for what pawns do: work at every bench,
mining, felling, building, roofs, digging with a shovel, sweeping with a broom, eating at a table and on foot, going to
bed and getting up, looking after wounds, bringing food to patients and prisoners, training and feeding animals, chess, poker, billiards, horseshoes, praying,
campfire, tantrum, grief, and four in pairs: chat, argument, hug, proposal. Parts: sim (`WorkMotions`, `SimMotions`,
`LayDown` step Rise), Unreal (`PawnActor`, `PawnSubsystem`, `WorkToolSubsystem`), data (`Motions`, `MotionTakes`, seat
and mattress heights), art (broom; 11 clips cut by `tools/mocap/game_prep.py`). Detail:
`docs/design/mocap-clips.md` "In the game". Contains branch 58ea81 (the clips' registrations): don't merge that one again.

**No PR until the coordinator says the line is clear. Never compiled in Unreal, never seen in the game.**

**Before the PC test**, copy to `C:\Dev\Rim3D` (and the tested folder):
- project files `Mocap/clean/<Name>/<Name>.fbx` to `game\Saved\Mocap\<Name>\` (all, incl. the 11 new `Bed*`,
  `FloorGetUp`, `SitDown`, `StandUp`, `Pair*B`, `PairHugA`);
- project files `bc2w0h/Tool_Broom/*` to `assets\raw\codex\Tool_Broom\`.
Then the art steps for clips and codex art run by themselves. Without the files the old motions play.

**Only Unreal can prove:** the hips' height over seats and mattresses on the MetaHuman body (`PawnHipsOverSeatCm`), the
broom and shovel in both fists, the pick and hammer in the new swings, blends between clip and walk, tall and short
bodies at a bench, clothes in the new poses. Smokes: `load`, `hud`, `newgame`, `motion`.

**Overlaps with other jobs** (dry-run merges):
- 716 (ef3uyw): merges clean, no shared function changed by both except far-apart parts of `PawnActor.cpp`.
- 638 (tob2st): no conflict in shared files, but the same functions: `UpdateFromSim` (its bed approach `bBedApproach`,
  `bCarriedStep`) and `UpdateMoreMoves` (`bBusy`). Its new `bBusy` also stops our clips while it walks a pawn to its bed,
  which is right; read both functions once after merging.
- 650 (3gj9u7): no shared pawn code.
- 7n9xzd (riding): one conflict in `PawnActor.cpp` (both insert before `UpdateMoreMoves`: keep both), rows in
  `assets/animations.json` (keep one of each name).
- ce4ogk-art: `assets/codex_art.json` (both add a row) and the same clip rows; sqqub6 and 58ea81 are inside this branch.
