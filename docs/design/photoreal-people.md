# Lifelike people

sneed 2026-12-26: "photo real living things notably people is a key thing id love a universal rule for", many "different
unique faces but they should all be attractive / beautiful but with variations", "make sure its toggle so if its worse we
can go back", and women's split hairlines: "theres too much skin shown". One set of rules for everybody, nothing made by
hand per person. Everybody shown is a grown-up; no rule makes a face younger.

## The tick box

"Lifelike people" in the graphics options (`Pawns.Lifelike`, on by default), live. Off is the face, skin, lips and makeup from before
it, on the same people: those parts ask `IsLifelikeOn()` or the material's `LifelikeOn`. The hair is not part of it: sneed 2026-12-26
"replace straight away", so there is one version of every hairstyle. Smoke pictures side by side: `newgame_lifelike_<person>_old` and `_new`.

## Presets or rules?

- **Face shapes** are presets that can be blended, with a strength, and the usual sliders on top.
- **Skin** is one rule system (`skin-rules.md`) over the two scanned-tone base skins, with a few numbers per person
  (freckles, moles, veins, rosy, stubble, age). No skin is painted for one person.
- **Brows** are eight shapes with sliders for thickness, fullness and arch, drawn by rule.
- **Hair roots and the resting face** are rules only.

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
(random natural face), `facePreset`, `facePreset2`, `faceBlend`, `faceStrength`. The other races have them too
(below); only the animals' heads keep faces of their own.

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

## Eyebrows

`BrowHairs.h` draws them hair by hair when somebody first needs them (about 0.01 to 0.02 s) and people with the same brows share the
picture. `data/defs/Rules/BrowShapes.json` holds eight shapes (natural, straight, soft arch, high arch, rounded, angled, bushy, thin), how
often women and men have each, and how thickness, fullness and arch spread, so random people differ. Character creation has the shape
list, the three sliders and their own colour (else they go with the hair). "Low to high brows" and the brow ridge move the face itself.
MakeHuman's brow cards were cut close round one shape, so `brow_card.py` made wider ones (`assets/people_brows/`), stepping over the skin from the brow line outwards (carrying the old layout on in a straight line dives into the head; it stops with an error if a band is torn).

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

**Colour and liner follow the face's own lines, never a drawn oval** (sneed 2026-12-26). `makeup_sheet.py` runs along the mesh's own rings:
the ridge round the lips (`LIP_RINGS`) with its bow, dip and thin corners, fading over 1 mm; the liner on the lash line, thinning to
nothing where the lids meet. Every shape and expression moves those rings, so it fits blended faces, sliders at their end and an open mouth.

**Bare lips are the default** (sneed: "the original lips were a bit too light, yours look like lipstick"). `ownLips` in `FaceLooks.h` takes
the person's own skin colour and makes it darker, redder and stronger by how light the skin is (`lipTint` at `lipLight`), then each
person's own bit deeper or paler, pinker or browner (`lipSpread`). On deep skin the lower lip is pinker than the upper. Satin, not gloss:
fine creases break the shine up. Lipstick comes only with a makeup look; a look is a row of numbers in `FaceLooks.json`. Random women wear
a little eye makeup now and then, no lipstick; men nothing. No colour is ever lighter than the skin it is on.

## One face, many colours

A face is not one colour or one shine (`SkinRulesCommandlet.cpp`): forehead yellower, round the mouth and jaw cooler, thin skin under the
eyes, red wings of the nose; moist on the cheekbones and down the nose, dry between; pores stronger on nose and cheeks than round the eyes; and
the fine down on the skin that lights the outline up a little. All soft and broken by the same mottling, close up only.

## Hair that doesn't sit like a cap

sneed 2026-12-26: "you absolutely nailed the hair", so its look is settled: don't change it. `hair_life.py` is one rule for every style: the
hair is lifted off the skull, draws together into locks of many sizes that each lie a little higher, lower or aside of the next, ends differ
in length, a few strands stray, fine short hairs soften the hairline, and long styles drop a few strands at temple and cheek. How much comes
from the length of the style's own strands. Shaved heads and afros are left alone. Under hats the flat pressed hair is worn.

`hair-grow` grows and combs, `hair-life` (`loosen_hair.py`, seconds per style) loosens, `hair-grooms` brings the loosened files in under the
style's own name and stops if one is missing. `hair_clear.py` measures every style on sixteen heads and bodies, small to huge, with the
game's own fit, and the result stands in `game/Saved/GroomsLife/<base>/grooms.json` (`in_skin`) and in the step's log.

## The other races

