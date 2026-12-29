# The lich, the wraith and the walking dead

sneed 2026-12-27: "a lich, a wraith", "id go for a skeletal lich btw no flesh. but with lich attire", "quality fluid movements physisc etc. and dismemberment on death as a thing too like other monster".
Ours, made by rule ([monster-making.md](monster-making.md)), for this game and the fantasy game copied from it. Data: `Things/MonstersUndead.json`, `Incidents.json`, `Filth.json`, `SoundCues/MonstersUndead.json`.
Tests: the end of `HauntTests.cpp`.

| | is | fights with | hard to | comes |
|---|---|---|---|---|
| `Skeleton` | dry bones, a rusty sword, half a shield | chop, backhand, a leap | shoot (bullets find the gaps); a club does it | three to six, lying about in heaps, from day 5 |
| `DeadGuard` | kettle hat, mail, 2.4 m spear | thrust, sweep, lunge | cut | two to four in step, from day 10 |
| `DeadKnight` | full plate, greatsword, a tabard that had a lion on it | three slow heavy cuts; walks, never runs far | cut or shoot lightly | one, from day 20 |
| `Wraith` | a hooded shroud with nobody in it, two cold eyes, bone hands, broken chains; it floats | fingers that go through armour, a grip round the throat | shoot; **burns** | one or two at night, from day 13 |
| `Lich` | bones, silk, brocade, crown, the heart in gold round its neck, a staff | bolts of cold and rot from its hand, the staff, **calls the dead** | anything but clubs and bullets in number | one, from day 28 |

Each has four looks (`race.coats`): plain, drowned, ember, frost. The bones are from BodyParts3D (© The Database Center for Life Science, CC BY 4.0; credit in `assets/manifest.json`), reworked.

## Rules anybody can use

- **`race.raises`** `{"into": "Skeleton", "count": [2, 3], "every": 26, "seconds": 1.45, "range": 24, "most": 7, "held": true}`: while someone it is after is within `range`, every `every` seconds it stands
  and calls for `seconds` (its `Raise` clip), and that many get up round it, each out of a heap (`Lurk`, `Spring`), never more than `most` at once. `held`: when the last caller is dead, they fall. A blow that knocks it
  down or stuns it stops the call. When it calls follows from the clock and who it is, so nothing is saved (`HauntSystem::calls`, `raiseDead`, `letGo`).
- **`gaze` with `"hands": true`** in the art entry: the rays of [onlooker.md](onlooker.md) leave from hand bones, and the body plays its `Gaze` clip in time with them. `pack.py` measures where the hand is as it lets go.
- **`race.madeOf` bone or shroud**, with `rig.carry.madeOf` the same: chips of bone or rags instead of blood, no wounds in flesh. Dead, bone lets go of what it held at once, and skull, jaw, forearms and shins may come off as it lands.
- **`carry.sits`**: clips in which it is folded up on the ground, so the bones' own touching is not counted as clipping. **`hides`**: what lies under cloth.
- **Cloth of the dead** falls over them (`["Cloth", "drape"]` in `carry.limp`).

## How they move

Recordings of people ([monster-making.md](monster-making.md) "Recorded"; `moves` in `rigs.json`): the skeleton walks as a drunk does and sprints, the guard marches, the knight is proud, the lich walks with its staff. What a hand
holds stays the act's own (`keeps`). The wraith has nobody to record: a wave goes through it from the hips to the hood and out through the rags (`wave` in its `swing`), and the trunk comes after its blows (`after`, `acts_undead.py`).

## Making them again

`fetch_anatomy.py` (the bones), `lich.py`, `wraith.py`, `dead.py` (shape), `body.py`, `moves.py`, `pack.py --art`. Looks: `look_undead.py`. Moves: `acts_undead.py`. Film: `film_undead.py`, or in minutes `look_moves.py`.
A lich's or wraith's hanging cloth is a net of short chains (`swing.py`) that keeps off the legs and lies along the ground. Baking the lich at 4096 takes about 6 GB: nothing big beside it.
