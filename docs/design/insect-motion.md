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

## Looks (art step `insect-shells`)

- `surface.py` gives any model a shell: scanned leather grain, growth rings, pits, pale worn edges, dirt in the joints,
  dust on what faces up, bristles. `round=1` rounds a blocky model without more triangles; every shell is laid out afresh so
  no part is smeared. 4K for the warrior and ravager, 2K for the rest. It keeps skeleton, clips and material names, and stays near grey so the hive's colour tints it.
- `stalker.py` makes the chitinid stalker from a scanned Goliath birdeater (CC BY, credited in `animal_art.json`), with all its
  movements (kept in `stalker_clips.npz`; `remake` works them out again). It replaces the stand-in beetle.

Weakest: the ravager (open plates underneath and round the mouth) and the weight of a hit; both need a better model or motion capture.
