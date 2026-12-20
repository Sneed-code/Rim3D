# Atmospheric entry heating

sneed 2026-12-21: "the opening thing with the shuttle is bad the atmosphere entry is just a basic low poly fire thing. its
just awful and trailing fumes are the same ... is it too hard for you to get a realistic atmosphere entry. this has to be a
rule too - that can be applied to other stuff of all shapes and sizes."

One system draws everything that plunges into the air (landing pods, ship chunks, drop pods, mechs, whole ships) from
three facts about it: its size along and across the way it flies, its true speed and its height. No per-object art.

## Why the earlier looks failed

- 2026-12-09/10 (#597, #603): the plasma was engine spheres stretched into a cap and two wake cones (`M_ReentryPlasma`).
  A sphere is not the pod's shape, the cones were smooth and even: "low poly fire".
- 2026-12-10 (#616): a NiagaraFluids moving-grid *fire* in a fixed 9 x 9 x 30 m box on the shield. A fire sim makes
  buoyant flames, not a shock layer; at the shot's true speed the gas left the grid every frame (it was invisible), so
  the shot was slowed to 60 m/s; the box never fitted other shapes. Its look was never pictured.
- The trail was the cruise missile's rocket smoke (`AddTrail "missile"`): a puff every frame, by time, so a fast body
  left a string of beads; and smoke shows in the plasma phase, when a real entry has none.

## Rules (sim plugin, `ColonySim/EntryHeat.h`, tested in `EntryHeatTests.cpp`)

| Quantity | Rule |
| --- | --- |
| air | density 1.225 exp(-h / 7.2 km) kg/m3; temperature by the standard atmosphere's layers; speed of sound from it |
| nose heating | Sutton-Graves q = 1.7415e-4 sqrt(rho / Rn) v^3 W/m2; nose radius Rn = half the narrower width x bluntness |
| plasma glow 0..1 | log(q) from `glowFluxOn` (30 kW/m2) to `glowFluxFull` (2 MW/m2), times the air ionising from `ionStartMps` (1.8 km/s) to `ionFullMps` (4 km/s) |
| hull temperature | radiative equilibrium sigma eps T^4 = q (eps 0.85), capped at `hullMaxK`; heats over `hullHeatSeconds` (1.5 s), cools over `hullCoolSeconds` (6 s) |
| bow shock | Billig: standoff Rn 0.143 exp(3.24 / M^2), vertex curvature Rn 1.143 exp(0.54 / (M - 1)^1.2), a hyperbola opening to the Mach angle (drawn no narrower than `minConeDeg` 9 deg) |
| wake | `wakeWidthsMin..Max` (4..28) body widths long by the glow; the ionised trail lives `trailSecondsMin..Max` (0.4..2.2 s) |
| smoke | the skin smokes from `smokeFromK` (650 K) to `smokeFullK` (1700 K) once the plasma has gone; a puff per `smokeSpacingWidths` (0.6) widths flown, living `smokeSeconds` (9 s) x sqrt(width) |
| sparks, light | burning flakes `sparksPerM2` (6) a second per m2 of front x glow^2; light `lightPerM2` (160 000 cd) per m2 x glow^1.5 |

A 1.8 m pod at 6.5 km/s and 42 km: Mach 20, 3 MW/m2, full glow, skin 2800 K, shock 13 cm off the shield, a 50 m wake.
At 1.2 km/s and 12 km: no plasma, the skin heading for 1300 K. Falling at 180 m/s from 1.2 km: cooling, dull red, smoking.
Numbers: `data/defs/Rules/EntryRules.json` (its `look` block: colours, brightness, limits).

## Drawing (Unreal, `UEntryFxSubsystem`)

`Begin(mesh, bluntness)` on any static or skeletal mesh component; `SetFlight(handle, way, speedMps, altitudeM)` each
frame (without it, the body's own world motion and height, plus `Entry.AltitudeM`); `End(handle)`.

- **Sheath** (`M_EntrySheath`): the body's own mesh drawn three more times, attached to it (a skinned body's copies follow
  its pose). The material's vertex push, in the model's frame: each point moves out from the flow axis by the shock
  standoff (more on the windward side, a little forward), leeward points stream back into the wake (`Share` of the wake
  length) and pinch in or flare (`Pinch`); the outer layer is pushed out to the bow shock's hyperbola; ragged turbulence
  grows down the wake. The glow: white-hot at the nose, orange over the shoulders, red, then a violet tinge far down the
  wake; brightest where the eye looks through the shell edge-on; streaks rush back along it. Layers: inner sheath
  (hot, tight), outer shock (faint, fades within a width), wake (long, ragged).
- **Hull glow** (`M_EntryHullHeat`, an overlay material): each point of the skin at its own temperature, the nose's
  falling off round the shoulders as heating does, in blackbody colour and T^4 brightness, mottled like charring ablator.
  It lags behind the plasma, so a pod still glows dull red as it falls below the fire.
- **Ionised trail** (`M_EntryTrail`): a camera-facing ribbon along the path flown, widening and fading, edge orange to violet.
- **Smoke**: `UBlastFxSubsystem::AddEntrySmoke` (the game's photographed smoke flipbook): puffs laid by distance, swelling,
  thinning and drifting on the wind; at most 30 a second a body (faster ones get fewer, bigger puffs).
- **Sparks, light**: Codex `SparkShower` streaks shed off the shoulders; a point light at the nose in plasma or hull colour.
- A body put somewhere else in one frame (faster than 30 km/s, a film's cut) is not a flight: no flash, its trail restarts.

Materials are made by the `fight-materials` art step (FightMaterials commandlet). Without them `Begin` returns 0 and the
caller draws its own fallback. Console: `Entry.Fx 0` off, `Entry.Bright` scale, `Entry.Log 1` logs each body once a second.

Users: the crash landing film (`UCrashIntroSubsystem`, `Landings` def `entry.rules`, `entry.speedMps` [top, end] of the
high shot, `entry.debrisSpeedMps`, `entry.debrisHullK`). To add one: call `Begin` on the falling thing's mesh, feed
`SetFlight` with its true speed and height (or let it read its own motion), `End` when it lands.

## Cloud previews

`tools/entry_preview/` renders the same rules in Blender (bpy, Cycles on the CPU) on stand-in shapes: a pod high, mid and
low, a ship chunk and a mech. `entry_rules.py` mirrors `EntryHeat.h` and the sheath push; keep them in step. The previews
show the shapes and colours the rules give, not the game's lighting or exposure: the game picture comes from the PC.
