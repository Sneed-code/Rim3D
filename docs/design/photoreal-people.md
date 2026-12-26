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

## Real skins

The game's skin was one scanned woman's and one scanned man's (`scanned-skin.md`). Now `skins` in `assets/scan_skin.json` names five
more people for each body, from the MetaHuman Creator's free scans; the bake makes a colour picture for each, on the two scanned body
maps by turns, brought to the same tone, and `skin-rules` makes a skin of each (`MI_MH_<base>_Skin4K_<Name>`). Every random person
wears one of the three whose own skin is nearest to theirs in lightness (`FaceLooks.json`), and character creation has a list.
A face the installed MetaHuman version lacks is left out; those people wear the first skin. A skin is a preset because it is
somebody's picture; colour, freckles, age, veins and the rest stay sliders on top of any of them.

Close up everybody also has a real face's own relief: pores, lip creases, the lines beside nose and mouth. It comes from a free scan,
"Infinite, 3D Head Scan" by Lee Perry-Smith (CC BY 3.0, must be named in the credits). `face_relief.py` keeps only what is finer than
2 mm, so nothing of his face is left. It draws within about a metre.

## Lips and makeup

`makeup_sheet.py` draws once where eye shadow, liner, blush and lip colour go; a look is a row of numbers in `FaceLooks.json`
(`makeupValues`). Random women wear one two times in three, most of them light; men hardly ever. No colour is ever lighter than the
skin it is on, which would look like chalk on deep skin. Lips hold a little shine on everybody, more with gloss. Character creation has the
look, how much of it, and lip shine. None on animal and other races' heads yet.

## Hair that doesn't sit like a cap

`hair_life.py` is one rule for every style, run on the finished hair (`loosen_hair.py`, seconds per style; the grown hair stays, for the
box off): the hair is lifted off the skull, draws together into locks of many sizes that each lie a little higher, lower or aside of
the next, ends differ in length, a few strands stray, fine short hairs soften the hairline, and long styles drop a few strands at
temple and cheek. How much comes from the length of the style's own strands. Shaved heads and afros are left alone. The physics
guides are chosen again from the loosened strands. Under hats the old pressed hair is worn.

## Not done

The other races' heads. Braids with rings as in sneed's newest picture would be a new hairstyle.
