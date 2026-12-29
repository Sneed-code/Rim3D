# Fitting a race's bodies and heads to pictures (how the orcs were made, docs/design/races.md)

Cloud tools, numpy + Blender. Paths are still fixed to `/home/user/orc/` (R, O in `lab.py`); needs MakeHuman data in `mh/` and mpfb2 in `ext/` there. `SEX=f` for women.

| What | Script |
| --- | --- |
| Figure, skeleton pose, clay pictures | `lab.py` (base, pose, clay), `clay.py` |
| The sheet's scale and views | `ref.py`; body outline fit: `solve.py`, `body.py` (man), `woman.py` |
| A head's measures off its front and side picture | `faces.py`: HEADS, class Face (marks, rails) |
| Fit, first way (men, all ears) | `fitface.py` |
| **Fit on real people's face shapes (use this one)** | `soft.py`: head(face) = plain person + 24 scanned ways (assets/people_faces) + MakeHuman's noses and lips (NOSE, HAND) + one smooth warp; `nose.py`, `nostril.py` |
| **Last hand on the women's heads**: round nose, lips, cheekbones, jaw, what sets the five apart | `sculpt.py` (starts from soft's heads kept in `old/`), `viewc.sh`, `viewk.sh` |
| Folds in the mesh | `folds.py` |
| Fine lines, any head from its marks | `wrinkles.py`: families, neck, depth |
| Skin sheets (colour, rough, normal) | `hide.py` (sheet, heights, veins, normalmap), `orchide.py` (men), `wohide.py` (women) |
| Eyes, eye pieces, lashes, tusks | `extras.py` |
| **Lids round the eyeball, iris in the middle** | `lids.py` (starts from the heads kept in `v4/`; the rule is `tools/makehuman/mh_eyes.py`) |
| Hair | `hair.py`, `hairf.py` |
| Beside the picture | `show4.py`, `render.py`, `viewf.sh`, `viewm.sh`, `eyecmp.py`, `bodyview.py` |
| Uneven faces | `tools/makehuman/mh_uneven.py` (the shapes and `roll(seed)`; the same numbers in `RaceFaces.cpp`) |
| Keeps the middle of the face straight, each head's own marks, grooves | `keel.py`, `own.py`, `groove.py` |
| Expressions and lids on a new head | `express.py`, `carry.py` |
| Kinds of body (sliders on the race) | `kinds.py`, `kindview.py` |
| Onto the game's skeleton, and into the repo | `seat.py`, then `export.py` (assets/mh_races) |
| The sheets the game reads | `bake.py` |
| Tusks on each man's jaw; seen as the game builds them | `tuskfit.py`; `gametusk.py` |
| Hair for the game's hair step | `hairgame.py` (assets/hair_own) |
| Do clothes and suits fit | `cloth.py` (`SEE=1` draws them), `cloth_blend.py` (the real Blender steps) |

For a new head: faces, soft, own, groove (women: sculpt, which grooves too), lids, express, seat, export, bake, tuskfit, hairgame, cloth.
