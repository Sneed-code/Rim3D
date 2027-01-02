# Eyes that look

sneed, 2026-12-23: "do pupils / eyes move when they look at stuff? do regular pawns?" One rule for everybody: people, harpies and every kin.

## How they move

- **Eyes first.** They jump to a thing in 0.02 s plus 2.2 ms a degree, and stay on it while the head comes round. A small look (under about
  9 degrees) is mostly the eyes; the further round, the more the head turns. They reach 30 degrees sideways, 20 up, 21 down, then wait for the head.
- **Never quite still.** In a talk: one eye, the other, the mouth, every 0.35 to 1.3 s, and every few seconds a short look away. With nothing to
  look at they rest on spots ahead; at work, down at the hands; over the sights they hold still.
- **On the enemy** (12-29; before that they only rested where the head pointed, and stopped in a swing). While a weapon is up the head belongs to the
  swing or the sights, and the eyes stay on the one it fights (`meleeTarget`, else `fightTarget`), at the throat (`foeTall`): wind-up, swing, guard, reload. The
  player's own body with nobody to fight looks where it aims. A clip that has the whole body (`off`) stops the body's small movements but not the eyes
  (`eyesFree`): swings, staggers, rolls, jumps.
- **Narrowed** over a gun's sights (`squintAiming`), shut for a blink and then wide when hit (`hitWide`, `hitSeconds`; many wounds at once are one hit).
- **They hold on.** When a clip nods or sways the head, the eyes make up for it (`clipYaw`, `clipPitch`: the drawn head less the life layer).
- **Lids.** The upper lid goes down with the eye (0.52 of a blink, so no white shows over the iris) and opens looking up. Blinks every 2 to 6.5 s, often with a jump over 20
  degrees, 2.6 times rarer over the sights, sometimes two in a row.
