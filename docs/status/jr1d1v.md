# River water physics with RiverKit (2026-12-17)

sneed (2026-12-17) asked to borrow the physics of Rehan's open-source "Sierra Water" (three.js, MIT) for our rivers and to
keep it reusable in other games. **RiverKit** (`game/Plugins/ColonySim/Source/ColonySim/Public/RiverKit/`: RiverKit.h,
RiverKit.cpp, README.md, LICENSE.md) is a plain C++20 library with no Rim3D ties: river currents routed round obstacles
(deterministic, sqrt only), standing waves and churn, vortex shedding, a live ripple field that drifts with the current,
and a damped seven-probe hull ride for floating bodies. CMake adds its folder to the sim's sources; Unreal compiles it
with the ColonySim module.

Rim3D uses it in the flood layer (this PR also carries the unmerged flood PR #633, merged with main): `Flood::river()`
builds the river model, `Map::flowAt` returns its routed current (swimmers feel it), and `USimWaterSubsystem` lifts the
river surface by the standing waves, foams it by the churn (`M_Water` `ChurnFoam`, UV 2.y), carries ripples downstream
(mask now BGRA with the current in G/B, wave step `DriftDt`/`FlowScale`) and presses vortex-street swirls behind
obstacles. Cvars `Water.Relief`, `Water.Swirls`, `Water.RippleDrift`. The water-art step re-runs (WaterArt changed).
Detail: docs/design/flood.md, River currents. Tests: Tests/RiverKitTests.cpp.

**Next:** HullRide for floating items and future boats; Niagara spray at bow waves.
