# Scenes the player watches

A short film with the game's own camera: shots, lines at the bottom of the screen, sounds and light, all in one text file per
scene. The one in the game: **the ship's core** (sneed 2026-12-24), `data/defs/Scenes/ShipCore.json`, 9 shots, 1 min 44 s.
Short on purpose: whatever takes longer to say is on the persona's page ([persona.md](persona.md)).

**Standing rules (sneed 2026-12-24)**: a scene can always be skipped. The player's character never speaks; a woman narrator says
what she thinks. Subtitles now, voices later. Nothing in a scene is the only place where the player can learn something.

Code: `ColonySim/Film.h/.cpp` reads a scene and works out the picture for any moment (tests `Tests/FilmTests.cpp`);
`UFilmSubsystem` plays it. No game state: the game is paused while it runs, and skipping changes nothing but the time.

## When one plays

A thing whose def has `"use": { "scene": "<name>" }` plays it when the player uses it (`SiteThingUsed`). The quest step is done
at that moment, not at the end of the film. To look at one at any time, open the console and type `Scene.Play ShipCore`;
The other way: a step of the story with the goal `Scene` ([story.md](story.md)), an event `StoryScene`. Such a scene is `"loose": true`: it
belongs to no thing and plays where the player stands. The middle of the stage is then 1.5 m in front of her, on the side with the most room.
`TheChip` is one (9 shots, 1 min 52 s: the head and what was in it); `TheRadio` (38 s) belongs to the radio in the wreck.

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
| `cues` | one thing at one moment: `kneel`, `stand`, `hand` (reaches out), `grip` (the fist is shut round something, there from the first picture), `handDown`, `dust`, `sound`, `feel` |
| `tracks` | things that go up and down: lists of `[second, value]` |

Feelings: neutral, happiness, anger, sadness, contempt, surprise, fear, disgust.

