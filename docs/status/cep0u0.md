# Plants sway in the weather's wind (2026-12-14)

sneed, 2026-12-14 (sim, Unreal, art step `foliage-materials`; `weather.md` "Wind"): **every plant moves with one wind**
from the weather, as one rule for every plant already in the game and any added later. The wind has a **direction**
(each map has its own prevailing one, wandering through the day) and a **strength by name**: calm, breezy, windy,
storm winds (the weather readout adds "windy" or "storm winds"). **Grass and bushes bend from the foot, trees lean at
the trunk, bob at the branches and flutter at the leaves**, small plants faster and tall ones slower, and **gust waves
roll across fields** downwind. Smoke, embers, blast clouds, rain and snow drift and lean with the same wind (before
they all blew along +Y), and strand hair outdoors feels a share of it (`Wind.Hair`). `UWindSubsystem` writes
`MPC_Wind`; plant materials read it (`M_Foliage`, `M_FoliageTex`, new `M_PlantShapes` for shape-made plants).
Console: `Wind.Force 2.5` storm, `Wind.Force 0` still, `-1` the weather's. Smoke `sky` phases `sky_wind_calm`,
`sky_wind_storm`, `sky_wind_weather`. **Later: plants pushed aside by people walking through (sneed 12-14) can add a
second offset next to the wind in the same plant materials.**
