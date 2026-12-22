# Tropical storms and sky

sneed 2026-12-22: weather and sky that look and behave like the real tropics. Builds on [sky.md](sky.md) and
[weather.md](weather.md); it replaces the engine's plain clouds and adds nothing to what the weather *does*.
Everything here is cosmetic except the weather cycle. **Not yet compiled or seen in Unreal** (2026-12-22, cloud only).

## The weather cycle (sim)

A biome may name a `weatherCycle` in `ClimateRules.json` (`TropicalRainforest`, `TropicalSwamp`: `Tropical`). It scales each
weather's commonality by the hour it would begin (`byHour`, eight 3-hour steps) and the season (`bySeason`). Storms
gather in the afternoon and evening and in the wet season, fog before dawn. Every list averages 1, so over a year RimWorld's
shares hold. `Weather::outlook()` tells what comes next and when, without changing the sim's random stream.

## The sky as one scene (sim, plain C++)

`colony::skySceneOf(weather, defs, seconds)` (`SkyWeather.h`) is a pure function: right after a load, nothing to save.

- **Cloud types** are numbers on each Weathers def (`visual.sky`: cover, baseKm, topKm, extinction, heap, anvil, cirrus,
  rain): small cumulus on a clear day, a grey rain sheet, cumulonimbus to 14.5 km with an anvil. The day's heat builds the heaps.
- **Fronts**: three bands across the wind: leaving, here, coming. Their edges move at `kSkyFrontSpeed` (4 m per game second),
  so a storm stands on the horizon about 40 km out and its edge is overhead as the rain starts.
- `stormKm` (0 overhead, negative none), `towardStorm`, `stormComing` 0 to 1, `afterRain`, `damp`, `calm`, `heating`.

## Drawing it (Unreal)

- **Clouds**: `CloudShader.h` + `CloudNoise.h`, made into `M_TropicalSky` and `M_TropicalSkyLow` and a 96-cubed noise texture by the
  `SkyArt` commandlet (step `sky-art`), marched by the engine's volumetric cloud. `SkySubsystemStorms.cpp` fills the
  parameters. The bands' edges keep the game's clock; the cloud itself drifts in real time, so it never races at 3x.
  Without the materials, or with the option off, the engine's plain clouds are drawn as before.
- **Lightning** has a place: in the storm, at its true distance. Three in four stay in the cloud and light it from inside; one in
  four is a bolt. The land is lit less the farther it is, never more than `flashStops` over the exposure (no white
  screens at night), and rain and haze light up with it. Thunder follows at the speed of sound; past 20 km it is silent.
- **Air**: morning mist needs still air, is thicker on a damp day and lies low, so the sky shows over it. After rain
  the land steams in the sun for some hours. Under a closed sky the haze loses its blue.
- **Light through the trees**: near the ground with trees about, damp air gets thicker for the volumetric fog, lit more by the
  sun and less by the sky (as indoors, `indoorDust`).
- The HUD's weather line adds "storm coming" from about 30 km.

Numbers: `data/look.json` `tropicalSky`.

## Settings > Graphics

| Option | Variable | Off | Low | High (default) |
| --- | --- | --- | --- | --- |
| Storm clouds | `Sky.Storms` | plain engine clouds | light from the shadow map, 0.75x samples, no rain curtains | light marched, 1.5x samples (2.5x at quality Epic) |
| Light through trees | `Sky.LightShafts` | none | half | full |
| Mist and haze | `Sky.Mist` | none | half | full |

**Cost is an estimate, not measured**: High about 1 to 2.5 ms of GPU with a storm in view, less on a fair day; Low about a third of
that; the other two next to nothing. The knobs are `samplesHigh` and `samplesEpic`.

## Checking it

- Tests: `SkyWeatherTests.cpp`.
- `tools/sky_preview/make_previews.py` draws the same shader without Unreal. Estimates: its light is simpler than the engine's.
- **The one capture that proves it**: smoke `sky`, phase `sky_storm_front`: a storm 14 km off seen from the ground (`Sky.StormAt 14`). It fails if
  the materials are missing. Look for: towers and anvil, dark foot, no crawling specks, and GPU ms against `sky_horizon_clear`.
- To check there, because the engine's shaders could not be read: which way the sun's glow falls (the engine says forward is a *negative* phase
  g; `phaseForward` follows the usual sign, so if clouds toward the sun look dull and those away bright, flip `phaseForward` and `phaseBack`)
  and how bright a flash is (`flashCloud`).

## For sound and others

`USkySubsystem::GetScene()` gives the scene above, `GetState().Rain` how hard it rains, `GetFlashes()` counts flashes, `GetLastFlashKm()` and
`GetThunderDelay()` place the last one (negative: unknown), `GetCanopyShare()` is 0 to 1 under trees.
