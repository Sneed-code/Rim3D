# How the hive insects move and look

## Feet (`LegGait`, `LegPlant`)

One rule for every insect, any number of legs. The clip gives the pose; the rule decides where each foot stands.

- `LegGait` (sim plugin, plain C++, no game state): a foot stays where it was put until the body has moved too far from it,
  then steps to where the body will be. Neighbouring legs never step together. The body settles to the height and slope of
  the ground under its feet. `bend` turns each leg's bones so the tip reaches its foot, keeping the clip's bend.
- `FSimLegPlant` (`game/Source/Rim3D/LegPlant.*`) runs it on the drawn model up close (Near and Mid detail). The ground is the
  sim's ground height at each foot. During a strike the feet hold, except a leg the clip lifts well up: that one is the clip's.
- Which bones are legs: `rig.legs` in `assets/animal_art.json`, found by `tools/insects/legs.py`. `tip` is metres outward and
  up from the last bone. Flyers and the tunnelwyrm have none (the wyrm keeps its body trail).
- `tools/insects/gait.py` runs the same C++ in Blender, for clips and films.

Limits: feet know the ground's height, not loose stones on it. The sim keeps insects on the floor, so nothing climbs walls.

## A creature with rules of its own

`rig.gait` beside `rig.legs` sets any `LegGaitRules` value by name; none of the insects has it. `rig.carry` says which bones bend into turns and whip on stops, where
its neck is, how fingers close, how fast it turns and blends, and whether its feet go on top of low things (`climbs`). A `tip` of three numbers is metres ahead, to the
left and up. `stretchMost` is how straight a leg gets before it must let go of the ground (0.86 of its length unless said). `roomShare` keeps the feet of one side in order: none lands level with or past the next one (legs close together tangle without it when the body sets off, stops or turns hard). `twistMost` is how far (radians) a body turns over a planted foot before that foot steps round (0.6 unless said; a gate whose legs stand beside its doors needs 0.1). `flatFoot` is for feet that are hands or paws: the whole hand keeps its lie while it stands. The Guess is the first ([party-line.md](party-line.md)).

## Rough ground (any creature or machine on legs)

The ground itself changes the walk. `LegGait` measures how uneven it is by where the feet stand, against the creature's own
size (a bump that troubles a spider is nothing to a thrumbo), and slope counts too. By that one number, 0 to 1:

- steps get shorter (to 38%), higher and slower to come down, and a foot reaches its place early and feels its way down;
- each foot looks round the place it meant to go for a leveler hold, and swings over what stands in its way;
- the body tilts with the slope, bobs harder and rises over what is under its belly;
- now and then a foot on a steep hold slips, and the body drops towards it.

All numbers are in `LegGaitRules`; nothing is random (which foot slips follows from its step count). Two ways in:

- `step`: the rule makes the steps itself (hive insects, legs listed in `rig.legs`).
- Up close `bend` gets the ground too: a standing foot lies to the slope under its toes, and no part of the leg goes through a
  hump (knees go round or over it, the foot comes off a little rather than sinks in). `footShare` and `girthShare` are the
  foot's reach and the leg's thickness. Measured on the warrior over broken ground: at most 15 cm deep before, now a claw tip
  of 1 to 4 cm.
- Striking arms and jaws (`rig.arms` in `animal_art.json`, written like `legs`) go through `keepUp`: a claw whose clip would take
  it through the floor (the ravager's did, by 32 cm) swings up about its root and skims over instead.
- `follow`: the clip keeps its own walk and the rule lays it on the ground. For everything else. On an even floor it changes
  nothing. A two-legged body stays upright and lets its hips down to the lower foot instead of tilting. The clip plays a
  little faster on rough ground, for the shorter steps.

`findLegs` finds the legs of any skeleton by its shape, no names or data needed. Tried on 11 of our models (yak, cougar, thrumbo,
scyther, lancer, juggernaut, termite, scorcher, warrior, ravager, stalker): right on all. The ravager's and razorwing's striking arms
count as legs by shape, which is why the insects keep their lists. War and worker machines use it in the game now, up close.
Living animals are drawn without the poseable copy it needs, so their legs do not adapt yet: switch them on after a look in the game.
People keep their own foot code.

Cost: full care (holds, slips) only at Near detail; Mid has steps and tilt only; further off nothing.

The sim agrees: `footingSpeedFactor` slows every walker on foot by bumps and side slope over a step of its own (at most 30%).
About 5% of a normal map is rough enough to notice. Slope ahead and ground type already counted. Paths are planned without it.

## Hits (`StrikeDrive`)

- The body draws back and sinks, drives in over planted feet, fastest as the blow lands, sinks in a little further, then gathers
  itself, slower the heavier it is. It never drives further than the room before the one it strikes.
- The clip nearly stops for 0.06 s when a blow connects.
- The sim drives the one struck back by the root of the two weights (`SoulsRules`: `pushWeightMost`, `pushBigRatio`). Near equals
  keep the push as it was, so duels between people are unchanged.
- The one struck rocks by the same share; an attacker over 120 kg beats dust from the ground. Blood is the usual.
- `strikeAt` in `animal_art.json` says when each clip's claw lands (measured from the claw's own speed).

## Looks (art step `insect-shells`)

- `surface.py` gives any model a shell: scanned leather grain, growth rings, pits, pale worn edges, dirt in the joints,
  dust on what faces up, bristles. `round=1` rounds a blocky model without more triangles; every shell is laid out afresh so
  no part is smeared. 4K for the warrior, ravager and tunnelwyrm, 2K for the rest. It keeps skeleton, clips and material names, and stays near grey so the hive's colour tints it.
- `stalker.py` makes the chitinid stalker from a scanned Goliath birdeater (CC BY, credited in `animal_art.json`), with all its
  movements (kept in `stalker_clips.npz`; `remake` works them out again). It replaces the stand-in beetle.

- `flesh=1` fills hollow plates and open joints with soft flesh, one lump per bone, so nothing stretches and no black holes show.
- The skin is cut into few large pieces and packed tight; parts nobody sees get a third of the room. This took the ravager from
  about 340 to 730 pixels a metre on the same 4K sheet (nine tenths of the sheet had been empty).

Weakest: the edges of the ravager's plates are still a little angular from 30 cm away.

## Faces (`tools/insects/eyes.py`, last part of the `insect-shells` step)

Runs on the painted models. Compound eyes with a real honeycomb set in a rim of shell, three small eyes on the crown, quick flicks of
the feelers and short glances in the idle clip. It also tidies what one sees at arm's length: the queen's neck is a folded sleeve of skin
that stays under her hood and bends with the head, flakes of flesh lying on a shell are taken off, and shoulder flesh that stuck out
through its shell is drawn in under it.

Joints and feelers (12-23, same script): one dark folded skin runs inside every leg under the shells, so a joint never shows a hollow
plate; feelers are tapered, ringed and haired.

## A shell of its own for each kind (`look=` in `tools/insects/surface.py`)
Colours, bands, dust, pores, scars and shine per kind in the `LOOKS` table: queen (chestnut, fine lines, dark red veins), ravager (iron
black, scarred), warrior (sand with dark bands), razorwing (black and burnt orange), wyrm (pale, caked with earth).
- Solid shoulder shields: the ravager's and queen's plates are closed bodies with a rolled edge, never one-sided sheets that show a hollow.

LESSON: the speckle that covered every shell was not colour. Bumps finer than the texture's own dots were baked with one sample, which
gives random normals and glitter. Look at the NORMAL sheet itself; keep bumps broader than two dots and bake normals with several samples.
