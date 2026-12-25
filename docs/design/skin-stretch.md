# Skin that stretches

Something moves under a skin: an egg goes down a throat, a grub crawls under a hide, a monster swallows a person whole. The skin bulges over it, is
dragged along a little, springs back behind it, and scales part so that the skin between them shows. One rule for every body that has bones.
Asked for by sneed (12-25); tried out on a Serpentrix that swallows an egg, then wired into the game for the egg in a laying woman's belly
(egg-laying.md "The belly"). **Never run in Unreal yet.**

Fixed limit: never the birth canal, genitals or explicit body detail of harpies, Serpentrix, lizard-kin or any other human-like people,
and nothing sexual.

## How it works

1. **A path** through the body: 4 to 8 points that ride on bones (`Path::through`).
2. **What moves**: an egg shape on the path, with half its length, its radius, how pointed it is, and where it is now (`Load`).
3. **The skin along the path** is a row of 48 numbers (`Tube`): how far the flesh is opened at each place, and how far it is dragged along.
   Ahead of the thing it is lifted softly, over the thing it is never inside it, behind it a ring of muscle closes and the skin swings back past its rest and settles.
4. **Every point of the body** moves away from the path so that the flesh round it keeps its area: a ring round the thing instead of a disc.
   So skin near the thing moves far, the far side of a neck hardly. It is not blown up like a balloon.
5. **How much a part gives** is one painted number a point (`soft`): throat 1, ribs about a half, skull a tenth. Clothes take it from the skin under them.
6. **Lips and mouth lining** lie on the thing itself (`outOf`), and the jaw opens as far as the thing needs and no further (`openFor`).
7. **Scales keep their size.** The material measures how far the skin is stretched in each direction and shrinks each scale's picture back round
   its own middle; what is left between them is bare skin with fine folds that lie flat, turn paler and shine more as it is pulled.
   It needs one extra sheet for each scaled body: the way from each texel to the middle of its scale (`tools/stretch/scale_sheet.py`, 9 seconds).

The sum is in `SkinStretch.h` and `.cpp` (sim plugin, plain C++, cosmetic: the sim never reads it). `SkinStretch.hlsl` is the same for the graphics
card; both agree within 0.3 mm on 20,000 points.

## In the game

- **Whoever moves something** calls `USkinStretchSubsystem::Show` every frame with the body, what it wears, a `stretch::Way` (points at rest,
  each on a bone, with how much the body gives there, and a soft box that says which skin takes part) and the `Load`s. When the calls stop, the skin
  settles and the body is let go by itself.
- **To the graphics card** goes one small picture, `T_MH_Stretch`: a row for each of four bodies (`StretchTable.h`). Custom primitive data 32 holds
  the body's row and one; 0 is nobody.
- **In the materials**: `StretchMaterials::Add` puts one node on every body skin, garment and suit (art steps `makehuman-garments`, `suit-art`). Its text
  is `SkinStretch.hlsl`, wrapped by `stretch::pointCode`. Clothes go along by the very same sum, so what lies over the skin stays over it.
- **Idle**: the subsystem does not tick, the picture is not written, each point of a body does one comparison.
- **The swallow** needs only its own `Way` (its `KNOTS` in `swallow.py`, with `gives` for skull, throat and ribs) and the jaw. Scales that part are still
  to come: the sums stand in `SkinStretch.hlsl` ("Pixels"), the sheet of each scaled body has to be imported. For the belly they are left out:
  its skin stretches by about a quarter, which nobody sees on scales from where the camera stands.

## Kinds of skin (`tools/stretch/skins.json`)

| | Scales | Hide | Membrane |
|---|---|---|---|
| for | snakes, lizards | fur, thick skin, big monsters | insect bellies, sacks |
| `spread` how far round the thing it lifts | 4.2 cm | 7.5 cm | 5.5 cm |
| `keep` share of the flesh that moves aside | 0.92 | 0.85 | 0.60 |
| `hertz`, `damping` spring-back | 2.4, 0.32 | 1.8, 0.45 | 1.5, 0.20 |
| `squeeze` muscle ring behind | 0.30 | 0.22 | 0.35 |
| `most` how far scales may part | 2.4 | 1.8 | 3.0 |

Only Scales has been seen on a body; the other two are first guesses. `spread` is for a neck: scale it with the creature.

## Another creature

1. Pick 4 to 8 points along its throat (or under its hide) and the bones they ride on.
2. Paint `soft` by rule from bone weights: soft parts 1, ribs a half, skull a tenth.
3. Pick a kind of skin. With scales or plates drawn as a numbered sheet, run `scale_sheet.py`; fur and bare skin need no sheet.
4. If it goes in through a mouth: the jaw's joint, and leave out the back wall of the mouth where the path goes through it.
5. Something long, a person say, is two or three loads in a row that keep their distance.

Lessons from the first one: lips must move as one piece inside and out, or they are pulled wide. Scales on lips and next to seams in the sheet stay
tight. Slivers of triangles at seams must not count when the stretch is averaged. A closed mouth pocket needs its back wall opened.
The underside of the jaw must hang under the thing (`UNDER` in `swallow.py`), or it folds up over it; tongue and teeth are let go once it has passed.
The jaw shuts only when nothing of it is in the way of the thing any more.

## What it costs

- **Nothing** while nothing moves and the skin lies still (`Tube::still`): the body is drawn with its normal material.
- **Processor**: 0.01 ms a frame for each creature at it (measured in the cloud: 9 millionths of a second for the 48 numbers).
- **Graphics card, points**: the nearest of 32 pieces of path for each point; an estimate for a body of 30,000 points is under 0.1 ms.
- **Graphics card, pixels**: three more texture reads and about 100 sums, only on bodies being stretched; an estimate of 0.1 to 0.2 ms when one fills a third of the screen.
- **Memory**: the sheet at 4096, about 16 MB in the format it needs (it cannot be squeezed much, or the middles jump); 4 MB at 2048.
- Only within about 15 m and for at most four creatures at once. Farther off the bulge alone, without parting scales; beyond 40 m nothing.

**Only the PC can tell:** the real frame time, whether Nanite must be off for a body while it is stretched, how scales look in motion with the game's
smoothing (shimmer), the flash when the material is swapped, light and shadow on the moved skin (the normal has to be made again in the pixel).

## Film

`tools/stretch/swallow.py` moves the body with the game's own C++ and draws it in Blender (its first lines say how). `body.py` makes the body's
smooth outline; `api.cpp` says how to build the library.
