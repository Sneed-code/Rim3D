# Animal kin: panther-kin, wolf-kin, fox-kin and lizard-kin

sneed, 2026-12-23: "wolf-kin, panther-kin"; "furry all over"; women "very short fur (like a fine texture)" and a shorter muzzle in an
anime style, men may have a heavier, more animal head; "furries would have underlying different skin tones"; "same bones different
shell", so motion capture fits; made to be reused in other games. Look only for now: no strengths, weaknesses or behaviour. The groin
is not touched: it stays the pawn's own body, bare, in the kin's skin colour, on men and women (women: `tools/kin/bare_skin.py`, art step `kin-bare`). Adults only.

## What a kin is

A pawn, woman or man, with a layer on top. Body, age, weight, build, clothes, gear, health and motions stay the pawn's own.

| Part | How it stays with the pawn |
|---|---|
| Head | A shape of the body mesh (`KinPantherHead`, `KinWolfHead`, `KinFoxHead`): the pawn's own head points moved onto a real leopard's, dog's or fox's head. Skeleton, eyes and jaw unchanged |
| Face | The same 52 face units people use, worked out again for the animal head (`Kin<Kin>_<unit>`), so talking, blinking and every expression play |
| Trunk and limbs | A shape per kin (`KinPantherBody`, `KinWolfBody`, `KinFoxBody`): deep chest, shoulders rising into the neck, wrists and ankles as strong as the paws. Clothes follow it and the neck (`mh_kin.add_worn` in the garments step) |
| Hands, feet | Shapes (`KinHands`, `KinFeet`): thicker fingers with pads that still grip; broad paws. Claws are parts |
| Coat | In the pawn's skin material (`KinMaterials.h`), short fur lying along the real coat's direction. Costs one test on everybody else |
| Ears, teeth, tongue, claws, whiskers, tail, longer locks | One mesh per kin and body on the body's skeleton (`tools/kin/build_parts.py`). Every piece knows the spot of skin it grows on and takes that skin's weights and its move under every slider and face unit |
| Skin | Nose, lips, eyelids, pads, ears' insides and bare skin take the kin's own skin colour (dark grey, black, brown, pinkish) |

