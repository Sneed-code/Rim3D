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
