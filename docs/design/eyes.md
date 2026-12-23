# Eyes that look

sneed, 2026-12-23: "do pupils / eyes move when they look at stuff? do regular pawns?" One rule for everybody: people, harpies and every kin.

## How they move

- **Eyes first.** They jump to a thing in 0.02 s plus 2.2 ms a degree, and stay on it while the head comes round. A small look (under about
  9 degrees) is mostly the eyes; the further round, the more the head turns. They reach 30 degrees sideways, 20 up, 26 down, then wait for the head.
- **Never quite still.** In a talk: one eye, the other, the mouth, every 0.35 to 1.3 s, and every few seconds a short look away. With nothing to
  look at they rest on spots ahead; at work, down at the hands; over the sights they hold still.
- **They hold on.** When a clip nods or sways the head, the eyes make up for it (`clipYaw`, `clipPitch`: the drawn head less the life layer).
- **Lids.** The upper lid goes down with the eye (0.36 of a blink) and opens looking up. Blinks every 2 to 6.5 s, often with a jump over 20
  degrees, 2.6 times rarer over the sights, sometimes two in a row.
- **Pupils.** The light does its part in the material, as before. A fright, bad pain or an enemy they cannot fight opens them wide within half a
  second (a fox's slit goes nearly round), and they come back over some 4 s. The dead stay wide.
- Both eyes turn in a little for something close.

Numbers `data/defs/Rules/BodyLife.json` (`eyes`); rules `colony::BodyLife::moveEyes`, tests `LivelyTests.cpp`. It is cosmetic. What they look
at is the head's choice ([body-life.md](body-life.md)).

## How it is drawn

- **The eyeball never moves.** The bodies' own look shapes push it up to 6 mm through the lids, so the game no longer drives them. MakeHuman's
  clear shell round the ball is drawn in to the ball's size and is the eye one sees; each spot of it works out which spot of the turned eye is
  there. Nothing can come through a lid at any angle, on any head, that did not at rest. `Rim3DEditor/EyeTurn.h` and
  `tools/makehuman/eye_turn.py` hold the maths and the measured tables: change both.
- The eye material (`M_MH_Eye`) reads it from its `Gaze` parameter: yaw to the right, pitch up, each eye's turn in (radians), fear (0 to 1).
  How a kin's eye LOOKS is still `MhKinEyeCode` ([kin.md](kin.md)).
- "MetaHuman eyes" (tick box, off): the picture turns on the ball itself and the hollow for the iris fills as it turns; shading there is
  approximate.
- `FPawnEyes` (PawnEyes.h) takes the look curves out of any face (capture, expressions) and turns the eyes. Captured faces looked at something
  in the studio: near the camera the rule's own eyes and blinks replace theirs; heavy lids (up to 0.25) stay.
- **Cost:** only faces that are live (15 m, `Pawns.LiveFaceMetres`); further off the eyes look ahead. No bone or shape is added.

Film without Unreal: `tools/makehuman/eye_film_dump.cpp` prints the rule's numbers per frame, `eye_film.py` draws them (workshop scripts, paths
of the cloud machine).
