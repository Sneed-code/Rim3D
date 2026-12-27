# The troll

sneed 2026-12-27: "id like to see variations of fantasy world monsters, a troll would be good". Ours, made by rule ([monster-making.md](monster-making.md)); nothing in it needs the colony, so the
fantasy game can take it as it is. Data: `Things/MonstersUndead.json`, `Incidents.json`, `SoundCues/MonstersUndead.json`. Tests: the end of `HauntTests.cpp`.

| | size | what it is like | comes |
|---|---|---|---|
| `TrollYoung` | 0.62, 190 kg | your height, twice your width; breaks off when it is hurt | two or three, from day 7 |
| `Troll` | 1, 820 kg, 3 m stooped | walks round the wall to the bit without a wall | one, from day 12 |

- **Hides** (`race.coats`): river grey-green, bog, stone, ash, clay. Which one follows from the animal, as everywhere.
- **Body**: huge belly, long arms, small head low between the shoulders, a nose that hangs, one tusk shorter than the other. It wears a worn hide loincloth on a cord, the belly over it; no genitals are modelled.
- **Moves**: walk and run (7.5 m a real second) by the foot rule, idle (scratches, sniffs, looks), open hand, back of the hand, both fists into the ground, roar, hit, death (knees, then its face). Belly, breasts, cheeks, jowls and
  the loincloth hang on springs (`swing.py`) and arrive late.
- **Grab**: takes somebody round the middle in one fist, holds them up, roars in their face, shakes, throws ([thrown-bodies.md](thrown-bodies.md)). `pack.py` measures the hand's way and writes it as the grab's `track`.
- **Fire** does it 45 % more harm. Bullets lose a quarter in the hide.
- Dead it falls limp and may lose the part the killing blow hit, as all monsters do.

Make it again: `troll.py`, `troll_gear.py` (shape), `body.py Troll <folder> --tris 70000 --hard-sheet 4096 --coats bog,stone,ash,clay`, `moves.py`, `finish.py`, `pack.py --art`. Looks: `look_undead.py`. Moves: `acts_troll.py`.
