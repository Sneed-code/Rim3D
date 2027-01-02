# Status: town life in the towns (branch claude/project-thread-fnxux8)

2 January 2027. On pack story 8a1755ba7 with the town life motions (i36rct dc00c8b5f) joined in. For the packing thread: take the whole branch.

What it does: the towns' people play the 37 filmed town life motions, each at its place and with its thing in the hand (143 things to be seen
doing, 11 of them for two). `docs/design/town-ai.md` "A town you can watch", `docs/design/body-motion.md` "What is in the hand".

- Sim: `Carried.h` (new, the rule for everything in a hand), `HandHolds.h`, `TownLife`, `SimMotions`, `WorkMotions`, `MotionTrack` (`who`), rooms and streets
  (counters keep both sides free). Data: Motions, WorkTools, TownLife, TownTrades, TownPurposes, Solids.
- Unreal side: `UCarriedThingsSubsystem` (new), `PawnActor` (loads over the walk), `WorkToolSubsystem` (tools, smokes and bottles come out and go away by
  the same rule), `FaceHold`, `BuildingSubsystem` (a lifted chest). **Never compiled in Unreal, never run in the game.** simcheck and uecheck are clean.
- PC files: project files `fnxux8/townlife-codex.tar`, unpacked in `{codex}` (folder `_townlife`, 106 MB, listed in `assets/pc_files.txt`; a tar because the project folder adds 5,771 bytes to every loose jpg, which then fails the size check: `2zbqeb/codex/_smoking` has that too), and the clips of
  `Mocap/clean/` to `game\Saved\Mocap\<Name>\` as for i36rct, **also the newly cut ones** (`Pair*B`, `PairPortersA`, `PickUpBasket`, `PickUpLoad`, `PutDownLoad`, `PlayFluteStand`, `JuggleStand`).
- Art steps: `town-life-models`, `town-life-art` (new), then the animation import, `solid-shapes` and `breakables` again for the 15 `TP_` pieces.
- Smokes: `townlife` (new, records only), `smoking`, `carry`, `motion`, `work` if there is one that plays work tools.
- Second round (sneed's answer to the film): flute at the lips, hands really at the handles or edges of what one or two carry (`grip`,
  `carried::Gripper`, `UCarriedThingsSubsystem::StepHands`), flute and juggling as recreation and at parties, slow dance for couples.
  Chest and flute models remade (chest turned 90 degrees, handles further out), `PairPortersA/B` cut anew, `PairSlowDanceA/B` new: take the tar
  and these clips again even if the PC has them. 67 clips of this branch and i36rct now stand in `assets/pc_files.txt`.
- To look at in the game: wet washing and the spear against very fat bodies, the chest lifted by two of very different height.

Film of a few on men and women: project files `fnxux8/town_life_rough.mp4`, made by `tools/townlife/film.py` with the game's own rules (bodies are MakeHuman's).
