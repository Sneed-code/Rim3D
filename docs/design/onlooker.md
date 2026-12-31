# The Onlooker

sneed (2026-12-26): "can you make a monster thats basically a dnd beholder in great detail etc? (the floating beholder) ... it has size, scale skin varieties can you
get that realism etc and remmbe the ruels with lighting wetness heen etc."

A round body that floats, one great eye, a mouth as wide as it is, and nine small eyes on stalks that do the harm. It comes by night, from the edge ([haunts.md](haunts.md)).
Nothing in the game calls it by the name from the other game.

## Sizes and hides

| Def | Size | Weight | Comes | Eyes at once | Rays |
|---|---|---|---|---|---|
| `OnlookerYoung` | 0.60 (top at 1.4 m) | 48 kg | 3 or 4, from day 7 | 1 | fire, ice, shove |
| `Onlooker` | 1.15 (2.7 m) | 330 kg | alone, from day 12 | 2 | all four |
| `OnlookerOld` | 1.60 (3.7 m) | 880 kg | alone, from day 28, rare | 3 | all four |

One body, one set of movements; hitboxes and the places of the eyes are the same ones, scaled (`SIZES` in `tools/monsters/pack.py` writes them). Five hides: plum, bog, ash, rust
and deep. `race.coats` in the def says how many there are; the sim gives each one its own for life (`ThingView::animalLook.variant`), `variants` in `assets/animal_art.json` has the models.
Another hide: a new name in `look.py` and in `COATS` in `pack.py`, then `body.py --coats <name>`; it shares shape, bumps and gloss with the rest
(`--only-coats` leaves the first pictures as they are), then `finish.py` and `pack.py --coat`.

## What its eyes do (`gaze`, Gaze.h; tests: GazeTests.cpp)

Any creature can have it: a `gaze` block on its def. An eye picks somebody, fills with light for `aimSeconds` and follows them, then a line stands there for `beamSeconds` and ends at
the first solid thing.

- **You can get away from it.** The line follows more slowly (`sweep`) than somebody runs across it. Running straight away doesn't help. Everybody who sees an eye fill gets out of
  the way by the rule that serves for charged spells.
- **What stops it:** walls, buildings, other people, energy domes.
- **Once a look** it does what it does: `burn` (a burn, and it sets light to where it lands), `cold` (ice, [Frost.h](abilities.md)), `shove` (thrown back by weight), `rot` (acid that eats armour).
  Never the same twice running.
- Knocked down, stunned, frozen or held, its eyes let go.

`eyes` is a flat list of places (ahead, left, up in metres), highest first: the first is the one it sees with, and the order is that of `gaze.eyes` in `assets/animal_art.json`, so the
drawing uses the same eye.

## How it fights (FighterGaze.cpp)

It hangs back at `keep` metres or more and looks for `farSeconds`, then comes in and bites for `nearSeconds`, then hangs back again. Behind a wall it doesn't wait: it comes round.
Its hunting before that is `race.hunter`, as with the others.

## On screen

- `AnimalActorGaze.cpp`: every eye looks for itself over whatever clip plays. An eye that aims looks where the sim says; the rest dart about, more often at whoever it fights.
  Limits: the end of a stalk 58 degrees, the ball 34 more, the great eye 24.
- `GazeRaySubsystem`: the filling eye and the line, `M_SpellRay` (art step `spell-art`, `Ray` in `SpellFxShader.h`; `node tools/spellfx/preview.js` draws it in a browser). Real light falls
  from the eye and from where the line lands. Fire licks, frost glitters, a shove goes out in rings, rot is two ropes wound round each other.
- It has no legs, so no foot rule; its height is in the model, not `flight.height`.

## Lids (sneed 2026-12-26: "sure fore the mosnter eye")

The great eye blinks, squints while its eyes fill and flies open as they burn (`gaze` in `acts_float.py`), snaps shut when it bites or is hit, and scowls and widens with its mood. Every small
eye blinks at its own time. No lid may touch an eyeball, whichever way it looks: `tools/monsters/lids.py` measures every eye in every clip. What makes it so: the light body's eyeballs are
all but round (`finish.py` takes off the bulge of the wet dome), a closing lid lifts forwards as it slides over, and a small eye sinks a third of itself into its socket meanwhile, as a frog's does.

## Its mouth (sneed 2026-12-26: "i hope its mouth isn't just locked")

It is never still. The jaw works, sideways too, as if on something tough; the tongue lifts, rolls and feels about; the lips curl one side at a time (bones `LipU`,
`LipD`, `LipL`, `LipR`); the brow knots; the stalks writhe, more the further out. After somebody all of it is wider and quicker (`mouth()` and `sway()` in `acts_float.py`).
Its drool is real: [drool.md](drool.md). The first version had spittle modelled on and a tongue stuck to its jaw; `slobber.py` mends both on the finished body.

## Dead

It falls limp by the rule for loose things, from the pose it died in: the body rolls, every stalk hangs (`stalk` in `LooseRules.json`, 85 degrees a joint), the jaw drops.
Checked with `limp.py`. Gore as [monsters.md](monsters.md) "Never down, gored only in death": a stalk, two, or the jaw comes off.

## Made with

`tools/monsters/`: `sculpt.py` and `onlooker.py` (the shape), `look.py` (hide, eyes, teeth), `body.py`, `finish.py` (the last touch on the sheets), `acts_float.py`, `lids.py` (the check of the lids), `pack.py`, `film_float.py`; sounds `tools/sounds/monsters_float.py`.
How: [monster-making.md](monster-making.md) "Floating ones".