- **Pupils.** The light does its part in the material, as before. A fright, bad pain or an enemy they cannot fight opens them wide within half a
  second (a fox's slit goes nearly round), and they come back over some 4 s. The dead stay wide.
- Both eyes turn in a little for something close.

Numbers `data/defs/Rules/BodyLife.json` (`eyes`); rules `colony::BodyLife::moveEyes`, tests `LivelyTests.cpp`. It is cosmetic. What they look
at is the head's choice ([body-life.md](body-life.md); at each other: [looks-between-people.md](looks-between-people.md)).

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

## Eyes that sit right (any race)

- `python3 tools/makehuman/mh_eyes.py <MakeHuman data> [race]` looks at every face from the front and says how far each iris is from the middle
  of its lid opening: more than 1 mm and the face reads as cross-eyed or wall-eyed (exit code 1). **Run it on every new or changed head.**
- `mh_eyes.seated(human, points)` is the cure: it lays the edge of both lids round the ball with a plain person's gap, puts the ball in the
  middle and lets the skin round it follow. Only depth and the ball move, so the eye keeps its shape from the front.
- What was wrong with the orcs: the lids' inner corners stood 13 to 17 mm in front of the ball (a plain woman: 3.5), so its nose side lay in a
  dark hole, and the iris sat 0.9 to 2.2 mm too near the nose. Now within 0.1 mm on all nine.
- MakeHuman's own man has the iris 1.5 to 2.7 mm towards the nose and about 2.4 mm high. For humans the shape `EyesSet` puts it right
  (`mh_eyes.py <data> set`, below). The other male races still have it: they follow once sneed accepts the human.

## The lifelike eye

sneed, 2026-12-29: "why cant we get real-looking eyes", "are you just painting the eyes". The old eye was a flat picture under an ordinary shine: clean
white, no depth, no shade from the lids. Humans wear the new one while "Lifelike people" is ticked; `Pawns.LifelikeClose 0` puts the old one back on
the same face, to compare. The "MetaHuman eyes" box still wins where it is ticked.

- **Material** `M_MH_EyeLife` (`EyeLifeCommandlet.cpp`, shader text `EyeLife.h`, art step `eye-life`): Unreal's own eye shading; the view ray is bent
  by the cornea and meets the iris behind it; fibres with relief, a warm zone, a dark soft rim; off-white whites, pinker to the corners, with
  veins; shade from the lids. It turns as the old eye does (`EyeTurn.h`).
- **Pictures** `assets/eye_life/` are drawn by `eye_sheet.py` (iris unrolled, white) and `lash_cards.py picture`. Kept in Git: the PC's Python lacks
  what draws them.
- **Every species by numbers**, the same names as the old eye's: `IrisSize`, `IrisColour`, `EyeWhite`, `LimbusDark`, `IrisMuted` (0 vivid), `IrisWarm`,
  `EyeDepth`, `EyeBulge`; with `KinEye` 1 also `KinPupil` (half height, half width by day and by night: slit, upright, lying or round),
  `KinEyeLean`, `KinEyesInner`. Only humans use it so far.
- **Lids** `EyesSet` (`mh_eyes.py`: `folded`, numbers `LIDS` per sex): a crease above the lid, the skin over it hanging a little, the upper lid over the top
  of the iris, the lower one lowest at its outer third. Blinks were measured on both bodies: they close as before. The same shape carries `FORM`: a little of MakeHuman's
  own groove over the lip, lip edges, cheekbones, jaw and a slimmer bridge, so a face reads as bone under skin. Too much groove on a man is a slit (.28, not .55).
- **MakeHuman's left eyeball is faulty** (two faces with turned texture places, a dark speck in any eye material): `mh_eye_uv.py` copies the right eye's places on every export.
- **Shut means shut:** lids drive to 1.1 on MetaHuman's shapes (`mhGain`), the ball gives way 0.9 mm in `eyeBlink*.target`. A new race or eye size: nothing may show at 1.1 (`mh_eyes.shows`).
- **Lashes** `assets/eye_lashes/` (`lash_cards.py`): three bands of single hairs hung on the lids' edge, slot `eyelash_life`, material `M_MH_LashLife`; `LashLong`
  .72 on men. The old lashes hide while they show.
- **Without Unreal:** `eye_preview.py` runs the shader text itself (slangpy on Vulkan), `face_preview.py` draws a whole face in Blender with the game's shapes,
  sheets and hair. The light and the skin's glow there are Blender's: judge in the game.
- **In the game:** `newgame` smoke, phases `newgame_close_<woman|man>_<front|turned|eyes>_<old|new>`; with `-EyesFilm` also
  `newgame_close_<woman|man>_film`: 90 pictures (15 a second) of the eyes going round, blinking, narrowing and hit.

## Eye pieces

One small mesh for everybody, `assets/eye_pieces/` (written by `tools/makehuman/eye_pieces.py`), in `creator.json`'s "clothes": the wet line on the
lower lid, a soft shadow under the upper lid, the pink corner by the nose, and a pink lining behind both corners.

- Every point hangs on the lids' own edge, so it fits any head, race and uneven face and closes with the blink. On the nine shut orc heads
  nothing stands more than 0.3 mm in front of the lids (`tools/races/orc/express.py check`).
- Material `M_MH_EyePieces` (`MakeHumanArtCommandlet.cpp`), one see-through section more per person. Its numbers are `look()`'s in
  `eye_pieces.py`: change both (`test_races.py` compares the colours).
- "eyelash" is in the name on purpose: blood, gore, fur and animal heads already treat lashes right.
- Previews: `eye_pieces.on(points, plain)` lays them on any body; `extras.py` and `render.py` in `tools/races/orc` draw them and a two-shell eye.

## Eye colours

Random people have a colour of their own by where they are from (`CreatorEthnicities`, six colours). Each has their own shade of it: lighter or darker,
warmer or cooler, clearer or greyer (`CreatorIrisShade`, from their skin and hair, so nobody else changes), and with MetaHuman's eyes a ring of their own. A picked colour stays exact. A person without one keeps the base's: green for the woman, brown for the man, in the
lifelike eye too. Smoke `newgame`, phases `newgame_eyecolour_*`: fails when 200 random people have fewer than 60 shades or no blue, brown or green, or when a picked colour does not reach the eye drawn: lifelike, the one
before it or MetaHuman's, near and far.

**Grey or white irises from the side** (seen in Unreal 2026-12-31): `r.SSS.Checkerboard 0` did it, for every eye with a scattering white. It stays 1; the
`newgame_eyecolour_*` phases fail on anything else. **The white** follows the skin: darker and warmer on deep skin, where one fixed white glows.
