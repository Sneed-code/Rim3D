# rlwv6x: orcs as a race of their own

On top of `mks6fz-frontier` (373a9fe7f). Made and tested in the cloud (all unit tests and 50 simulated games pass on Linux), **never compiled or seen in Unreal**. No PR: for the next pack.

- Orcs have their own heads (four men, five women, fitted to sneed's pictures), wide bodies, hide with folds and relief, tusks shaped to each
  jaw, seven hairstyles. Nobody is one of the nine exactly: faces are blends, sides are uneven, skins, hair, builds and tusks vary by person.
- Same body mesh and skeleton as everyone, so clips, expressions, gore and clothes carry over. How: docs/design/races.md "A race fitted to pictures".
- The tick box "New race looks" (Settings, Graphics) still brings the old look back.

**For the packer**
- No files for the PC: everything is in Git (`assets/pc_files.txt` unchanged).
- Art steps, in this order: creator-bodies, garments-fit, race-parts, suit-builds, makehuman-bodies, makehuman-garments, skin-rules, race-art,
  suit-art, hair-grow, hair-life, hair-grooms. All are picked up by their inputs except `suit-builds`/`suit-art`, which follow creator-bodies.
- Smokes: newgame clothes hud load; look at one male and one female orc in a tee, a suit and a helmet, blinking and shouting.
- `creator.json` gained shapes at the end of each race's list and after `BigBoned`; a merge must keep the order.
- Another branch that adds a race: `kRaceFaces` is 5 now, `RaceFace` has skins, builds, hairs, styles, uneven, chipped.

**To look at first in Unreal:** lids closing on the four men, tusks against the lips in wide shouts, the hide's relief (its green channel is
flipped for Unreal), tight curls at the crown (a little thin), guns on the back.

**Not done:** beard with copper clasps, topknot wrap; vests and helmets that are single meshes keep a human's shape; downloaded MakeHuman
clothes could not be tested here (their site is blocked in the cloud), only the clothes made by our own rules.

**Women, round 4 (12-29):** noses round and broad, cheekbones, narrower jaws, softer lips, the five heads further apart (`sculpt.py`); uneven hairlines, red hair swept aside, finer white hair; engraved lines in the hide of both sexes (`hide()` in `orchide.py`). Same art steps as before. Blinks, expressions, clothes, tool tests and `check_defs.py` checked again; no code changed. Not seen yet: the body's anatomy parts on the wide orc shape (previews use the plain body).

**Eyes (12-29, last round):** the irises sat too near the nose and the inner eye lay in a hole; the lids now lie round the ball (`mh_eyes.py`,
with a check for any race). New for EVERY person: a small mesh round the eyes, `assets/eye_pieces`, with its own material (docs/design/eyes.md
"Eye pieces"). This round changes C++ (editor only, `MakeHumanArtCommandlet.cpp`), `creator.json` ("clothes") and `art_steps.json` (creator-bodies
reads the new folder): creator-bodies and everything after it run again, same list as above. Look at in Unreal: the wet line's shine, that the pink
corners are pink (if the shadow fades upwards, the picture's v is the wrong way round in the material), cost of one more see-through
section per person in a crowd. The thread "Get human eyes and skin right" takes the pieces over from here.
