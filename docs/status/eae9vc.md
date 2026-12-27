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

Smokes to add by hand: `look`

Its twelve new pictures (`tone_day_`, `tone_indoors_`, `tone_dusk_`, `tone_night_` with `unreal`, `natural`, `film`) show the same spot through each
curve; send them to sneed side by side, he hasn't chosen between Natural and Film-like. They only set a console variable, so no sim half. The smoke
itself has no recorded pass on main as it is, so it needs one first.

Measured on six older screenshots (share of the picture that is almost black, under 20 of 255): torch-lit room 47% Unreal, 18% Film-like, 12%
Natural; night 95, 68, 39; jungle by day 49, 29, 16.

## Clean shade and sharp textures (2026-12-26)

The rest of the video: grainy shade, blurry textures. What was measured and the rules: `docs/design/clean-shade.md`.

- Quality High takes the bounced-light settings of Epic, 3000 MB for textures instead of 800 (never over a quarter of the card), sharper slants (`data/look.json`).
- Both can be switched off live: Settings > Graphics "Clean shade and sharp textures" (`Look.FineLight`). Smoke tests keep the old, lighter numbers.
- Nothing gives back less light than soot: four wall and floor tints put right, two dark ground photos (wet rock, basalt) brightened at download, a soft floor in the
  grain shader, `film.bounceBoost`. Checks: `tools/reflectance.py` (new, in CI), `check_surfaces.py` mark `dark`.
- The ground within a few metres shows its own picture again, much finer.
- Art steps that run again by themselves because their inputs changed: terrain textures, the terrain material, the surface materials.
- **Not compiled or seen in Unreal.** To look at on the PC: `shade_unreal` against `shade_ours` (grain in the shade, frame rate), the texture line in the smoke's
  log (does it all fit), the ground at one's feet. Every number is in `data/look.json`; `bounceBoost` 1 and `Look.FineLight 0` is as before.

The two new phases of smoke `look` only take pictures and write numbers down; they can't fail a test.
