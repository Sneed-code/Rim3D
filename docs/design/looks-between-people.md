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

## What the face says (`LookFeel`)

One feeling at a time, by who the other is and what they look like, strongest first: a gun pointed at them or the other on fire, **afraid**; one of their own hurt, **concern**;
blood all over, **disgust** (somebody hardened a quarter); a foe, afraid or **dislike**; a rival, dislike; the partner, **love**; a friend (opinion over 20), **warm**; a stranger, **curious**;
their own people, a trace of warm. Stared at for more than 6 s (a friend 15, a rival 2.5; sooner within 1.3 m) it turns **uneasy**.
It comes in 0.18 s, a moment after the eyes arrive, holds about 2.5 s, sinks to 40% and is gone in 0.75 s. Who somebody is changes how strongly it shows. A glance shows 60% of it.

Drawn by `PawnFeelCurves` (`PawnExpressions.h`, face shapes by name) over the captured face, which steps back by up to half; pain and anger in a fight lie on top. Animal heads
show it with ears and tail too. `BodyLife::feelsNow(who, feel, amount)` lets a scene set it (`Count`: its own again).

Numbers: `people` in `data/defs/Rules/BodyLife.json`. Rules: `BodyLifePeople.cpp`. Tests: `LooksBetweenPeopleTests.cpp`. In the game: smoke `gaze`.
