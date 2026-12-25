# MetaHuman mesh keeps the same person (2026-12-25)

sneed (playtest, 2026-12-25): "the meta-human mesh just made the face and old asian eyeless face and messed up hair, it
didn't work." The METAHUMAN MESH box in the creator switched to another person's face (Ada or Taro) that also stood 6 to
8 mm in front of the person's own eyes and hair. Now it keeps the person and only changes the mesh under them.

- `tools/makehuman/mh_headtopo.py`: the MetaHuman head is settled onto ours surface to surface and written in the
  person's own shape; all morphs carried from our head; nose and upper lid folds are ours, not doubled.
- Unreal: `CreatorApply` leaves `MetaHumanHead` at 0 and keeps the person's own skin material; new tooltip; the
  `newgame_mhmesh_*` phases check the mesh, own shape, own skin and the way back.
- Design: `docs/design/makehuman.md` "MetaHuman mesh". Tests: `tools/tests/test_mh_headtopo.py`.
- Seen in cloud pictures made with the game's own bodies (women and men; young, old, African, Asian, elf, orc, heavy;
  blink, smile, open mouth, anger, pucker; extreme sliders). **Not yet seen in Unreal.** Not in those pictures: the
  game's strand hair, the full face rig's own shapes (carried the same way as the others).
- **PC needs:** art steps `creator-bodies` (38 to 55 min) and `makehuman-bodies` again, then smoke `newgame`. Until they
  have run, the box shows the older mesh without the other person's face.
- `MI_MH_<base>_Skin4KMH` (the second face bake) is no longer used by the game; its steps are left alone for now.

Pack gate, by hand (`pr-lessons.md`): 1 the changed rule's smoke is changed with it; 3 to 5 its checks count "seen at
least once" and don't depend on the frame rate; 7 no new files; 8 no new commandlet; the rest doesn't apply.
