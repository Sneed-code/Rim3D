# People look at each other

sneed, 2027-01-01: people look at whoever passes unless they are busy, for a second, then go on; stand by them and watch and they watch back and turn
their heads; their faces show what they think of you. Towards the player and each other alike, every race. Cosmetic: no sim state, own random numbers.

## Who is looked at

- **Somebody passes** (`Passer`): 78% of those standing about look, 60% of those walking, 14% of those at work and then only within 2.5 m. Each look is 0.75 to
  1.55 s, half that at work, then not at the same one for 25 s. Eyes first; the head comes along fully within 3 m and hardly past 5 m. A stranger, a foe or
  somebody covered in blood stands out (1.6 times as likely).
- **Somebody stands there and watches** (`Watcher`): within 3.6 m, hardly moving, looking within 20 degrees of them (the player: the camera's direction). Noticed after 0.5
  to 1.5 s, 2.5 times later at work. They look back 3 to 7 s, away 1.6 to 4.5 s, and again; the head follows you round. After 20 to 40 s they have had
  enough and leave you be for 45 s. Look away or go, and it is over at once; they remember it for 6 s. The player is watched back like anybody else.
- **Eyes that meet** (`meetEyes`): after 0.35 to 0.8 s one of the two looks away first, or stays for the talk. Friends nod now and then.
- **Standing about together** (`Company`): short glances at others within 7 m, never longer than a few seconds.
- **Never** while fighting, aiming, sneaking, asleep, limp; never through a wall or to another floor (`lifeSees`, the sim's own line of sight, asked only when a look could begin).

## How the head moves

Small, gentle and never the same twice (sneed, 2027-01-01), for every look that isn't a fright: the eyes go first and do most of it. The head goes 60 to 82% of the way
(to somebody it talks with at least 86%), at most 42 degrees, easing in and out over about a second, each look at its own pace; nobody further round than 88 degrees is followed.
It also tips up or down by 42% of the way, at most 13 degrees, to the eyes of whoever is taller, shorter, sitting or up on a step or a wall; the eyes do the rest. Heights come from
the drawn bodies, so it holds for every race. Threats, bangs and suspects turn it faster and further (55 degrees at most), and so does the player's own camera, a little softer than before.

## What the face says (`LookFeel`)

One feeling at a time, by who the other is and what they look like, strongest first: a gun pointed at them or the other on fire, **afraid**; one of their own hurt, **concern**;
blood all over, **disgust** (somebody hardened a quarter); a foe, afraid or **dislike**; a rival, dislike; the partner, **love**; a friend (opinion over 20), **warm**; a stranger, **curious**;
their own people, a trace of warm. Stared at for more than 6 s (a friend 15, a rival 2.5; sooner within 1.3 m) it turns **uneasy**.
It comes in 0.18 s, a moment after the eyes arrive, holds about 2.5 s, sinks to 40% and is gone in 0.75 s. Who somebody is changes how strongly it shows. A glance shows 60% of it.

Drawn by `PawnFeelCurves` (`PawnExpressions.h`, face shapes by name) over the captured face, which steps back by up to half; pain and anger in a fight lie on top. Animal heads
show it with ears and tail too. `BodyLife::feelsNow(who, feel, amount)` lets a scene set it (`Count`: its own again).

## Every race, also later ones

There is no list of races. Everybody drawn as a person (`ASimPawnActor`) gets the looks and the feelings, and every race is the one shared body, whose face shapes its head, horns
and fur follow ([races.md](races.md)); an animal kin also has its own version of each (`KinFaceUnit`). So a new lineage has them from the start.
Two checks say so if one day it isn't true. `tools/tests/test_feelings_faces.py` fails online when a feeling has no face, a face shape isn't on the shared body, or a lineage or gene draws
its people in a way the check doesn't know (a body of its own, say). Smoke phase `gaze_races` stands up a woman and a man of every lineage in the data and looks at the finished
models (`MissingFeelings`); it only records until it has passed once. Monsters (troll, lich, walking dead) are creatures with bodies of their own, not people, and have none of this.

Numbers: `people` in `data/defs/Rules/BodyLife.json`. Rules: `BodyLifePeople.cpp`. Tests: `LooksBetweenPeopleTests.cpp`. In the game: smoke `gaze`.
