# 7o8ozc: a head step never moves the body (2027-01-01)

On mks6fz-next (cc09abc04), one commit, for the waiting packs. Cloud only, not built in Unreal.

- The five animal heads moved 58 points of a woman's groin by up to 1.9 mm (4 points of a man's by 0.05 mm), and the panther, wolf and fox heads the
  outer shoulders by up to 2.7 mm. Cut in `mh_kin.py`, so the kin packs on the PC need no new files; `tools/kin` is mended too.
- The orc women's five face shapes moved the whole body by up to 5.4 mm, two of the men's 2 shoulder points by 0.3 mm. Their files in
  `assets/mh_races` are remade: the head is the same, the neck eases out.
- Rule `tools/makehuman/head_only.py`, test `tools/tests/test_head_only.py`, and the body build stops if an animal head breaks it.
- The snake head's file is not in the cloud: the same cut and the same stop apply to it, but it was not measured.
- Not touched, sneed decides: women's fur at the groin. To look at in Unreal: the orc man's groin skin (stretched), the orc women's necks.
- Art steps it makes due: those with `mh_kin.py` or `assets/mh_races` among their inputs (creator bodies, garments, stumps).
