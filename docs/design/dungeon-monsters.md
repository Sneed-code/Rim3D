# The dungeon monsters: spiders, mimics, slimes, mindleeches

sneed 2026-12-27: "id like to see variations of fantasy world monsters", "quality fluid movements physisc etc. and dismemberment on death as a thing too like other monster. do mindflayers too".
Everything here is ours, made by rule (`tools/monsters`), for this game and for the fantasy game that will be copied from it: nothing in it needs the colony. The
floating brain-eater of the old books is called a **mindleech** here. Data: `Things/MonstersDen.json`, `Incidents.json`, `SoundCues/MonstersDen.json`. Tests: the end of `HauntTests.cpp`.

| | body | what it is like | colours | comes |
|---|---|---|---|---|
| `SpiderHuntsmanYoung`, `SpiderHuntsman` | spider.py huntsman, 0.42 and 1 | fast, hairy, runs people down and holds them | brown, ash, ember | four to seven young from day 6; one or two grown from day 10 |
| `SpiderWidow` | widow | slow, hard shell, venom that armour does not stop | black and red, bone | day 13 |
| `SpiderPale` | pale | all leg, see-through skin, blind: goes by ear | | day 11 |
| `MimicChest`, `MimicCrate` | mimic.py | a thing somebody left, till one is 3 m away | oak and iron; a stencilled crate | day 9, day 7 |
| `SlimeCubeSmall`, `SlimeCube` | slime.py cube, 0.5 and 1 | clear, slow, with who it met before inside | green, amber | two to four small from day 8, one from day 14 |
| `SlimeOozeSmall`, `SlimeOoze` | ooze, 0.45 and 1 | a cloudy heap, comes up out of the water | yellow, rose, blue | three to six small from day 5, one from day 10 |
| `SlimeTar` | tar | black, wet and solid (not see-through), with arms, a skull in its face, ribs, two swords and a helmet stuck in it, each on a bone of its own; burns twice as well as anything | | day 12 |
| `Mindleech`, `MindElder`, `MindHusk` | mindleech.py + drape.py | robed, waits till somebody is alone; its thought goes through armour | plum; ivory robe. Gold plates. Starved, in strings | day 16, 30, 11 |

## Rules anybody can use

- **`race.splits`** `{"into": "SlimeCubeSmall", "count": [2, 3]}`: killed, that many of the other get up round it, on its side and hunting (`HauntSystem::comeApart`). Not if it died burning.
- **`Lurk` and `Spring`** clips: what lies in wait (`race.ambush`) stands in Lurk's first picture, and plays Spring as it wakes. Without them it uses Idle, as the Widow Fig does.
  While it is folded up its feet are not laid on the ground.
- **`jelly`** on an import in `assets/animal_art.json` (`take`, `cloud`, `bend`): the first of its two materials is made see-through (`JellyArt.h`). It is as thick as what stands behind it is far, so bones and ground
  show through the thin parts and drown in the deep ones.
- **`rig.carry.melts`**: dead it runs out by its own Death clip and does not fall limp. Everything else here falls limp.
- **Cloth on a net of chains** (`drape.py`, `swing.py`): a robe is a ring of short chains on the hips that swing, keep off the legs and lie down along the ground. Skin under a robe is cut away.

## Making them again

`spider.py`, `mimic.py`, `slime.py`, `mindleech.py` then `drape.py` (shape), `body.py` (light mesh and sheets, about 18 minutes in the cloud), `moves.py` (every clip, checked), `finish.py`, `pack.py --art` (GLB,
hitboxes, grips, sounds). `body.py --only-coats --coats ash` paints another colour on the same body; `recoat.py` only turns one colour of its sheet into another; `marks.py` draws the cuts, mould, mud and burns. Looks: `look_den.py`. Movements: `acts_den.py`, `acts_leech.py`. Pictures and film: `film_den.py`.

Mimic, slime and spider bodies have no moving part that is a door or a building (sneed 2026-12-25: none of those).

What is stuck in the tar rides on the skin round it (`"stuck": "Bit"` in `rigs.json`, `weight.py`), or a skull slides out of its face when it strikes. After its bake one stray strand at the right elbow was given back to the arm by hand in `Body.npz`: look there again if it is ever baked anew.
