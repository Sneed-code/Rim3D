# Making a monster by rule

Tools in `tools/monsters`, first used for the Porch Light, the Cradle and the Undertow (sneed 2026-12-25: "can you make 3 more sounds etc everything
involved?"). What they do in the game: [monsters.md](monsters.md) "The other three". Bones, flesh and skin come from maths; no picture or
model of a living thing goes in, and no AI-made one.

1. **Shape**: `porch_light.py`, `cradle.py`, `undertow.py` on `sculpt.py` (bones as swept tubes, muscle, folds, hands, nails, one closed skin) and
   `look.py` (its skin, wet, dirty and worn where there is a cause). `clay.py` and `show.py` draw it; `show.py` with a person beside it, where one would meet it.
2. **Body**: `body.py` takes the triangles down, lays out and bakes the pictures, binds the skin to the bones.
   What is hard and small (a nail, moss, a shell) goes with the very spot of skin it sits on, never with a bone of its own choosing, or it floats off as the skin bends.
3. **Movement**: `rigs.json` has a monster's bones, feet, gait and carriage; `rig.py` runs them with the game's foot rule (`LegGait`, `LegPlant`);
   `acts.py` has one function per act, of time alone. `moves.py` writes all clips at 60 pictures a second and fails if, in any frame, a foot slides, a hand sinks
   into the ground, a joint jumps, a leg is short of its foot, a nail or tooth leaves its skin, or two parts go into one another. Walk and run are one round of the rule itself.
   Raised arms make way for whatever comes past them (`yields`, `give_way`): leaned from the root and smoothed in time, never pushed frame by frame, which jumps.
4. **Pack**: `pack.py` writes the GLB (`tools/party_line/glb.py`) and, with `--art`, everything the game must know: the entry in
   `assets/animal_art.json`, hitboxes from the skeleton, the `grab` track, which sound at which moment of which clip, and a step sound where each foot lands.
5. **Sound**: `tools/sounds/monsters.py` ([voices.md](voices.md) "The other three monsters").
6. **Film**: `film.py`, with those sounds at those moments. Its `plan` sends the body over the ground, setting off, stopping and turning, which the clips alone never do:
   legs that tangle there want `roomShare`, feet that slide in the first blow after a stop want a smaller `restShare`.
   `film_hard.py` is the same for the hard ones, which on walls follow the sim's own way (`film_walls.cpp`).

`sheet.py` draws any frames of a clip side by side in plain clay. Look at it after every change: the checks don't see an ugly pose.

Model space faces -y; the movements face +x. The sim wants ahead, left, up, which is the movements' x, y, z.

## Dead

It falls limp by the rule for loose things ([monsters.md](monsters.md) "Dying"). `carry.limp` in `rigs.json` is a list of [part of a bone's name, kind of
joint]: a word of `joints` in `LooseRules.json` (`upperarm`, `elbow`, `hand`, `arm` for a limb that bends every way), or `helper` for what never bends (ribs, a
trunk). The first that fits counts. `limp.py <film_sim> <work> <out.jpg> <model.glb>:<kg>[:wood]` drops it standing, running and lying, with the game's own
code: it fails if the body stays up, never lies still or sinks in, and draws one grey sheet. A second or two a monster, no scene and no Blender. A limb that
stands up in the end wants a freer joint.

## Out of a rift

Any monster can climb out of a void rift: one line of data and a check that takes seconds, [void-rift.md](void-rift.md) "Climbing out".
Joints of note: `slack` (a spider's leg folds up under it, or it stands on its legs dead), `drape` (worn cloth: [loose-things.md](loose-things.md) "Cloth on the dead").
`carry.melts`: it never falls limp, its own `Death` clip runs it out flat (the slimes).

## Things learnt on the den ([dungeon-monsters.md](dungeon-monsters.md))

- Feelers, tails and tips: never thinner than 1.4 grid steps, or they break off and float; six side by side are made fanned out (`fan` in `rigs.json` folds them again), or neighbours grow together. Colour each by its own bone in a posed picture: broken, fused and cut ends show at once.
- **A robe is a sheet, not strings.** `swing.py` keeps legs (`off`, with `room` metres to spare) out of the cloth *between* its chains too, for every garment whose bones are named `Cloth<Piece><chain>_<link>`; chains that close into a ring push a leg back inside. `moves.py` says "through its robe" when one is out by over 12 mm. Clips made before 2026-12-27 13:30 need `moves.py` run again: the walk had the shin 7 cm out and no check saw it.
- Every finger and toe ends above the ground as the body is made. `body.py` presses what is lower flat on the ground (`stood`), and nails are gone.
- An eye's lid needs flesh behind both corners. Look at the clay from 35 cm, from ahead and from 35 degrees, before any baking (`clay.py ... x,y,z,0.35,0 x,y,z,0.35,35`).
- Small hard things beside a big one keep their shape (`body.py` leaves each kind 7000 triangles).
- Coats are baked one at a time: with them `body.py` takes up to 8.6 GB.
- `film_den.py look` shows any body from any side in half a minute; `dribble.py` finds where a mouth without lips drools from. Threads on feelers look like bones: leave them dry.

## A glow

White on a `_Glow` picture shines 4 times (`look.GLOW`, `KHR_materials_emissive_strength`). `lamp` in the art entry ({bone, colour, candela, reachM}) hangs a real
light on that bone, and `ASimAnimalActor::DrawLamp` turns both out while it strikes or holds somebody, and for good when it dies. While it roars both sink to an eighth, or the light drowns the open mouth round it.

## Hard ones

The Clatter and the Widow Fig: `pieces.py` builds a body from pieces that never bend, `made_of.py` is its glazes and bark, `acts_hard.py` its movements, `show_hard.py` its
pictures. Differences: each piece hangs on one bone, whole (`body.py` does this by itself when a shape has no flesh); movement has the stuff in it, so china ticks from hold to hold, wood comes
round late.

## Stone ones

Golems, the gargoyle, the walking tree and the elementals ([golems.md](golems.md)): two legs or none, three looks each, a look being a shape and a paint of its own (`LOOK=basalt`). Baked one folder per look, then
`pack.py <Who> <folder of the first look> <out.glb> --art`, and `pack.py <Who> <folder of a look, with the first one's Moves.npz> <out.glb> --coat basalt`. Their bumps go in as JPEG, or 27 models weigh 2 GB.

Before `moves.py`, `ankles.py <Who> <folder>` once: what sticks out low on a shin (an icicle, a root) goes with the foot, nothing sits under the ground, no face lies on another, skin that grew together where two limbs
only touch is cut and closed, and a leaf hangs on one bough. Then `unbaked.py <folder>`: a black patch where the bake found nothing gets
the paint from right beside it (`--look` only counts; more than 1% means the bake's distance is too short).

## A quick look

`quick.py turn <Who> <folder> <out.jpg> [clip:seconds ...]` and `quick.py film <Who> <folder> <out folder>` draw a baked monster with its own pictures, on the processor, about a second a frame: the
movements the game will play, the coming apart (`BodyShards.h`) or the limp fall (`limp.py`) and the live fire. It is not the game's picture: its light is simpler. `g++ -O3 -std=c++20 -fopenmp quick.cpp` first.

## Floating ones

The [Onlooker](onlooker.md) has no legs. In `rigs.json` that is `"round"` (seconds a walking and a running round last), `"middle"` (what it turns about) and `"hover"` (how high it hangs); `rig.runner(rig)` gives
the runner that fits, and `acts_float.py` has its movements.

- Movements are laid over one another by slow waves whose lengths divide the clip's, so a 12 s idle closes without a seam and no two eyes move together.
- Eyes jump and hold still. Smooth eye movement looks asleep.
- Its fall is `Act.falls` and `Act.limp`: it lands on whatever is lowest, and slack parts hang until the ground or the body holds them.
- Several sizes and hides of one body: `SIZES` and `COATS` in `pack.py`, `body.py --coats`. A hide costs one picture of colour per sheet, a minute or two.
- `finish.py` goes over the sheets once: a light tooth lies further from the sculpted one than the bake looks, which leaves black slots; the iris gets its dark rim, the lid its shade. Look at the teeth from 2 m.
- Lids: skin held half by the lid and half by the head draws in when the lid turns, straight into the eye. Lift the lid as it turns, and run `lids.py`; `moves.py` doesn't look at eyes.
- An eyeball hangs on its own bone (`..._Eye`), not on the skin round it, or it never turns.
- A new monster's models go in `assets/codex_art.json` as `creature`, or the PC never gets them.
- A raised lip painted wet and red reads as lipstick. Keep the red behind the teeth and the lip the colour of the hide.

## A wet mouth

Never model spittle, and look whether the tongue moves: a sheet thinner than its bones are thick gets bound to the jaw round it. After `finish.py`:
`slobber.py <who> <shape folder> <finished folder>` takes modelled spit out, gives the tongue to its own bones, puts four bones in the lips and finds the places drool hangs from
(`Drool.json`, which `pack.py` puts in the art table; [drool.md](drool.md)). Use `mouth()` in every movement, resting ones first. Then `bites.py` must find no tongue, lip or
tooth inside another tooth: `moves.py` doesn't look into mouths.

## From real anatomy

`fetch_anatomy.py <folder>` gets a person's bones and muscles (BodyParts3D, CC BY 4.0; the credit is in `assets/manifest.json`). `anatomy.py` carries them to another body's joints and thickness under `sculpt.py`'s fat and
folds (the troll); `undead.py` uses the bones themselves, each a stiff piece on a rig with the troll's names (the lich and the dead, [undead.md](undead.md)).

## Before you believe a body

- Run every clip again after the last `body.py`: a changed shape moves the joints, and old clips then pull the parts from one another. `moves.py` says `stretched` when an arm gets longer than it is made.
- `torn.py` after `body.py` and the moves (then `apart.py`): a sleeve grown onto the robe beside it stretches into strips when the arm goes up; it finds them in every move, cuts them and closes the edges.
- `apart.py` after `body.py`: rags of a hem that ended up in one plane.
- Cloth: run `moves.py` and read `through its robe` and `fastest`: a `Cloth` bone at 16 m/s in Idle is trembling. `"seams": true` in a swing rule ties the panels of a narrow robe together; a wide open cloak trembles with it. `"wave": 0.9`: the air itself goes to and fro along it (m/s), for what floats.
- **Look at it moving**, not at stills: `look_moves.py <who> <folder> <out.mp4 or out.jpg>` draws every clip in minutes, one run into the next (`quick.cpp` built once). Loose cloth thrown up in a roar, a flap split in two at a run
  and a wraith stiff as a plank all passed the checks and showed at once there (12-28).
- **A recording for the body, its own act for the hands**: `"keeps": ["ArmL", "ArmR"]` in a `moves` entry. Hands on a weapon, and any gesture that long arms turn into another one: a person's fists on the chest are a troll's fists on its ears.
- Look at one frame of every blow with the real sheets on. A white body means a glow sheet with something in it that has no light.
- `carry.limp`: arms are `upperarm`, `elbow`, `hand`; legs `thigh`, `knee`, `foot`. A leg that is an arm to the rule lets a heavy body squat for ever.
- The painting is the slow part: 20 to 40 minutes for each body with 4K sheets, and nothing else heavy beside it.

## Recorded movement

`recorded.py` gives any monster on two legs the whole body of a recorded person: weight, hips, shoulders, arms and every step. It is asked for in `rigs.json`,
`"moves": {"Walk": {"from": "Heavyset_FW", "slow": 1.08}, "Attack": {"from": "cmu 56_08", "at": [5.9, 7.1], "hit": 6.5, "land": 0.62, "long": 1.6, "bow": 16}}`;
its head says what every key does. What is not named there stays as `acts_*.py` has it, so a body can take one clip after another.

- What is carried over is how far a person moves from how they stand at ease, on top of how the monster stands. A person's own way of holding their arms is
  kept only by a share (`posture`), or every monster gets the strong man's fists.
- Takes: 100STYLE (a hundred ways to walk and run, CC BY 4.0) and CMU (sport, fights, animals; free). Both come from the internet once and are kept in `~/work/recorded`.
- Choose by weight, then by look: `Heavyset`, `BigSteps` for golems, `Crouched` for what stalks, `Zombie`, `Drunk`, `Old` for what is broken.
- Feet that carry are locked to the ground and the hips sink as far as the legs need. "slid" of under 30 mm in one frame of a landing is no slide.
- `"yields": ["Arm"]` lets arms lean away from its own chest: always set it with recorded blows, the person was thinner.
- Wings and tails come after the body by themselves (`flight.Trailing`).

## Flight

`flight.py`: whatever is heavy and flies on two wings. Only the shoulder is driven. The air bends the outer wing and each finger later than the one before, the
wing shuts by half on its way up, the body is thrown up by the stroke and drops between two, and head, legs, arms and tail hang from that on springs.
`Strokes(((seconds, degrees), ...))` is a round of strokes, no two alike and one held; `Once` is for a take-off, a dive, a landing.

- Feet in the air hang from the ankles, toes curled, each differently (`hanging`), as the harpy's do. sneed 2026-12-28: "think about their feet they're relaxed in the air like the harpy".
- `TakeOff`: down onto its legs with the wings going up, heels first, middle toes last. `Land`: leans back into the brake, claws touch first with the heel up, the toes lie
  down one after another, then the heel, the knees give, and the wings shut last. `acts_wing.py` has both; `TOUCH` is when it touches.
- A clip in the air needs four seconds of running in (`moves.act`), or it sinks at the start of every round.

## Falling apart quietly

Lumps cut from one body are born inside one another. Three rules in `Loose.cpp` keep that from becoming a shiver: what is worked out in full stays so
(two lumps that swap between the full and the plain way sink into each other and are thrown apart, for ever), what overlaps eases apart at half a metre a
second, and what only shuffles about in a heap tires within a second. Test: `LooseTests` "a body that falls to lumps".

## No two alike

Every monster is drawn a little differently from the next of its kind, out of its own id, so nothing of it is saved and the same one always looks the same (`ASimAnimalActor::SetVary`, `AnimalActorVary.cpp`). All of it is `"vary"` on its row under `defs` in `assets/animal_art.json`, written by the `VARY` table in `pack.py`:

- `size`: least and most. `build`: parts by the beginning of their bones' names; all that hangs on a part grows with it. `ArmL` and `ArmR` apart make a golem lopsided; a `*` (`Bough*`) gives each its own number. Never legs: its feet would leave the ground.
- `tint`: its colour lies somewhere between two of these. Make them far apart (0.5 to 1.5): close ones can't be told apart at ten metres. `glow`: how bright its fire is (needs a `lamp`).
- `marks`: its share of each of four kinds of marks on its model's sheet (`marks.py`). What each kind looks like is `"marks"` on the model's row (`MARKS` in `pack.py`): colour and cover, how deep, how rough. The sheet goes to `assets/raw/marks/T_<model>_Marks.png` on the PC, the art step `monster-marks` makes the textures and `M_BodyMarks`, which is laid over the body as an overlay within 45 m. Without the sheet it only goes without marks.
- Only one sheet takes marks, the skin; or the hard one, for what is mostly box or robe (`HARD_MARKS` in `pack.py`, `marks.py --slot 1`). `glb.py` puts the other sheets' UVs one to the left.
- What is dark or wears cloth hardly shows a tint. Give it another colour of paint or cloth instead: a row in `recoat.py` turns one colour of its sheet into another in seconds, wear and trim kept, and `COATS` in `pack.py` names it.
- A see-through skin (`jelly`) takes `tint` too. A lump can bulge differently by building its upper `Net` bones, never the low ones: it would sink into the floor.
- Look at a row of them in under a minute: `quick.py crowd <who> <folder> <out.jpg> Idle:0.5 5`.

## Weight

An act is a row of poses. A body that goes from one to the next and stops dead at each looks like a machine, so everything made up by hand goes through `tools/monsters/weight.py` when `moves.py` works it out, for any creature with a `"weight"` block in `rigs.json`:

- **Late, past it, settled.** Springs lead every part to its pose; what sits further out comes later (`late`, seconds a joint). A big body gets a lower `hz` (5 for a spider, about 2 for a slime), loose parts their own under `of` (bellies, tongues, feelers). The strike still lands when it did.
- **Borne by its feet.** The body sinks between steps (`sink`), tips to the side with no foot under it and leans over the ones that carry (`roll`, `pitch`; `calm` for less of it at a run).
- Afterwards nothing may go through the floor, and hips come down where a leg is too short: `moves.py` does both.
- Two-legged ones walk, run and stand as recorded people do ("Recorded movement"). `over()` in an acts file then lays on top what no person has: feelers, long hands, a cloak's billow.
- A robe is pushed clear of the legs in every frame (`swing.py`), and a single frame where a shin still shows is mended from its neighbours (`moves.py` `mended`).
- A closed robe hides the thighs, so `body.py` leaves them out, and a dead one that kicks its legs out shows a loose shin: run `thighs.py <folder>` last, after `body.py` (0.75 behind it for a body whose knee then shows through the robe in its run).

## Recorded steps, take-off and landing in the game

`pack.py` writes into the rig's `carry`: `"steps": "own"` when the walk was recorded (LegPlant then keeps the clip's own steps and only lays them on the ground), `leaves` and `touches` for one with `TakeOff` and `Land`. The game starts `TakeOff` with the sim's crouch, so the feet leave when the body does, and works `Land` out from how high it is and how fast it comes down, so the touch is on the ground; the knees give and the wings fold after that as a clip of their own.
