# Fitting a race's bodies and heads to pictures (work in progress, thread rlwv6x)

Cloud tools, numpy + Blender. Paths are still fixed to `/home/user/orc/` (R, O in `lab.py`); needs MakeHuman data in `mh/` and mpfb2 in `ext/` there. `SEX=f` for women.

| What | Script |
| --- | --- |
| Figure, skeleton pose, clay pictures | `lab.py` (base, pose, clay), `clay.py` |
| The sheet's scale and views | `ref.py`; body outline fit: `solve.py`, `body.py` (man), `woman.py` |
| A head's measures off its front and side picture | `faces.py`: HEADS, class Face (marks, rails) |
| Fit, first way (men, all ears) | `fitface.py` |
| **Fit on real people's face shapes (use this one)** | `soft.py`: head(face) = plain person + 24 scanned ways (assets/people_faces) + MakeHuman's noses and lips (NOSE, HAND) + one smooth warp; `nose.py`, `nostril.py` |
| Folds in the mesh | `folds.py` |
| Fine lines, any head from its marks | `wrinkles.py`: families, neck, depth |
| Skin sheets (colour, rough, normal) | `hide.py` (sheet, heights, veins, normalmap), `orchide.py` (men), `wohide.py` (women) |
| Eyes, lashes, tusks | `extras.py` |
| Hair | `hair.py`, `hairf.py` |
| Beside the picture | `show4.py`, `render.py`, `viewf.sh`, `viewm.sh`, `eyecmp.py`, `bodyview.py` |
| Uneven faces | will be `tools/makehuman/mh_uneven.py`: `shapes(human)` -> {name: metres}, `roll(seed)` -> {name: weight}; in the game `game/Source/Rim3D/UnevenFace.h` |
