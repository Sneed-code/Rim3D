# 7o8ozc: a head step never moves the body (2027-01-01)

On mks6fz-next (cc09abc04), two commits, for the waiting packs. Cloud only, not built in Unreal.

- The five animal heads moved 58 points of a woman's groin by up to 1.9 mm (4 points of a man's by 0.05 mm), and the panther, wolf and fox heads the
  outer shoulders by up to 2.7 mm. Cut in `mh_kin.py`, so the kin packs on the PC need no new files; `tools/kin` is mended too.
- The orc women's five face shapes moved the whole body by up to 5.4 mm, two of the men's 2 shoulder points by 0.3 mm. Their files in
  `assets/mh_races` are remade: the head is the same, the neck eases out.
- Rule `tools/makehuman/head_only.py`, test `tools/tests/test_head_only.py`, and the body build stops if an animal head breaks it.
- The snake head's file is not in the cloud: the same cut and the same stop apply to it, but it was not measured.
- Which shifts were meant (sneed: put those back). Meant: the animal heads' thicker neck, out to 16 cm beside the middle; the first cut shaved up
  to 0.1 mm off its edge, now nothing. Side effects, still cut: the shoulders (the term that shortens the face had no edge), the groin points (the
  left-right averaging of the whole figure) and the orc faces: in their first version (53da31792) they left the body alone, the nose and lip round
  (c1f1f38a8) brought a slide of the whole body up or down by 1 to 5 mm with it. The orcs' wide build is in other files and was never touched.
- **Panther, wolf and fox women's groin is bare now** in the kin's own skin colour (sneed 2027-01-01), by the men's rule: `tools/kin/bare_skin.py`, new art
  step `kin-bare` before `kin-art`; `KinArtCommandlet.cpp` takes the women's three coat sheets from `game/Saved/Kin`. No new files on the PC. Tried in
  Blender on a stand-in body: only that skin changes on the sheet. Not yet run on the finished body, which only the PC has.
- To look at in Unreal: the bare skin's edge, the orc man's groin skin (stretched), the orc women's necks.
- Art steps it makes due: those with `mh_kin.py` or `assets/mh_races` among their inputs (creator bodies, garments, stumps), then `kin-bare` and `kin-art`.
