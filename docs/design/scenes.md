# Scenes the player watches

A short film with the game's own camera: shots, lines at the bottom of the screen, sounds and light, all in one text file per
scene. First one: **the Ordo Historia** (sneed 2026-12-24), `data/defs/Scenes/OrdoHistoria.json`, 11 shots, 2 min 37 s.

**Standing rules (sneed 2026-12-24)**: a scene can always be skipped. The player's character never speaks; a woman narrator says
what she thinks. Subtitles now, voices later. Nothing in a scene is the only place where the player can learn something.

Code: `ColonySim/Film.h/.cpp` reads a scene and works out the picture for any moment (tests `Tests/FilmTests.cpp`);
`UFilmSubsystem` plays it. No game state: the game is paused while it runs, and skipping changes nothing but the time.

## When one plays

A thing whose def has `"use": { "scene": "<name>" }` plays it when the player uses it (`SiteThingUsed`). The quest step is done
at that moment, not at the end of the film. To look at one at any time, open the console and type `Scene.Play OrdoHistoria`;
`Scene.Seek 40` jumps to second 40, `Scene.Play` alone stops it. **Hold Space** to skip, Esc for the menu.

## Changing the shots

Open the scene's file, change numbers, save, start the game. `python3 tools/check_defs.py` and the tests say in words what is
wrong: a line that runs past the end of its shot, one too long to read in its time, a name that doesn't exist.

Places are in metres from the middle of the thing, on the floor: **x** towards the player (she stands at 1.5), **y** to the
side with more room, **z** up. `{"near": "face"}` is a place too: `face` (hers), `you` (her chest) or one of the scene's
`places`, with `at` as an offset.

| In a shot | What it does |
| --- | --- |
| `seconds` | how long it lasts |
| `camera`, `cameraTo` | where the camera stands, and where it has got to at the end |
| `look`, `lookTo` | what it looks at |
| `lens`, `lensTo` | 24 shows the whole room, 35 is normal, 50 a person, 85 a face |
| `ease` | how it moves: `even`, `soft`, `settle` (fast, then slow), `gather` (slow, then fast) |
| `fstop`, `focus` | small number: soft background; what is sharp |
| `shake`, `roll` | 0 is a stand, 1 a hand; tilt in degrees |
| `lines` | `at` (second), `for` (seconds), `who` (a key of `speakers`), `text`; `voice` later names a sound |
| `cues` | one thing at one moment: `kneel`, `stand`, `hand` (reaches out), `handDown`, `dust`, `sound`, `feel` |
| `tracks` | things that go up and down: lists of `[second, value]` |

Feelings: neutral, happiness, anger, sadness, contempt, surprise, fear, disgust.

Tracks: `fade` (1 is black), `light` (how bright the machine is), `white` (0 cold blue, 1 warm white), `sound:<name>` (one of the
scene's `sounds`), `pose:<part>:pitch` (nods down), `:yaw` (turns), `:roll` (tilts), in degrees. A track goes on into the next shot
until that one says otherwise.

The camera is kept out of the walls and the scene's `solids` by itself, and small furniture in its way is hidden for the shot.

## Somebody on the stage who is not a pawn

`actor.parts`: each a mesh, a `pivot` it turns about and a `parent` that carries it. The meshes are modelled where they belong,
so with every pose at 0 they fit together. While the scene plays they stand in for the thing itself, which is one still mesh.

## The Ordo Historia's body

`tools/story/ordo.py` (shapes), `tools/story/make.sh` (paint and export). MakeHuman's body (CC0) for the head and hands, the
rest our own; surfaces from ambientCG (CC0). A woman of about 45 made of silicone over steel, in a grey wool coat, sitting in a
bolted chair and wired by the collar to the cabinet of her records. The hatch in the left side of her head stands open and most
of what was in it is gone: her core can't be mended or put to other use. She is an adult and is dressed for a schoolroom.

Her hair is `tools/story/hair.py`: about 6,000 strands as real threads combed from the hairline into the knot, laid on after the paint
with a sheet of their own (`OrdoHair`). They are 1.2 million triangles of the head and rely on Nanite; never bake them.

## A new scene

1. Copy the file, give it a new `defName`, change `speakers`, `places`, `sounds` and `shots`.
2. Give a thing `"use": { "verb": "...", "scene": "<name>" }`, or call `UFilmSubsystem::PlayNamed` where a place on the map is known.
3. New sounds go in `SoundCues` like any other ([sound.md](sound.md)); the first scene's are made by `tools/make_scene_sounds.py`.
