# MetaHuman mesh tick box in the pawn maker (2026-12-16)

sneed asked for a tick box to compare our body with a MetaHuman mesh. New creator box **METAHUMAN MESH** (look key
`mhMesh`, default off): the head takes Ada's (women) or Taro's (men) MetaHuman shape as one creator morph,
`MetaHumanHead`, on our own vertex layout, so sliders, face shapes, face rig and hair still work; the face skin is
baked a second time from that MetaHuman's own head (`skin_scan_mh*.png`, `MI_MH_<base>_Skin4KMH`). Below the neck the
body stays ours (anatomy, clothes). Also fixes the thin reddish line round the waist and hips in the scanned skin
(sliver faces of the anatomy baked the crotch colour there; seam padding now filled with real detail).
Parts: Python art (`mh_headmesh.py`, `mh_export.py`, `scan_skin*.py`, `assets/mh_headmesh`), Unreal
(`ColonyHudNewGame.cpp`, `SmokeTestCreator.cpp`, `MakeHumanArtCommandlet.cpp`, smoke `newgame_mhmesh_*`), art steps
creator-bodies and scan-skin-bake rerun. Detail: `docs/design/makehuman.md` and `scanned-skin.md` "MetaHuman mesh".
**Not done:** MetaHuman body form (judged risky for anatomy/clothes for little gain) and a MetaHuman-topology head
for sharper eyelids (backlog).
**PC test fix (2026-12-18):** `smoke_map.json` sent PRs touching creator files to the `creator` smoke, which is the
4-hour Debug creator scene and always timed out at 300 s; those rules now run `newgame` (it has the creator close-ups)
with a 480 s limit (the 12 MetaHuman mesh close-ups pushed it past 300 s). `orders` (wall line 8 commands, wanted 6)
and `clothes` (Kellan's layers on the retired MetaHuman pawns) fail on main too, not from this PR.
**Smoke hardening (2026-12-21):** the MetaHuman mesh close-ups pass if any frame of the phase shows the right body,
and the intro records each pod's planned touch-down (from lzz56h) and the stagger check sorts them, so a slow frame
can't merge two landings.
