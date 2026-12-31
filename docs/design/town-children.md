# The children of Thalassa

A few children live in the big city as townspeople (sneed 2026-12-24: baseline humans, scarce, cheap). There are at most four on
the street at once, by day, out of 60 townspeople. They are scenery with manners: nobody recruits, trades with or orders one.

## The rules that never change

1. **A child is not a pawn.** `TownChildren` (sim) keeps its own short list. A child has no `Entity`, no health, no things and no
   `Colonist` record, so nothing that works on pawns has anything to take hold of: orders, shots, blasts, gore, capture, slavery,
   romance, lovin', concubines, massage, gatherings, recruiting. Never give one an Entity.
2. **Every pawn is an adult.** `kAdultAge` (18, `Colonist.h`) is a floor no data file or save goes under: made pawns, loaded
   pawns, the social rules' adult age and the age machine all stop at it.
3. **No body under the clothes.** `tools/children/child_shape.py` drops everything of the source model but head, neck, arms, hands
   and shins in the moment it reads the file. Clothes are cut from a plain dummy, loose and straight. Skin, clothes and hair are one
   mesh in the game: nothing comes off, there is no outfit system and no undressed version in any file.
4. **Always ordinary clothes**, always the same ones: shirt, trousers or knee-length shorts, closed shoes.
5. **Danger sends all of them indoors at once**, by the nearest door, until it has been quiet for two minutes. No blood or scorch
   decal lands on them, nothing collides with them.
6. **They keep away** from the slave market and the fighting pit.

Tests: `TownChildrenTests.cpp`. A change that breaks one of these rules is wrong, whatever it is for.

## What they do

Numbers in `data/defs/Rules/TownChildrenRules.json`. From 8 to 18 o'clock a child comes out of one of the town's front doors
(`CityGround::doors`), walks beside a grown-up it knows for a while, runs to an open place and plays hopscotch, or sits by its door.
At the end of the day it walks home and is indoors for the night. They step aside for people.

They use their own dice and their own path search, and are neither saved nor hashed: the game runs the same with and without them,
and a loaded town's children come out of their doors again.

## The four

`tools/children/children.json`: a girl of six, a boy of eight, a girl of nine, a boy of ten, with heights from the growth charts and
their own face, hair and clothes. The shapes are MakeHuman's own "baby" and "child" targets (CC0), so head, limbs and trunk have a
child's proportions; the "young" adult targets are never read. Cloth is Poly Haven's scans (CC0), movement is the CMU motion capture
database (free for any use). Each GLB has two 2K picture sets and five clips: Idle, Walk, Run, Play, Sit.

```
blender -b --factory-startup -P tools/children/make_children.py -- <mpfb data> <scans> <clips> <out> [names] [--show]
```

- `<mpfb data>`: `src/mpfb/data` of github.com/makehumancommunity/mpfb2
- `<scans>`: `<name>_col.jpg` and `<name>_nor.jpg` of the Poly Haven fabrics that `children.json` and the script name
- `<clips>`: the takes `child_moves.py` names, from huggingface.co/datasets/codepawl/cmu-mocap-glb (`skeleton/`)

Copy the paces it writes (`<name>.json`) into `assets/town_children.json`: the game plays the walk so that the feet don't slide.

## In Unreal

`ChildArtCommandlet` (art step `child-art`) imports `assets/raw/children/Child_*.glb`. `UTownChildrenSubsystem` draws what
`Snapshot::children` says: one mesh each, no collision, not selectable, not drawn beyond 160 m. Smoke `devtravel`, phase
`devtravel_children`. Without the art nobody is drawn; there is no stand-in.
