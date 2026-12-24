# No clipping: one rule for every body

sneed, 2026-12-23: "i hate seeing clipping. we should have rules to avoid bespoking everything a hundred times." So nothing is fixed clip by
clip. Every body is measured by the same rule, and one solver keeps its limbs out of itself and out of whoever it is with.

It is cosmetic: Unreal draws it, the sim never sees it. RimWorld has nothing like it, so all numbers are ours (`unclip::Tuning`).

## The three parts

1. **Measured shapes** (`unclip::measure`). Every bone that carries skin gets rounded tubes fitted to that skin, with the sliders applied: a
   heavy man's belly is thick because his skin is there. A bone its tubes fit badly (a barrel, a skull) is halved until they do. Nothing is
   typed in, so a new animal, mech or suit works the day its model arrives. Skin off the tubes, median and nine tenths: horse 0.7 and 2.6 cm;
   mechs and robots 0.1 to 0.9 and 1.7 to 7 cm; T-rex 1.6 and 9 cm.
2. **The solver** (`unclip::Solver`), after every other move of arms, legs and head. It pushes each limb out of what it is deepest in, keeps
   every bone's length, and repeats. Rules that matter:
   - Out of a trunk is out from its line, never along it. A limb stays on the side it took. If stuck it tries afresh, then round either side.
   - A hand holds its place as long as the elbow can clear the arm; a hand on a grip, a rein or a tool never moves (`fixed`).
   - An arm that reaches for somebody's back goes round them. Two trunks in one place step apart, level (at most 20 cm).
   - A free hand that touches somebody lies flat along them, as far as its curled fingers stay out.
   - Someone held in jaws has their legs led out along the gap between the jaws (`gripped`, `lane`): each thigh slopes from the hip to the gap between the lips (`gap`, `open`, `lips`),
     two legs side by side, never through the snout above it.
   - No limb moves off its animation faster than 2 m/s, and it eases back in 0.2 s, so nothing pops.
   - Flesh on flesh is not clipping: a thigh folded on a belly, a neck, a giant's raised shoulder against his jaw (up to 5 cm; seen in pictures, it looks natural), the first part of a limb at its joint, 1 cm of give anywhere.
3. **The checker** (`tools/clipping`). It runs the same C++ over every clip and pair on a small woman, an average man, a big man and a
   heavy woman, and fails what is left over 2 cm deep for more than one frame in fifty.

## Adding something new

| New thing | What to do |
| --- | --- |
| A clip for one person | `python3 tools/clipping/check.py <Clip>` must pass |
| A clip for two | its Motions def, `find_touches.py` (pair-motions.md), then `python3 tools/clipping/check.py pairs <Motion>` |
| An animal, mech or robot | nothing: it is measured from its mesh. To ride it: `beasts.py ride` with its model |
| A grab by a big animal | `beasts.py jaw`: give the solver the way between its jaws |
| A garment that opens (coat, blouse) | Nothing: `garments-fit` draws the skin again wherever the cloth opens on some body in some pose (`mh_cover_gaps.py`). Never change a garment for it |
| Code that must stay out of a body (cloth, hair, a carried thing) | `ASimPawnActor::GetBodyTubes`, or `BodyTubes::Of` and `PlaceDrawn` for any mesh. Never measure bodies again |

**Never** fix a clip by hand, add a special case for one animation, or raise a limit in `known.json` to get a pass. If the rule fails, improve the rule.
The checker's people (`CAST` in `check.py`) include the game's builds from `assets/mh_builds`, so new body shapes are tested by running it again.
A clip whose capture is broken is replaced. Setup of the preview bodies: `tools/mocap/pair/setup.sh`, `extract.py`.

## Results (2026-12-23, preview bodies)

| What | Frames over 2 cm before | after |
| --- | --- | --- |
| 144 clips on 4 ordinary bodies | 10.3% | 0.02% |
| 144 clips on the game's own builds (a giant, a giant and obese man, an obese woman) | 44% | 0.01% |
| Arguing | 34 to 68% | 0 |
| Proposing | 9 to 96% | 0 |
| Cuddling on a sofa | 73 to 100% | 0 to 4% |
| Hugging | 62 to 78% | 0 to 14% |
| Riding a horse, all seven bodies | 100% | 0 to 2% |

A thick rider sits higher (`seatRise`): the seat sets the hip joints, the measured body says how far they must rise so rump and belly stay out of the mount; the feet stay on the treads.

## Two who struggle on the ground

Executions (`executions.md`) turn on `unclip::struggle`: faster easing, a 3.5 cm margin round the other body, a whole body that steps back while
its hands stay on what they hold, and a floor. With a floor a thick body lies and kneels higher (`lift`, up to 20 cm). Off for all else.

## Cost

About 0.1 ms a person in the preview, one CPU core, on the animation worker threads. Full within 15 m of the camera (`Pawns.UnclipNear`), out of
itself only to 30 m (`Pawns.UnclipFar`), off beyond. A body in a new shape is measured once, one body a frame at most. `Pawns.Unclip 0` turns it off.

## In Unreal

`BodyTubes.h` measures and places, `FUnclipNode` runs the solver between the arms' node and the twist bones, `ASimPawnActor::UpdateUnclip` says what
to stay out of: itself, the partner of a motion or kiss, the mount. PR 638's arms-versus-own-body step runs before it; where that has cleared
an arm this finds nothing to do. Ragdolls are physics and skip it. A packed game keeps no readable skin: there the mesh's physics bodies are used.

## What it can't do

- **Tight hugs** between very different heights: a hand or an elbow still presses 3 to 7 cm in for some frames.
- **Fast blows**: a fist crosses a body in a frame or two, quicker than the 2 m/s limit. Only the partner of a shared motion is watched.
- **Loose cloth, capes and hair**: they have their own rules and can use these shapes.
- **Furniture and walls**: solids.md keeps bodies out; limbs aren't solved against furniture yet.
- **Teeth**: a bite goes into what it bites.
- **Weapons**: a held weapon isn't in the solve in the game yet (`Held` is there for it); weapon-hold.md keeps arms off it.
