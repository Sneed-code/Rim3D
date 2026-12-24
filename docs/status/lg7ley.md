# Wet muddy ground: mud, puddles, tracks, rain haze (2026-12-20)

Photoreal wet muddy ground (sneed, 2026-12-20, from his aerial picture of a colony after rain; sim model, Unreal, data,
art steps; `ground-surface.md`): a **scanned mud layer** (Poly Haven, 2k, with a height map) on muddy and worn ground,
blended by height and with **parallax depth** up close; **puddles** that fill hollows and worn ruts in rain and dry over
hours after (fast on sand, slow on mud), dark and mirror smooth so the ray-traced reflections show in them, with **rain
rings**; **muddy tracks** worn in wherever pawns and animals keep walking, growing back over about 6 game days; and a
**rain haze** (grey haze in rain, low mist over wet ground). Each part, and the existing ground cover, has an
**Off / Low / High switch in Settings > Graphics > Ground and weather** (all High by default). The model is cosmetic
(`colony::GroundSurface`, not game state, not saved). **Cloud-built only so far: the Unreal side and the new terrain
material have not been compiled or seen on the PC.** The PC test needs the art steps `terrain-textures` (new download)
and `terrain-materials` (they rerun by themselves) and the `sky` smoke (`sky_rain` now checks puddles fill); note the
perf `colony` and `rain` phases before and after to set the defaults.