The ears grow out of the skull (`ears.py`, one rule for any head): where the cup meets the skull its inner skin turns down into a funnel, a low
lip laid on the skull closes the front, and the skull's own skin under it is drawn away behind the canal (part of `Kin<Kin>Head`). Skull fur
runs up to the lip and stops. In the game's own mesh `build_parts.py` adds each ear's **foot**: a soft ring from the cup and the lip down on to
the skull as the game draws it, in the coat's colours there, with some 850 short locks lying up over it, so no edge of ear or skull shows on
the coarser body. The ears' backs and the tail carry the coat's own hairs (`KinHairs`) in `M_KinSolid`. `earclay.py` shows the ears of every head plain and close up: no skull may show inside. `fatclay.py` shows the
heads on the fattest and most muscular bodies (`builds.py` first, with MakeHuman's data).

**Motion:** the parts follow the body's own skeleton, so locks and tail jiggle and swing with the settings every pawn has; nothing is special to kin.

**Outline:** the near mesh of the bodies (`mh_smooth.py`) rounds the head as it does every pawn's; longer hair at the cheeks, nape, elbows and calves breaks it up.

**Headgear** on an animal's head keeps its own shape (`fitted` in `mh_kin.py`): one stretch, turn and shift for the whole piece, a little larger where
skin would come through. Other clothes go along point by point. Horn and ears lie down under it (`KinEarsFlat`).

Under clothes the locks are cut by the body's cover sheet, read at each lock's root. Gloves hide the claws, shoes the feet's, a closed
helmet the head, a bulky suit all of it (`UpdateKinCover`).

**In a crowd:** the parts have four levels of detail (about 100, 55, 15 and 5 percent of the points); far off only the skin's coat and
the outline of ears and tail are left.

## The head's size

sneed 2026-12-26: the snake and lizard heads looked too small for their shoulders, mostly the snake's. A real reptile's skull is low, so on a person's
body it was about half as tall as a person's head. One rule, women and men alike (`KinHeadSize`, `KinNeckSize` in `KinHead.h`):

| Kin | Head | Neck, across only |
|---|---|---|
| Serpentrix | 1.30 | 1.20 |
| Lizard-kin | 1.18 | 1.10 |
| Any other | 1 | 1 |

It is done on the skeleton (`FMakeHumanSuitNode`), not in the art: the head bone is scaled about its own joint and the neck across its length, so the shape
stays the approved one and no model or art step changes. All on the head bone grows with it by itself: eyes, jaw, teeth, tongue, frill, crest, face
shapes, hats. What measures the head asks the bone how thick it is drawn (`BodyTubes::Thickness`): shots (`DrawnHit`), the no-clipping tubes, the arms' own
room round the skull, soft contact, the cut-off head's cap, and the gap in a kiss (`GetMuzzleReach`). Under a closed helmet the head is the pawn's own, at
its own size; a softer head (`kinMuzzle`) grows by that much less. A new kin whose face has a person's height keeps 1.

## Settings

`KinArt.h` lists the kins, sliders and colours once; the character screens, the saved look (`kin=Panther;kinBase=...`) and
`KinRandomLook` read it. Coats: panther-kin black, leopard, snow leopard, cougar; wolf-kin grey, black, white, red; fox-kin red, silver, arctic, sand (its tail ends in a colour of its own, `kinTip`).

## Faces of their own

Panther-, wolf- and fox-kin, both lizard-kin faces and the Serpentrix differ from person to person as people do: 14 sliders (-1 to 1) for
eyes (size, spacing, tilt), brows (height, ridge), muzzle (length, width, depth), bridge, nose, cheeks, jaw, chin and corners of the mouth, and
two for the ears (size, spread; furred kin only). Never another build of head: no slider adds a crest, horn or frill.

- **One rule for all** (`tools/makehuman/mh_kin_faces.py`): each slider is a smooth push of the space round the finished head, placed by that head's
  own landmarks. Skin, eyeballs, teeth, tongue, fur and earrings take the same push, so nothing comes apart. `SLIDERS` = how far at full,
  `SHARE` = less of it for one kin (the human-like lizard face, the thin roof over the snake's eye).
- **Shapes**: `Kin<Kin>Look<Slider>` on body, eyes, garments and parts; `KinEarSize` and `KinEarSpread` on the parts only. `KinSliders` in
  `KinArt.h` lists them for both character screens and the saved look (`kinEyeSize=0.4;...`).
- **People met** get a mix of their own from their seed (`KinRollFace`: two dice per slider, few at the far ends).
- **Lids**: larger eyes need more lid. Blink, squint and wide are multiplied by `KinLidReach`; without it large eyes stay open a slit.
- **Off** under a closed helmet (the head is a person's there) and, for the ears, under hats. Hats keep their own shape.
- The human face sliders do nothing good on an animal's head, so they are zero on a kin. **Harpies and Buteos have ordinary human heads:
  the human sliders are theirs.**
- Checked at 24 random mixes of far ends per kin and sex: closed lids, teeth behind closed lips.

## Eyes

One rule for every kin (`eyes.py`, and the same maths in `MhKinEyeCode`, MakeHumanArtCommandlet.cpp: change both). sneed, 2026-12-23:
"are the eyes realistic i cant tell?" - they were flat discs.

- The iris fills the eye (`IrisSize` 1.95 of a person's); what little white shows is brown round it.
- Fibres run from the pupil to the rim in three sizes, one colour next to the pupil (`kinEyesInner`) turning into another (`kinEyes`), with a
  pale ruff between, dark gaps, a dark edge at the pupil and a wide dark rim.
- The pupil is each animal's own, from its row in `Kins`: round for big cats and wolves, an upright slit with pointed ends for a fox. It opens in the
  dark; a fox's opens sideways.
- The iris lies under a clear wet dome that mirrors the lamp or the sun; the bare edge of the lids is near black and moist (alpha under .25 in
  `T_Kin<Kin>Fur`).
- A kin always uses our own eye material, also with "MetaHuman eyes" ticked: MetaHuman's has no slit pupil and a person's small iris.

## Emotes

sneed, 2026-12-23: "i assume furry emotes will work?"

- **Body emotes** are the pawn's own clips on the pawn's own bones: nothing to do. A kiss keeps both muzzles' length more between the heads
  (`GetMuzzleReach`). Hands brought to the face (blowing a kiss, eating) were not looked at; the no-clipping rule (branch uqvyde) should measure the kin's head.
- **Faces:** every made and captured expression plays, by the same 52 units. `SHARE` in `face.py` says how much of each a muzzle makes: puckered,
  rolled and stretched lips little (they folded into a hook), brows and mouth corners more. The kin's part of a unit is held at the same most
  as the pawn's (`Ceiling`), or the two come apart in strong expressions. Lower teeth and tongue go with every move of the jaw.
- **Ears** say most of it: back when cross, flat when afraid or hurt, half back when low, pricked when curious or talking, and a flick of one
  now and then. **Tail:** a dog's wags when glad, a cat's lashes when cross, both hang when low or afraid. One rule in `colony::BodyLife`
  (`moveEars`, numbers under `ears`), shapes `KinEarBackL/R` on the parts (the foot of the ear stays put), `SetTailMood` on the tail's swish.
  The creator's expressions lay the ears by `animalEarsFor`.
- `faces.py` then `FACES=faces/all.json ... tongue_film.py` draws all 39 (27 made, 12 captured) on a kin: do it after any change to a head.

## Scales: the lizard-kin

sneed, 2026-12-24: "make a lizard-kin model", "both genders", the scales "go over it as a skin tone". A kin like the others (row 4 of `Kins`,
`bScales`), with these differences:

- **The body is the pawn's own**, not reshaped: no `KinLizardBody`. Head, hands (`KinLizardHands`: broader fingertips with claws) and feet
  (`KinLizardFeet`) are shapes. No hair of any kind (`CreatorHairless`), fur locks, whiskers or outer ears; an eardrum lies in the skin.
- **Head** (`lizd.py`): the pawn's head points laid on a scanned living agama lizard, half of them within about half a millimetre. Long mouth line,
  heavy brow, nostrils high on the snout. The eyes look 42 (woman) or 44 (man) degrees outwards; looking about turns the iris from there.
- **Scales** (`lizard.py`): about 82,000 on a woman, 86,000 on a man, big and small mixed, each one placed by rule: size, height, overlap and direction come from where it is on the
  body (broad keeled plates on back and outer limbs, a finer belly, beads on face, eyelids and at every joint). They are painted, not modelled: one
  4096 sheet per body, `T_KinLizardScales_<body>` (R a number per scale, G height, 1 = 0.2 cm, B light), read by the same skin material
  with `KinScales` 1. `KinCoat` holds the markings as for a wolf: each scale takes one colour or the other, as a hair does.
- **Horn** (part kind 8): crest from crown to nape, spikes behind the jaw, a comb down the tail, in the colour of the scales they stand on.
- **Tail:** heavy at the root, on the tail bones all kin use, with the tile `KinScales.png` (made by `build_parts.py`).
- **Tongue:** dark, narrow and forked, same poses and rules. Teeth: small, and none may poke through the closed lips (`within`).
- **Colours:** green, sand, black (red eyes), rainbow agama (slate blue with a rust head), gold and bronze. Pupil: a tall slit that opens in the dark.
- Make the raw files: `KIN=lizard python3 lizard.py <folder>` (about a minute a body), then `preview.sh` as for every kin.

Row 5, the snake of the Serpentrix, is made by the same script and has wings besides: [serpentrix.md](serpentrix.md).

### Frill (women)

A short frill stands round a lizard-kin woman's head from jaw to jaw over the crown: 15 bony spines with thin skin between them.

- **Shape** (`frill.py`): four poses of the same points. Folded flat along the head is the parts' own shape; the shapes `KinFrillHalf` and `KinFrillOpen`
  spread it; `KinEarsFlat` presses it down under any headgear, as it does ears. Spines are kind 8 (horn), the skin is kind 9 in `KinArtSolid`.
- **Mood** (`frill` in `data/defs/Rules/BodyLife.json`, `moveEars` and `animalFrillFor` in `colony::BodyLife`, `pose.frill` 0 to 1): spreads fast in anger, fear and
  surprise, folds slowly, lies flat when calm, sad or asleep, and quivers in between.
- **Skin** (`T_KinWeb.png`: veins, height, thickness): light comes through it, so `M_KinSolid` is two-sided foliage with a zero colour for everything else.
- **Clearance:** no point goes under the skin folded, half or open with the head turned 60 degrees, down 35, up 40 or tilted 30.
- **Colour**: the web has the scales' own hue, brighter, with a third of their second colour, so it always goes with the skin.
- Five raised lines with small spines run over the forehead of both sexes to where the frill starts.

Lizard-kin women lay an egg every few days: egg-laying.md.

### Two faces

A lizard-kin, woman or man, has a lizard's head (`Lizard`) or a face close to a person's (`Skink`, after sneed's reference picture, 12-25). In the game the second is a
row of its own in `Kins` (`KinArt.h`) that is `Like` the first: the same colourings, hands, feet, body and rules. The player picks either under "Animal kin"; people of
the `LizardKin` lineage have both in equal parts.

- **Shape** (`lizh.py`, no scan): the pawn's own head reshaped by rule: big slit eyes set wide, a low flat nose with the nostrils turned to the front, full lips, heavy
  brows, no ears; a small chin on women, a broad jaw on men. `bPersonFace`: no muzzle, and the pawn's own face moves in full (`SHARE` is for muzzles).
- **Eyes:** the kin's iris, smaller, with some white round it (`KinEyeWhite`, `IrisSize` 1.24). `close()` lays the lids on the ball into both corners.
- **Ridges and lids:** five keels of thin plates up the forehead; dark spines on the women's upper lids stand in for lashes. Lips have fine scales and the coat's
  warm colour, redder (the same rule in `PawnKin.cpp` and `body.py`).
- **Make it:** `FACE=human KIN=lizard python3 lizard.py <folder>` writes the `skink` files; previews take the kin name `skink`.

## Tongue

sneed, 2026-12-23: "do those furries have long tongues? need panting animations etc and stuff for them too and licking etc."

- One tongue by rule for every kin (`tongue.py`): behind the lower teeth at rest, 5 to 7 cm past the lip when it hangs out (a wolf's longest).
  Its poses are shapes of the parts mesh, made over that head's own teeth, lip and open jaw: `KinTongueReach` (just out), `KinTongueHang`
  (panting), `KinTongueUp` (to the nose), and `KinTongueSide`, the tip either way on top of them. How far the jaw is open in each is in
  `KinArt.h` and in `JAW` in `tongue.py`: change both. Buds, blotches and wetness are in `M_KinSolid`.
- **A wolf's (or dog's) tongue** (`even` in `SHAPE`): broad from the root, the same width all the way, thin, a round tip and a soft groove, falling
  steeply from the lip. sneed on the first one: "narrow then widens", bad; the rule had measured the room between the teeth at a front tooth.
  Checked against photos of a husky and a white shepherd panting, from the front and the side.
- When it moves is one rule for every kin in `colony::BodyLife` (numbers under `tongue` in `BodyLife.json`): **panting** when out of breath or
  over its comfortable heat (a room's warmth counts), quick breaths, the mouth shut to swallow now and then, the
  tongue hanging over one side's teeth and after a swallow maybe over the other's, never while it talks, eats or
  sleeps; **licking its lips** now and then and after a meal; **licking a hand** while it stands about with the left one free (not drafted,
  not the player's own body): `FSimPawnLifeNode::RaiseHand` holds the hand under the mouth like a paw, on any body. People never do any of it.
- `tongue_film.py` draws it without Unreal from the rules' own numbers.
- Not yet: licking a wound or a friend, lapping water.

## Another kin

1. A free, real animal head (never AI-made), and a row for its tongue in `tongue.py`. Shape it with `tools/kin/` (below), which writes `assets/raw/kin/kin_<kin>_<body>.npz` and
   the masks `T_Kin<Kin>Coat.png` (spots or guard hairs, second colour, pale, dark marks) and `T_Kin<Kin>Fur_<Body>.png` (lie, bareness, skin).
2. A row in `Kins` in `KinArt.h` (with its pupil) and its coats in `PawnKin.cpp`.
3. A gene with `"visual": {"kin": "<Kin>"}` in `RaceGenes.json` and a lineage; the art steps `creator-bodies`, `kin-parts`, `kin-bare`, `makehuman-*`, `stumps-fit`, `kin-art`.
4. Gore (wounds, stumps, limp tail, bursting) comes by rule: [body-health.md](body-health.md), Grown parts. New materials of its own need `GrownMaterials::AddGore`.

**Another game:** the layer needs a body mesh with a known skin sheet and face units; what has to be fitted again is `mh_kin.py` (body
points), the rest reads the finished mesh.

## Tools

`shapes.py` (head, hands and feet on the body), `face.py` (face units), `parts.py` (ears, tail, locks), `coat.py` (masks) made the raw
files; `foxload.py`, `foxn.py` (and `leon.py`, `dogn.py`) read each animal's own model; `eyes.py` is the eye rule; they are workshop scripts with paths of the cloud machine they ran on. `clay.py` puts plain heads next to the real animal, front, three-quarter and side: look there before drawing fur.
`backclay.py` does the same from behind; `design.py` smooths the back of every kin's skull into the neck, and only the plain view from behind shows a ledge
there. **Pictures to show anyone come from `preview.sh` only**: the finished parts mesh on the game's own body and near outline. (12-23: the ears
sneed approved were drawn hair by hair on the smooth shape, and the game's version had a hard seam that nobody had seen.) `body.py` and
`furrend.py` draw hair by hair for shaping, and stamp their pictures so;
`preview.sh` and `gameview.py` draw the game's own cheaper fur without Unreal (same maths as `KinMaterials.h`: change both).

## Sources

- Leopard: Fab Standard licence. Shapes made from it are for the game, **never in this public repo**.
- Dog head for the wolf: "Police Dog" by Chenchanchong, CC BY 4.0 (credit needed).
- Lizard: "Model 59B - Sling tailed Agama - Mesh only" by DigitalLife3D (sketchfab.com), a scan of a living animal, CC BY 4.0 (credit needed).
- Fox: "FOX - Realistic 3D Model (demo)" by WildMesh 3D, **CC BY-NC 4.0: private use only**. Before the game (or another one with fox-kin) is sold or
  shared, fit the head to another real fox: `foxn.py` prepares the model, the marked points are in `kinfit.py`; the rest is made from them.
