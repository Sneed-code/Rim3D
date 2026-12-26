# Our own tone curves instead of Unreal's look (2026-12-26)

sneed, 2026-12-26: "ue5 has this look and i cant put my finger on it. i think tis that [tonemapping]", with a video about it; then: keep the
default as an option, start on the best preset, he tweaks in a later play test. Unreal side and data only; no sim change, no art step, no PC file.

- Settings > Graphics > Picture: Natural (default), Film-like, Unreal's look (as it was); sliders for brightness, contrast, colour strength with
  a reset. All live. `Look.Tone`, `Look.Brightness`, `Look.Contrast`, `Look.Colour`; `ToneLook.h/.cpp`, `USkySubsystem::ApplyTone`.
- The curves are tables (`data/looks/*.cube`, `tools/look/make_curves.py`) read through Unreal's own colour-table step: no extra pass, bloom,
  local exposure, seasons, dark sight and slow time still work. How and why: `docs/design/look.md` "Tone curves".
- A small grade for dusk and night, with our curves only. Third-person motion blur is reckoned for 60 frames a second instead of 30.
- **Not seen in Unreal yet.** The film step in `tools/look/ue_film.py` is worked out from its public description, not from 5.8's shader. If
  Natural looks tinted or flat on the PC, that is the first thing to check: `Look.Tone 0` must look as before.

Smokes to add by hand: `sky` (its three new phases `sky_tone_unreal`, `_natural`, `_film` take the same dusk through each curve and check the
table is there; they only set a console variable, so there is no sim half to run).
