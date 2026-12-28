# First person

sneed, 2026-12-27: "3rd person gun holding was fine, but when we go first person it used the same", so guns get "a new
position for first person, independent of 3rd", with their own aim, reload and recoil. **Caps Lock** switches between third
and first person, with any weapon in hand. Third person is untouched.

## How it works

- **The gun first, then the hands.** `colony::fp::step` (`FirstPersonView.h`, plain C++, tested in the cloud) places the gun
  before the eye, then closes both arms on it. The body, its clothes, wounds, legs and shadow are the player's own; only the
  head is not drawn (its shadow is).
- **One hold per gun**, `data/defs/FirstPerson/Gun_X.json`. A gun without one takes its reload family's (`FP_RifleMag`, ...), so
  a new gun works at once. These files are MADE by `tools/first_person/make.py` from `tools/first_person/holds/*.json`: it
  closes the fingers on the gun's real model. Never edit the made files.
- **On top of the hold**, by rule for every gun: it trails the look (by `weight`), steps, breath, strafing, sprint, landing,
  drawing and putting away, the kick, and walls (it comes back, then its muzzle goes up, so it is never inside one).

## In the game (`game/Source/Rim3D`)

- `ProtagonistPawn.cpp`: the switch, the camera at the eyes (over the body's animated neck, smoothed, kept out of walls), the
  field of view (`FirstPerson.Fov`, 85 degrees) and movement (`FirstPerson.Motion`), both in Settings. It goes to third person
  by itself while the body is down, asleep, riding, swimming, flying (wings or the flight spell), gliding, hanging, carried or in a finisher, and comes back.
- `WeaponDrawFirstPerson.cpp`: feeds the rule and keeps the gun on the camera. Shots still leave as the sim says; the flash
  and the tracer start at the drawn muzzle.
- `FMakeHumanViewNode` (`MakeHumanAnimInstance`): bends the back and puts arms and fingers where the rule has them, after every
  other arm rule. What throws, casts or swings plays the body's own animation meanwhile (`FFirstPersonArms::Alpha`).
- Aimed, the view narrows to 52 degrees across (the player's aim setting times 0.87) and a sight may come as near as 13 cm: the
  body's shoulders go back to give the arms room, which nobody sees. Along sights the crosshair is not drawn. A scope shows its own picture, as in third person.
- Smoke test `firstperson`.

## Frames

x ahead, y right, z up, cm; turns are [pitch up, yaw right, roll right] in degrees. *View*: from the eye. *Gun*: from the
gun's grip (`assets/guns.json`: +x to the muzzle).

## A hold (`tools/first_person/holds/*.json`)

`like` starts from another entry; what is written here replaces it field by field. `families`: reload families that get this
gun's hold when they have no own. `without`: points of the parent this gun does not have.

| field | what |
|---|---|
| `hip.at`, `hip.turn` | the gun's grip in the view, and its turn |
| `aim.eyeBack` | aimed: how far the eye is behind the gun's `sight` point (cm). `aim.sights: false`: nothing to look along: it moves by `aim.at`, `aim.turn` from the hip instead |
| `aim.zoom` | how much of the usual narrowing of the view aiming brings, 0 to 1 (1 when left out; a bow 0.2, so the view stays wide) |
| `aim.dot`, `aim.scopeFov` | the lit dot in a red dot sight's glass, `[r, g, b]` 0 to 1, drawn over the exact point of aim; a magnified scope's view in degrees across, for a gun whose `scope` in `assets/guns.json` doesn't already give one (first person only) |
| `sprint.at`, `sprint.turn` | added while sprinting |
| `weight` | 1 a rifle, 0.5 a pistol, 2 a minigun: how far and how slowly it trails |
| `recoil` | `rise` degrees, `back` cm, `aside` degrees for a full kick, `shake` (held fire), `aimed` (share left when aimed) |
| `main`, `off` | the holding hand (from the grip), the other (from `offHand`): `at` the palm's middle, `fingers` where they point, `palm` where the palm looks, `shape` the start for the fingers (`hands`), `swing` degrees the elbow goes out |
| `points.G_x` | the same for every point the reload's off hand goes to (`assets/gun_reloads.json`); `G_BoltHandle` is the right hand's when the step says "grip" |
| `pouch` | where the off hand gets the next magazine, in the VIEW; below the picture |
| `foreEnd` (off) | true: the front hand is placed by the grip rule (below); `[from, to]`: only between these x (a pump's sliding part) |
| `bar`, `point` | `[axis]`: the hand makes a fist round a handle that runs along this axis through `point` (a carry handle, a rotary gun's grips); the axis' sign says which way the thumb's end of the fist looks |
| `sides`, `along` | only with `bar`: from which angles round the handle the palm may come (degrees, default `[0, 90]`), and how many cm along the handle the fist is moved |
| `high` (main), `pair` (off) | true: the two-handed pistol grip (below) |
| `ahead` | only with `foreEnd`: cm the hand's heel stays ahead of the magazine (0.4) |
| `slide` | false: the trigger hand stays where `at` says instead of being moved along its grip to the trigger |
| `close`, `reach`, `press`, `lay`, `fit` | how the fingers close: how far where they find nothing (0 to 1), a point the index finger goes to, a point the thumb goes to, `lay` false: the palm stays exactly at `at`, `fit` false: the shape as it is |
| `reload.tactical/empty/cycle` | the gun's own movement in a reload: rows of 7 numbers: step (2.5 = half way through the third step, counted from 0), x y z, pitch yaw roll, added to the hip. Smooth between rows. First and last row all zero |
| `steps`, `marks` | only for a gun with no moving parts: its reload's `hands` and `seconds`, and the points they go to |
| `draw` | a bow: how far the string goes back, cm; the left hand (`main`) holds the bow, the right (`off`) the string. A bow lies in the gun frame with its arrow along +x (its mesh has it up z); `off` counts from where the string holds the arrow. Its `steps` fetch the next arrow |

## The grip rule: any gun, any hand (sneed 2026-12-27)

"A rule so it always grips it right even when hand size varies." `fit.py`, run by `make.py` for every spot of every gun:

1. **Where.** The front hand's place is found on the gun's own shape: going back from the fore-end's middle until the magazine, its
   housing or the trigger guard hangs down. The hand's heel goes just ahead of that, so a broader hand's middle lies further ahead.
2. **How it is turned** (sneed 2026-12-28: snug, no gaps, the hand in line with the forearm). Many ways to lay the palm under and against
   the near side are tried. The best has the most flesh on the gun, most of all the web between thumb and palm that the player looks at,
   the fingers side by side round the far side, no finger loose or sunk in, the forearm clear of the gun, and a wrist that hardly bends at
   the hip and little when aimed (`strain`, asked of the game's own arm rule). The hand may slide a little ahead for a better grip.
3. **Closed until it touches.** Palm down on the surface, then each finger joint until its flesh meets the gun. Slots are filled in first
   (no finger falls through a rail) and fins still count. The thumb lies along the near side, pointing ahead.
4. **The trigger hand** slides up or down its grip until the index finger's pad is on the trigger and the others are under the guard.
   **Pistols** (`main.high`, `off.pair`): the first hand as high as the gun lets it, the back of the grip in the web of the thumb; the
   second hand is closed on the gun AND the first hand's own flesh (`Flesh`): palm on the grip's free side, fingers over the other
   hand's fingers, index finger up under the guard, both thumbs ahead along the frame, the second hand's web
   below the first one's (`UNDER`) and no hole between them. Every handgun is held like the revolver (sneed 2026-12-28: "both are pistols, why
   do they look different"); the revolver keeps its own spot (`on`, `beside`). Done anew for every size of hand.
5. **Five sizes of hand**, 0.78 to 1.35 of the 1.80 m man's (today's people: 0.79 to 1.05). The game measures the body's own hand
   (`handSize`) and takes the shape between the two sizes next to it (`shapeFor`). Rows in the def: `shapes.X.sizes`.
6. **Aimed, the supporting shoulder comes from further out and below** and the wrists may bend a little past what is comfortable: a hand
   that lets go of the gun shows, a shoulder nobody sees doesn't.

## Bows (sneed 2026-12-28: like Hanzo in Overwatch)

The bow lies nearly flat across the lower right (`hip.turn` rolls it about 78 degrees), the bow arm comes from the lower left, the arrow
points from the bottom middle up to the crosshair. The middle and the top of the view stay empty, held, drawn and nocking, and drawing
hardly narrows the view (`aim.zoom` 0.2), so the player sees who comes.

**The arm lies over the string and never touches it** (sneed 2026-12-28): the string side is tipped down about 16 degrees (`hip.turn`, first number),
and running or taking the next arrow never tips it up. `check.py --deep` measures the room between arm and string held, walking, running, drawing,
at the release and with the next arrow, on seven bodies from a small woman to a giant (`string`); below 0.3 cm is a fault.

## Tools (cloud)

- `python3 tools/first_person/make.py Gun_X` makes the def (about 15 s): the grip rule.
- `python3 tools/first_person/look.py Gun_X hip aim --hand off` shows a hand close up from four sides (`main` the other one).
- `python3 tools/first_person/film.py Gun_X out.mp4` films a gun: walk, aim, fire, both reloads.
- `python3 tools/first_person/look.py Gun_X hip aim tactical --side --out x.jpg` draws what the player sees (and from the side).
- `python3 tools/first_person/check.py Gun_X --deep` measures reach, wrists, clipping, speed, sights, and for five sizes of hand how far
  every finger is off the gun or inside it (`--tell`: the numbers). It must say `ok`.
