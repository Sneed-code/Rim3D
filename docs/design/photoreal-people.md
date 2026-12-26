# Lifelike people

sneed 2026-12-26: "photo real living things notably people is a key thing id love a universal rule for", many "different
unique faces but they should all be attractive / beautiful but with variations", "make sure its toggle so if its worse we
can go back", and women's split hairlines: "theres too much skin shown". One set of rules for everybody, nothing made by
hand per person. Everybody shown is a grown-up; no rule makes a face younger.

## The tick box

"Lifelike people" in the graphics options (`Pawns.Lifelike`, on by default), live. Off is exactly the look before it, on the
same people: every part below asks `IsLifelikeOn()` or the material's `LifelikeOn`. Smoke pictures side by side:
`newgame_lifelike_<person>_old` and `_new`.

## Presets or rules?

- **Face shapes** are presets that can be blended, with a strength, and the usual sliders on top.
- **Skin** is one rule system (`skin-rules.md`) over the two scanned-tone base skins, with a few numbers per person
  (freckles, moles, veins, rosy, stubble, age). No skin is painted for one person.
- **Hair roots, brows, resting face** are rules only.

## Faces of real people

The sliders alone always gave the same face pulled about. `tools/makehuman/people_faces.py` wraps our head onto
ICT-FaceKit (MIT, `assets/people_faces/LICENSE.txt`): 24 ways in which scanned real people's faces differ, strongest first,
as MakeHuman targets in `assets/people_faces/`. The creator's bodies get them as the morphs `Real00` to `Real23`
(`creator.json`). They are differences only; nobody's own face is in the game.

`RealFaces.h` mixes them (`data/defs/Rules/RealFaces.json`):

- a person's number gives 24 rolls on a bell curve (`spread`), kept inside `most`, so faces stay natural;
- ways 9 and 20 are purely lopsided and get only `lopsided` of the spread;
- the way from woman to man (`sexWay`) is taken out: the body already has it;
- the sliders' own random roll is turned down to `ownRoll`, and small even slider moves per sex (`women.sliders`,
  `men.sliders`) keep the average pleasant;
- `peoples` and `peoplesLids` soften the peoples' slider shapes, which were drawn strong for the old face.

A preset is a name and such a number (`names`, `seeds`), so a new one is a line of data. Look values: `faceNumber`
(random natural face), `facePreset`, `facePreset2`, `faceBlend`, `faceStrength`. Only plain people have them so far; kin and
the other races keep their faces (next step: the same ways on their heads).

## Body frames

A random person's body is also mostly one natural frame and partly another (slender, curved, wide hips, athletic, straight,
sturdy; for men lean, athletic, broad, straight, strong legs, sturdy), so shoulders, hips, waist, legs and arms go together
instead of each rolling alone. A frame is a row of values for the build sliders (`frameKeys`, `frameValues`), so clothes and
armour fit as they do for the sliders. The values are ours by eye, not measured. Weight and muscle (`body-builds.md`) go on top.

## No bare scalp

`tools/makehuman/scalp_sheet.py` draws `scalp.png` once for every head: R the dense roots with a soft, lower hairline, G single
hairs with fine baby hairs over its edge, B where a beard grows. The skin material shows it in the hair's own colour under every
hairstyle, so a parting is a narrow soft line. `scalp` in `RealFaces.json` says how much per hairstyle: none for bald, less for
shaved and braided. The hair itself is not changed, so its shape and volume are still the hairstyle's. Men get a shaved beard's
shadow from B (`stubble`).

## A face that is alive at rest

`LivingFace.h` (`data/defs/Rules/LivingFace.json`): soft lids, a trace of a smile, a hint uneven, different per person, less of it
the more the face does something. It lies under expressions and lip sync.

## Brows and pores

`tools/makehuman/brow_sheet.py` draws brows hair by hair, three densities per sex, thinning at the outer end; the brow cards show
them in place of the old painted strip. The pores in the skin code show only close up.

## Not done

The shape and volume of the hairstyles (their own threads), scanned skins of different people, makeup and wet lips as in sneed's
newest picture, the other races.