Tracks: `fade` (1 is black), `light` (how bright the machine is), `white` (0 cold blue, 1 warm white), `sound:<name>` (one of the
scene's `sounds`), `pose:<part>:pitch` (nods down), `:yaw` (turns), `:roll` (tilts to its left), in degrees, `:rise` (metres up) and
`:out` (metres towards the player; 50 and more takes the part off the stage). A track goes on into the next shot
until that one says otherwise.

The camera is kept out of the walls and the scene's `solids` by itself, and small furniture in its way is hidden for the shot.

## Talks: scenes that film themselves

A scene where people talk needs no shots. Write who stands there and what they say; the game picks the cameras, checks that nothing is in the way,
moves people to a clear spot if it must, and has them look, gesture and make faces by the mood of the line. `data/defs/Scenes/TalkTrial.json` is a whole one.

```json
{
  "defName": "TheLandlady", "source": "ours", "label": "the landlady", "loose": true,
  "speakers": { "you": {"name": "You"}, "them": {"name": "Oda"}, "radio": {"name": "Radio", "machine": true} },
  "talk": {
    "people": ["you", "them"],
    "enter": true,
    "lines": [
      {"who": "them", "text": "You came. Nobody else did.", "mood": "warm", "answer": "curious"},
      {"who": "radio", "text": "Two minutes.", "answer": "uneasy"}
    ]
  }
}
```

`people`: who stands there, the player's character first; she never speaks. A speaker who isn't in `people` is only heard (a radio, the narrator).
`enter`: she walks in. `"opening": false`: no first picture with everybody in it.

| In a line | |
| --- | --- |
| `who`, `text` | as in any scene |
| `mood` | how it is said: plain, warm, happy, love, curious, urgent, serious, uneasy, afraid, sad, cold, angry, disgusted, surprised |
| `answer` | the same, for the face of whoever listens |
| `to` | whom it is said to, with three people or more |
| `gesture` | a clip of the Social set instead of the mood's; `none` for no gesture |
| `shot` | `over`, `close`, `medium`, `two`, `wide`, `listener`, a camera technique by name (below), or the name of one of the scene's own `shots`, made by hand |
| `seconds`, `pause`, `voice` | its time (else by its length), the quiet after it, its sound |

Leave out whatever you don't care about. Moods, lengths and distances are numbers in `data/defs/Rules/TalkScenes.json`.

**To start one**: a quest step with the goal `Scene` names it, like any other scene; or the command `QuestCommand{action "talk", kind <scene>,
quest <the other person>}`; or `Scene.Play TalkTrial` in the console. If nobody is named, the nearest friendly person within 12 m is meant; a quest
step plays even with nobody about, and the missing one is then only heard. For one particular person use `Sim::startTalk` or the command.
It is refused, in words, when the other one is too far off, out cold, flying, or an enemy is near.

### How a shot is picked

Code: `TalkScene.h/.cpp` (the rules; knows only bodies and a "can I see from here to there"), `TalkSight.h/.cpp` (the map as it stands),
`SimTalk.cpp` (who, where, held still), `UFilmSubsystem::PlanTalk` (again with the real bodies and everything Unreal knows is solid).

1. **The kind**, by the line: over the shoulder usually; close for a strong mood; the listener in the middle of a long line; both people now and
   then; the speaker alone for a voice that isn't there. Never the same picture twice in a row as a cut.
2. **The place**, by the bodies: heights, widths, wings, tails, horns and seats are measured, so a child and a giant are both framed by the face.
   The camera stays on one side of the two, so they never swap places on the screen.
3. **The view**: the lens needs 18 cm of free air, 28 cm to anybody's skin, and a clear line to the eyes, the mouth and the edges of the head.
   If not, it tries closer, higher, wider and round the side, then another kind of shot, then the other person's face.
4. **The spot**: if no camera will do, people are moved up to 6 m, never through a wall, and at a wider distance the bigger they are. Seated
   people and those at a post stay; the player's character is moved instead. The camera never goes through anything: there is no "near enough".

### Camera techniques

The plain shots above carry a talk. On top of them, `techniques` in `Rules/TalkScenes.json` is a list of ways to film one particular moment. The moment is
read off the line: its mood, the listener's `answer`, a question mark, whether it is the strongest line of the talk, the last one, or an answer to
heated words in kind. **So changing the words or the mood changes the camera, and nobody does camera work.** The first in the list that fits and has
a good, clear view along its whole move is used; else the line gets its plain shot.

| | When | What it looks like |
| --- | --- | --- |
| `peak` | The one strongest line of the whole talk. | Closest of all, creeping nearer. |
| `quarrel` | Heated words that answer heated words. | Tighter and held in the hand, so it trembles. |
| `threat` | Whoever speaks coldly or in anger. | From below, so they loom. |
| `secret` | Something comes out that surprises or frightens whoever hears it. | A slow creep towards the face. |
| `lastword` | A talk that ends on something grave. | A slow creep, and the silence after it is held. |
| `parting` | A talk that ends gently. | Back and away until everybody is small. |
| `weak` | Somebody afraid. | From a little above, so they seem small. |
| `alone` | Somebody sad. | Away from them, with empty room behind their back. |
| `crooked` | Unease, or disgust: something is wrong here. | The picture slowly leans. |
| `tender` | Love. | A long lens: the face sharp, the world behind it soft. |
| `together` | Warmth between them. | Both in one picture. |
| `apart` | Coldness that goes on. | Alone in the picture, no shoulder of the other. |
| `blow` | The strongest line lands on somebody it frightens or stuns. | The camera comes nearer while the lens widens: the face stays, the world behind it slides away. |
| `hit` | A line that hurts, frightens, angers or surprises whoever hears it. | Their face, from just before the last word and into the silence. |
| `silence` | She is asked something: she never speaks, so her look is the answer. | Her face, while the answer doesn't come. |

`peak` to `apart` show whoever speaks; `blow`, `hit` and `silence` show the listener as the line ends and into the quiet after it.

- **Used sparingly.** `gap`: not again for so many shots; `most`: so often in one talk. In the chapter seven talks about one shot in five is one.
- **Never hurried**: a move goes at most `moveSpeed` metres a second; a short line gets only part of it. A long speech under a slow creep isn't cut up.
- **Never two nearly equal pictures in a row**: the same face again is shown clearly nearer or further off.
- **A voice** nobody sees can't loom or look small: only techniques with `"voice": true` go with it, and they show whoever hears it.
- **By hand**, if ever wanted: `"shot": "threat"` in a line.
- **Cost**: worked out once as the scene begins (a few ms in the open, usually under 50 ms in rooms and the city), nothing while it plays.

A new one is an entry in the list, no code. `moods`, `answers`, `when` (all of: `last`, `turn` = their mood changed, `again` = the line before was in
one of these moods too, `peak`, `question`, `toyou`) say for what. `shot`, `tight` (below 1: nearer), `push` (share of the way in; below 0: away), `rise` (share of
the distance over the eyes; below 0: under them), `roll` (degrees), `shake` (1: held in the hand), `lead` (room before the face; below 0: behind it), `lens`,
`lensMost`, `fstop`, `stretch` (the lens against the move), `hold`, and for a `listener` `seconds` and `early` say how. `tools/check_defs.py` refuses words it doesn't know.

What they rest on: shot size by strength of feeling, and "intensify" and "start wide" as rules for a machine (Leake and others, *Computational Video Editing for
Dialogue-Driven Scenes*, 2017); cut for feeling first, and turn to the listener before the line is over (Murch, *In the Blink of an Eye*); push in for
a decision or a discovery, pull out for being alone, hand-held for turmoil, a leaning picture for unease, low and high angles for who has the power (common camera guides).

### What is in the way of a shot made by hand

The same test now runs over the shots of ordinary scenes before they play (`mendFilm`). A shot with a clear view stays exactly as written. One
with a wall, a trunk or a stranger in front of it is turned, lifted or brought nearer until the view is clear. The log says which.

### What only the game can show

Tests try it on made maps, in rooms and in the city with the sim's shapes. Look at these in Unreal: real faces and gesture clips, the light on
them, how strong each camera technique feels, walking in and stopping, city models finer than the sim's shapes, seated people. The smoke `scenes`, phase `scenes_talk`, plays `TalkTrial` and writes down whether each
speaker's face could be seen; it only records for now ([record-only-checks.md](../setup/record-only-checks.md)).

## Somebody on the stage who is not a pawn

`actor.parts`: each a mesh, a `pivot` it turns about and a `parent` that carries it. The meshes are modelled where they belong,
so with every pose at 0 they fit together. While the scene plays they stand in for the thing itself, which is one still mesh.

A part with `at` instead of a `pivot` is modelled about its own middle and stands there; `"held": true` hangs it from her right fist, wherever that
is (place `hand` says where she holds it). Model such a thing with the point it is held at in the origin and a cord or wire through it, so nothing
runs through the fingers: `tools/story/longnoon.py`. Her weapon is put away for as long as a loose scene plays.

The thing may be another one afterwards: `use.becomes` names the def that takes its place 90 game seconds after the use (three
seconds at normal speed; the game stands still while the scene runs, so nobody sees it happen). Its still mesh must look like the
scene's last frame, the first one like its first: `tools/story/core_export.py` poses both from the scene's own tracks.

## The core and its housing

`tools/story/core.py` (shapes), `core_export.py` (poses, files, measured shapes), `make.sh` (all of it). Our own model, surfaces from
ambientCG (CC0). `ShipCore` is shut with its arm hanging, `ShipCoreEmpty` open with nothing in it and no light in the eye,
`ShipCoreParts` the seven moving parts. The missing blades in the rack are its missing logs; the grey cable is the one it asks
you to mind.

`tools/story/ordo.py`, `human.py`, `hair.py`, `export.py` and `OrdoHistoria.scene.json` are the gynoid of the first version, finished and not used (sneed
2026-12-24: the Ordo Historia is a text, the ship's mind lives in the core).

## A new scene

People talking: see "Talks" above, it is only writing. For a big moment shot by hand:

1. Copy the file, give it a new `defName`, change `speakers`, `places`, `sounds` and `shots`.
2. Give a thing `"use": { "verb": "...", "scene": "<name>" }`, or call `UFilmSubsystem::PlayNamed` where a place on the map is known.
3. New sounds go in `SoundCues` like any other ([sound.md](sound.md)); the first scene's are made by `tools/make_scene_sounds.py`.
