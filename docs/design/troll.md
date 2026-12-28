# The troll

sneed 2026-12-27: "id like to see variations of fantasy world monsters, a troll would be good". Ours, made by rule ([monster-making.md](monster-making.md)); nothing in it needs the colony, so the
fantasy game can take it as it is. Data: `Things/MonstersUndead.json`, `Incidents.json`, `SoundCues/MonstersUndead.json`. Tests: the end of `HauntTests.cpp`.

| | size | what it is like | comes |
|---|---|---|---|
| `TrollYoung` | 0.62, 190 kg | your height, twice your width; breaks off when it is hurt | two or three, from day 7 |
| `Troll` | 1, 820 kg, 3 m stooped | walks round the wall to the bit without a wall | one, from day 12 |
| `TrollRiver` | 1, 830 kg | always wet: burns less, a little quicker, grabs people far more often; a net, a rope of found things, feathers | one, from day 11 |
| `TrollWar` | 1, 905 kg | smith-made iron: slower, much harder to cut or shoot, less afraid of fire, stays longer | one, from day 18 |

- **Hides** (`race.coats`): river grey-green, bog, stone, ash, clay. Which one follows from the animal, as everywhere.
- **Body**: huge belly, long arms, small head low between the shoulders, a nose that hangs, one tusk shorter than the other. It wears a worn hide loincloth on a cord, the belly over it; no genitals are modelled.
- **Moves**: a heavy man's recorded walk and stand, recorded swings and both fists into the ground; a run on its knuckles, the roar (beats its chest, arms wide), hit, death (knees, then its face) of its own. Belly, breasts, cheeks,
  jowls hang on springs (`swing.py`) and arrive late; the loincloth is heavy wet hide whose panels hold together (`seams`).
- **No two alike**: size, belly, arms, head, ears, nose, colour between two tints, and its own mix of claw rakes, sewn cuts, burns and old shot holes (`vary` in `assets/animal_art.json`, table in `pack.py`).
- **Grab**: takes somebody round the middle in one fist, holds them up, roars in their face, shakes, throws ([thrown-bodies.md](thrown-bodies.md)). `pack.py` measures the hand's way and writes it as the grab's `track`.
- **Fire** does it 45 % more harm. Bullets lose a quarter in the hide.
- Dead it falls limp and may lose the part the killing blow hit, as all monsters do.
- **Gear** of the last two: modelled by Astra (brief and result: project files dqobqy/troll-gear-job/), put on by `wear_gear.py`: iron goes stiffly with the skin under it, nets, ropes and belts give with it.
  Colours are dulled and dirtied there. In motion about 1 % of the iron sinks more than 3 cm into the flesh it presses on (shoulder and forearm, arm raised).

Make it again: `troll.py`, `troll_gear.py` (shape), `body.py Troll <folder> --tris 70000 --hard-sheet 4096 --coats bog,stone,ash,clay`, `moves.py`, `finish.py`, `pack.py --art`. Looks: `look_undead.py`. Moves: `acts_troll.py`.
With gear: `wear_gear.py <folder> Troll TrollWar.glb <new> --soft Belly --hide ash`, `TrollRiver.glb ... --soft Chest,ShoulderR,Head --hide bog`, then `pack.py Troll <new> <out> --as TrollWar --art`.
