# Draconids

sneed, 2 January 2027: the main race of Karth, made to match sneed's reference sheet (red man, blue woman). **Adults only, no wings. Not in this game**: no game file names
them, they wait for the fantasy game the way the goblins do. Rules in Git: `tools/races/draconid/`. Finished files (made from a scan, so not in Git): project files `0lih5q/race/`.

## What they are
- **The shared adult body, point for point** (13,930 points for the man, 13,644 for the woman), with the same bones, so recorded motions, sitting, working, clothes and
  expressions carry over. Whole like every other race: nothing removed, covered or smoothed over, and nothing explicit added.
- Head, hands, feet and arms are drawn larger by bone sizes (`size`, `arm` in the record): man's head 1.37, hands 1.5, feet 1.45; woman's 1.16, 1.42, 1.4.
- The head starts from a **scanned living lizard**: "Model 59B - Sling tailed Agama - Mesh only" by DigitalLife3D, CC BY 4.0. **The credit must stand in the game's credits.**
- Four clawed toes flat on the ground, clawed hands, horns, crest with webs, ear fins, brow and forehead ridges, a row of back spikes, a heavy spiked tail on 8 bones of its own.
- Scales in real rows that follow each limb (`lattice.py`), each a raised shingle with its own shade and gloss (`hide.py`: height, colour and gloss come from the same scale);
  cross plates on toes, instep and fingers; folds of skin round the claws. Man: thick overlapping belly plates. Woman: smooth pale front.
- Muscles are long swellings on each limb and the trunk (`muscle.py`); brows, crown ribs and cheekbones are part of the head's own skin (`browform.py`), not loose pieces.
  Six colourings: red, blue, green, bronze, ash, white.
- Size: the files are at the shared body's size (man 1.90 m, woman 1.64 m). **For 3.2 m in Karth scale both by 1.68**: man 3.2 m, woman 2.76 m. Horns come on top.

## The record: `kin_draconid_CreatorMale|Female.npz`
Same layout as the kins' (`tools/kin/lizard.py`), metres on the pawn's own points, `<name>_i` which points, `<name>_d` how far.
`KinHead`, `KinBody`, `KinHands`, `KinFeet`; `Face_<unit>` corrections on top of everybody's expressions; `eyes`, `teeth`, `tongue`; `parts_*` every hard part with its bone;
`tail*`; `slide_*` the five sliders of the hard parts (HornLength, HornThick, Crest, EarFins, BackSpikes); `BodySlide_Brows` the sixth, which moves skin. The 14 face sliders come by themselves from
`mh_kin_faces.py`: call it with the name `draconid`. Race number **13**.
Sheets, 4096: `T_KinDraconid_<body>[_Tail]_Masks.png` (each scale's number, gaps, belly, inside of nose and lids), `_Normal.png`, `_Rough.jpg`, `_Height.png` (body only, 2048, 16 bit: cm = value*2-.5, for real relief up close), one colour sheet per colouring.
`Draconid_Man.glb`, `Draconid_Woman.glb`: for looking at, in any 3D program: the whole body with the smooth outline, bones, face shapes, sliders, and a cloth wrap as a piece of
its own. Differences from the record: the skin is lifted by the height of its scales and plates, and the woman's skin under the chest wrap sits up to 6 mm deeper. Face shapes there cover the head's own points only, no game code.

## Rules that hold on every run
- `check.py`: the head moves nothing of the body, the shared body is unchanged, no skin face at hips or chest is folded or crushed.
- `keepform` (figure.py): where the shared body is finely made, a wide build must not fold it; those points move and grow as one piece with what lies round them. **Any new very
  wide race needs this**: fitting to an outline folded about 100 tiny faces on the man before it.
- `hang` (figure.py): the tail sinks under its weight, lies along the floor and goes round the legs, never through them. `clipcheck.py` measures it over eight motions.
- Pictures show dressed people only: `seeglb.py` measures that hips and chest lie behind cloth and takes no full picture otherwise.

## Make them again (cloud, one at a time: both together run out of memory)
```
. env.sh                                  work folder, libraries; the inputs are in project files 0lih5q/work
cd liz; python3 ../headsave.py CreatorMale   the head, only after sculpt.py changed (then CreatorFemale; then neck.py m, neck.py f in the work folder)
bash all.sh                               bodies and pictures beside the sheet; bash cl.sh m = eight close-ups, bash z.sh m "face hand" = chosen spots
python3 record.py m out 4096              record and sheets, 2 min a body (then f)
python3 rig.py m out                      the viewing file, 20 s
python3 check.py out <work folder>        the rules
python3 clipcheck.py m                    tail, horns, crest, hands against the body in recorded motions
```

## Switching them on in the fantasy game
1. Feed the record to that game's kin build as the lizard-kin's is (`tools/kin/`), race number 13, or load the GLB's parts straight into Godot.
2. The tail: use the `hang` rule for its rest position, or the game's own chain with the same two rules (floor, round the legs).
3. New body shapes go **at the end** of `creator.json`. The body is very wide: watch the points in the log line "smooth outline" (`body-builds.md`), they grow for everybody.
4. Food and drink must go to the **front of the muzzle** (`corner`, `ny`, `nz` in the record), not to a human mouth.

## Not checked
Never seen in an engine. The game's own rule that keeps hands, arms and head apart has not run on them: before it, a hand goes 2 to 5 cm into the muzzle when eating, and a raised arm
up to 8 cm into the man's crest in the dance. Armour, helmets over horns, boots on four toes, chair backs against the tail. The smooth outline's point count with this body in it.
