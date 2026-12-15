# Full MetaHuman face rig as a creator tick box (2026-12-15)

Full MetaHuman face rig (sneed, 2026-12-14; art step `creator-bodies`, Unreal; `faces-mocap.md` "Full MetaHuman face
rig", `makehuman.md` "Linear face morphs"): a new creator tick box **FULL METAHUMAN FACE RIG** (off by default; the
MetaHuman face shapes stay the default) moves the face with MetaHuman's whole rig copied onto our head: its **175 face
controls** (lip press, lip roll, nasolabial lines and more that ARKit has no shape for), the **397 corrective shapes** it
adds when controls act together, in-betweens and cross shapes for the jaw's, lids' and lip corners' arcs, and, while one
of MetaHuman's own expressions plays, every control MetaHuman moved in it. Mixed faces land 2 to 6 times closer to
MetaHuman's own rig than with the face shapes. The ~600 new face morphs are laid on the bodies in seconds, learnt from
the Blender builds already made, instead of an hour of extra Blender builds.

**PC test 2026-12-15 23:34**: the face rig build failed (update.py exit 1) (logs in game\Saved\s2jflv on sneed's PC).
