# Serpentrix

sneed, 2026-12-24: a snake woman "with leather flying wings", "legs, arms, tail - wings (scaled) - scales all over", "still with same base
anatomy", "snake face", "normal feet so no foot grabbing, talon moves", "wings behave different to feathers", "when they land their
feet aren't rigid", "male genders too".

Women and men. A pawn like any other with three things put on by rules that were there already: an animal kin ([kin.md](kin.md)),
wings ([harpies.md](harpies.md)) and flight ([flight.md](flight.md)). Any lineage can mix them the same way: gene
`visual.kin` names the animal, `visual.wings` is `Feathers` or `Leather`, `flight` makes it fly.

## The snake

Row 5 of `Kins` (`KinArt.h`), made like the lizard-kin (`KIN=snake python3 lizard.py <folder>` in `tools/kin`).

- **Body shape is the pawn's own**: no `KinSnakeBody`. Scales go over it as skin, colours can change.
- **Head**: the pawn's head points laid on a real python's head from a free scan (credit in `assets/manifest.json`), within 1.4 mm for half
  of them, so faces and speech work. A long flat wedge with a low crown, wide jaws, a long mouth full of teeth, forked tongue, thick neck.
- **Never to be taken for a lizard-kin** (sneed 2026-12-24: "more snake like head - so no frills ... including eyes"): no frill, crest, horn or hooded
  brow; big flat head plates and one row of tall lip plates with heat pits; a dark band through the eye and a dark arrowhead on the crown.
- **Bigger than its art** (sneed 2026-12-26): drawn 1.30 times, on a neck 1.20 times as thick, both sexes (`kin.md` "The head's size").
- **No sharp corners** (sneed 2026-12-24): the crown is rounded (`dome`), the whole head eased in and out (`soft`), and the creases between scales are shallower than the
  scan's. The woman's head is sleeker than the man's: narrower, a finer jaw and neck, larger eyes (`STY` in `lizd.py`).
- **Eyes**: set further to the sides, wide round openings without painted lids, a needle-thin slit nearly as tall as the iris, and an iris of fine metal
  grains instead of an animal's fibres (`iris()` in `eyes.py` and `MhKinEyeCode`, for any pupil taller than 0.77: change both).
- **Scales**: about 65,000, each placed by rule. Long smooth ones in rows down the back, broad ones over throat and belly; on the head the python's
  own plates from the scan, and rule-made ones where the scan is worn smooth.
- **Skin**: `KinScales` 2 instead of 1 (duller than a lizard: 0.54 rough). Six colourings, all of real snakes.
- **Clothes** lie down on the thicker neck (`settled` in `tools/makehuman/mh_kin.py`, for every scaled kin).

## The wings

`SK_LeatherWings`: a scaled arm, four long clawed fingers, a thumb hook, and skin between them. It rides the feathered wing's nineteen bones
a side, so the same code flies, folds, packs and loses it: guides 1, 3, 5 and 7 are fingers, 0, 2, 4 and 6 the skin between. What differs is
`WingKind::Leather` in `FlightPose.cpp`:

- the upstroke draws the fingers together and the skin slackens; the downstroke snaps it taut and bellies it. Feathers twist and part instead;
- the beat is deeper and slower at the wrist, the skin follows the fingers late;
- folded, the fingers close like an umbrella against the arm instead of sliding over each other.

Thick scales run out from arm and fingers and thin away one by one over the skin, which has fine flat ones all over. Light comes through the thin parts; veins stay dark. Colours use
the feathers' numbers: main = scales, tip = skin, mark = the light through it. They follow the snake's own colouring, the light through them too (its hue, a little blood in it), until the player picks
others; "Wings like the scales" goes back.

Files: `tools/serpentrix/leather.py` (shape), `leather_paint.py` (pictures), `build_leather.py` (Blender, FBX and three lower levels of detail),
the `harpy-art` step. 16,900 triangles a wing pair close up, 970 far off.

## Strengths and weaknesses

Heat pits: darkness never slows them. Venom blood: poison and toxic air do half the harm. Cold blood: they feel the cold 10 C sooner than a
human. Hollow bones: 10% fewer hit points. And nothing goes on their backs ([flight.md](flight.md) "Nothing on the back"). The genes are in
`RaceGenes.json`; metabolism stays 0.

## The tail in the air

sneed 2026-12-24: "too rigid in flight ... it needs to hang lower, the wings clip it. It moves as they fly to help balance".
`FlightTail` (`FlightPose.h`), for any tail with bones `tail_01..07`: a loose, heavy tail that hangs well under the hips, a wave swims down it without
end, it swings against the bank, heaves with each beat, lags behind every change of speed and drops as the flyer lands.
Its links are of equal length, like the model's joints. Near the ground it comes down in the same curve as a standing one and lies on it.
It never enters the space the wings beat through: the inner hind edge of the skin is kept over it (`kSkinOverTail`), and legs with a tail between them
hang lower and wider. `WingRaceTests.cpp` "the tail hangs low" measures wings, legs and ground through beats, turns, leap and landing. On the ground the tail is the walk's own again; sitting and lying
is [wings-tails-rest.md](wings-tails-rest.md).

## Landing

`FlightPoseIn::human` (any flyer without bird legs). In the air the feet hang with pointed toes. On the way down they reach for
the ground; the toes touch first, then the ball, the toes lie down under it, and the heel settles over about half a second, the second
foot a sixth of a second after the first, while the knees give a little and come up again.

## Flight numbers

`SerpentrixBody`: a harpy's on skin instead of feathers, so a little faster, turning tighter, gliding less far and tiring sooner. No
`talons`: no grabs from a dive and no kicks. They carry people off in both arms ([flight.md](flight.md) "In its arms").

## Eggs

An egg every few days, as harpies and lizard-kin women do: egg-laying.md.

## Wounds

By the rules of every race ([body-health.md](body-health.md), Grown parts): nothing of its own. Hurt leather wings show holes and rips until they mend, and a lost one ends
flying for good ([flight.md](flight.md), "A hurt wing").

## Not yet

Never seen in Unreal. Their people is the Pantiles, on mountain islands in the air ([sky-towns.md](sky-towns.md)).
