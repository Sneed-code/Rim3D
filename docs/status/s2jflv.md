# Full MetaHuman face rig as a creator tick box (2026-12-15)

Full MetaHuman face rig (sneed, 2026-12-14; art step `creator-bodies`, Unreal; `faces-mocap.md` "Full MetaHuman face
rig", `makehuman.md` "Linear face morphs"): a new creator tick box **FULL METAHUMAN FACE RIG** (off by default; the
MetaHuman face shapes stay the default) moves the face with MetaHuman's whole rig copied onto our head: its **175 face
controls** (lip press, lip roll, nasolabial lines and more that ARKit has no shape for), the **397 corrective shapes** it
adds when controls act together, in-betweens and cross shapes for the jaw's, lids' and lip corners' arcs, and, while one
of MetaHuman's own expressions plays, every control MetaHuman moved in it. Mixed faces land 2 to 6 times closer to
MetaHuman's own rig than with the face shapes. The ~600 new face morphs are laid on the bodies in seconds, learnt from
the Blender builds already made, instead of an hour of extra Blender builds.

**Lip sync** (sneed, 2026-12-14; sim plugin `ColonySim/LipSync.h` (cosmetic), Unreal `PawnLipSync.h`; `faces-mocap.md`
"Lip sync"): every voice clip a pawn plays now moves its mouth, in every face mode. The game reads each clip once like
a lip reader (how loud, voiced or hissing, where the vowel's formants sit, and the short silences where the lips shut
for p, b and m) and lays that on the jaw and lips while it plays, over whatever face the pawn is making. Unreal 5.8's own
audio-to-face only runs in the editor, so this is our own. **F10 > Developer options > "Say a test line (lip sync)"**
makes the pawn you control read 8 seconds of a book aloud (`Voice_TestSpeech`). `Pawns.LipSync 0` turns it off.