A Drow, Orcoid, Impid, Delver, Ashborn, Warbred or Frostkin is this same person with the race's shapes and colours on top, so all of the
above holds for them: natural faces, presets and blending, scanned skins, pores, brows, bare lips, makeup, loose hair. `RaceFaces.h` and one
row a race in `data/defs/Rules/RaceFaces.json` say how far each goes along:

- `real`: how much of the ways real faces differ. Over 1 where the race's strong head would else make them all alike.
- `features`: how strongly the race's own head shows, least to most among its people (ears, horns, colours always in full). Slider "How
  strongly their race shows" in character creation (`raceFeatures`).
- `lips`: how much of the bare lips' colour, since the race's skin colours its lips already. `flush`, `freckles`: times a person's.
- `brows`, `browThickness`, `browFullness`, `browArch`, `makeup`: which brows and makeup its random people have. Drow women often wear smoky
  eyes and dark lips, others hardly any.
- `sliders`: small moves on the face sliders, mostly shorter noses, so that a race's long nose and a person's own don't add up.
- `names`, `seeds`: whole faces of the race's own, four women's and four men's, shown in character creation instead of people's. Each is a
  shape of the head (`tools/makehuman/mh_races.py` "faces", morph `Race<Name>Face0` to `3`), with a real face's number for the small
  things. A random one is mostly one of them with up to 30 % of another, and keeps `own` of their own sliders and people's shapes. Only the
  Drow have them so far; `tools/tests/test_races.py` checks that names and shapes match.
- `skinShade`: the race's darkest and lightest skin, times its usual one. Drow: grey-lilac to near black.
- `browShade`: the brows' brightness, times the hair's. Drow: dark brows under platinum hair.

**Drow heads** (`tools/makehuman/mh_races.py`). The first ones were one broad face with small changes and ears like funnels (sneed 12-27: "those
are not elf ears"). Now:
- **Ears** are MakeHuman's own pointed ear at twice its slider: a normal ear close to the head, its rim drawn up into one slim point. It moves
  the ear alone. `mh_long_ears.py` (still used for harpies) drags skull skin along and leaves a lump: not for people. Impids have the new ones too.
- **Faces** are whole heads (jaw, chin, cheekbones, nose, lips, eyes, brow). They fade out above the brow and behind the ears, so the skull and the
  fit of hair and hats stay the race's.
- MakeHuman's names mislead: `eye-corner1` is the OUTER corner, `corner2` the inner one; `eyebrows-angle-up` raises the INNER end (a sad look),
  `angle-down` gives the straight or fierce one.
- Pushes on cheekbone and hollow add up with the real faces' own: under about 0.3 cm, or the cheek bulges in a three-quarter view.
- **Measured, not set by eye** (sneed 12-27: "you make the cheeks too sunken in. eyes are off too, and lips"). A face landmark finder
  (MediaPipe, free) reads the same 20 measures off sneed's pictures and off our bare head from the same angle; the head's MakeHuman sliders are
  then solved for them, four rounds per head. Against the height from nose root to chin, women / men: eye width .23 / .23, between the eyes
  .30 / .29, opening .33 / .29 of the eye's width, mouth width .41 / .46, upper lip .07 / .065, lower .10 / .085, nose width .32 / .34, face width 1.15 / 1.19,
  jaw .90 / 1.0. The other faces are those numbers with a few percent changed on purpose, never one character's. The script: project files `47tlkc/fit/`.
  The finder can't see depth: cheek fullness, chin and cheekbones are still judged by eye, from the side too.
- **No dents in a cheek.** No push under the cheekbone, women get fuller cheeks, and `skin.py` paints no pale cheekbone or smile line that reads as one.
- **Eyes:** `irisSize` (`RaceFaces.json`, 1.32) widens a Drow's iris so little white shows; it is a dusty, not a glowing, red.
- Judge a head bare, without hair, from the front, three quarter and side at once before any full picture: ten seconds in Blender show what an
  hour of slider changes behind hair did not.

Fixed by race and never by these: a Drow's red eyes, platinum hair and dark purple skin, horns, tusks, ears (`RaceArt.h`).

**Clear skin.** The race sheets' patches, fold lines and fine cells looked like dirt, scars and lizard hide close up. `EVEN` in
`tools/races/skin.py` says how smooth a race's face and neck are: 1 a person's clear skin in another colour, 0 a hide. The Orcoid keeps most
of its hide, the Impid half. Hands, feet and body keep their markings. With the lifelike box off the old sheets are drawn (`T_Race<Name>Before`).

## Not done

Braids with rings as in sneed's newest picture would be a new hairstyle.
