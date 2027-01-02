# Impids as tieflings (sneed 2026-12-28)

The impids are "suppose to be tieflings". Two pictures of his (eight human-like people, eight fiendish ones) and a body sheet were the goal. In the
game they are always called impids: the other word is somebody else's name. Race number 1 (`Imp`), lineage `Emberkin`, as before.
The method is the orcs' ([races.md](races.md) "A race fitted to pictures"): MakeHuman's own body, point for point, bone for bone. No AI-made shape.

## What they are

| Piece | Where |
| --- | --- |
| Sixteen heads: `RaceImpFace0..3` human-like, `4..7` fiendish, for each sex; lids `RaceImpBlink0..7` | `tools/races/tiefling/fit.py`, `person.py`, then `export.py`; `assets/mh_races/{m,f}_imp_*.target.gz` |
| One body a sex, its muscles and the whole adult body | `muscle.py` (`whole_<sex>.npy`); nothing left out or smoothed |
| Horns (one pair, a second only on some), a broken horn, bone spurs on brow, cheek, jaw and round the horns, fangs | measured by `partsfit.py` into `tools/races/tiefling_parts.json`, grown by `tiefling_parts` in `tools/races/parts.py` |
| Tail: thick, as long as in the picture, arrow tip | `TAILS["imp"]`, `parts.py`; the game's own tail bones and motion |
| Skin: one sheet and relief a sex, and one with scales at temple and neck (men: cracked skin too) for the fiendish | `bake.py`; `T_RaceImp{F,M}`, `T_RaceImpFiend{F,M}`, each with `Relief` |
| Who looks how: skins (deep red, purple, blue, dusty pink), hair, builds, uneven sides, chipped horns | the Imp row of `data/defs/Rules/RaceFaces.json`; `RaceFaces.cpp`, every choice by the person's seed |

Hair is the game's own hairstyles: nothing new, nothing changed. Everybody is an adult and nobody is aged.

## How fiendish

One number, 0 to 1 (`raceFiendish`; slider "Human-like to fiendish", look value `fiendish`). It moves a person's share from the four human-like faces to the
four fiendish ones, and every horn, spur and fang goes along, because each has a shape for each face. Past the middle the scaled skin is worn.

**No part may poke out on a face that has not got it:** a spur, the second horns and the fangs lie small, 4 mm under the skin, until their own face brings them
out. A broken horn is the sum of every face's own break by its share, so a mixed horn breaks clean too.

## Wings

One in four is born with leather wings (`"sometimes": {"gene": "EmberWings", "share": 0.25}` on the lineage; `lineageSometimesGene`). The gene carries the wings
AND the flight, so whoever has wings can fly. It is kept with the pawn as a gene got later is (`ExtraGenes`), so it is saved, and goes if their lineage
changes. The model, the bones and the flight are the Serpentrix's. Any lineage can have such a gene. In the character creator: the tick box "Leather wings".

## Eyes and skin are on loan

White, iris and pupil, set by the shared rule for every race (`tools/makehuman/mh_eyes.py`). The close-up eyes and skin that sneed accepts on humans go on here
unchanged: nothing in the shapes or the sheets depends on them. The sheets hold only what is an impid's own (colour, folds, scales); pores, beard, freckles,
brows and hair roots are the game's.

## Looking at them without Unreal

`python3 tools/races/tiefling/gameview.py f 4:1 1:.5,5:.5 chip` adds the exported shapes and pieces up as the game does and shows them in clay. `close.py` shows
a head in full colour; that is our own picture with the same shapes, not the game.
