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
- **The other MetaHuman boxes** (eyes, expressions, face shapes, full rig), alone and with the mesh: the mesh holds with
  all of them. Two flaws came out that were on the normal head as well, since face shapes are on by default, and are
  fixed: a red patch under the lower lip in a wide smile, and teeth drawn out into white slabs when the mouth opens
  (`tools/makehuman/mh_mouth.py`, all targets in `assets/mh_faceshapes` and `assets/mh_facerig` written again, and
  `carry_teeth` in the body build; `docs/design/faces-mocap.md`).
- **Only the game can show:** the MetaHuman eyes' own shading behind the new lids, the strand hair on the new head, and
  the expressions in motion. `newgame_mhmesh_<woman|man>_all_<ours|mh>` (new, about 13 s more) has every box ticked with
  the mouth wide open; look at those four pictures and the `newgame_mhmesh_*` ones.
- **PC needs:** art steps `creator-bodies` (38 to 55 min) and `makehuman-bodies` again, then smoke `newgame`. Until they
  have run, the box shows the older mesh without the other person's face.
- **`creator-bodies` ran whole in the cloud** (2026-12-25, Blender 5.3.1, MPFB 2.0.18, exit 0): both bases, all 506
  variant builds, the four FBX files and the 4K skins; the finished files opened again and looked at (rest, mouth open,
  smile, blink). Stand-ins for what only the PC has: sneed's two anatomy body meshes and pale skin, the engine's
  `f_med_nrw`/`m_med_nrw`, the faceunits01 pack, one short hair. So the head weld on the anatomy meshes themselves is
  tested only outside Blender.
- `MI_MH_<base>_Skin4KMH` (the second face bake) is no longer used by the game; its steps are left alone for now.

Pack gate, by hand (`pr-lessons.md`): 1 the changed rule's smoke is changed with it; 3 to 5 its checks count "seen at
least once" and don't depend on the frame rate; 7 no new files; 8 no new commandlet; the rest doesn't apply.
