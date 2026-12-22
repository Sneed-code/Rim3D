# Thalassa · The planted city

[Compare the A1 painting and lagoon render](previews/concept_vs_render.jpg) · [View the render at full size](previews/city.png)

The [before and after sheet](previews/before_after.jpg) pairs TC_R and TC_G from the same survey camera on top. The bottom row pairs A1 with the illustration. Only the illustration stages the headland, Ring, skyline, service quay and reef together. The survey, district and close views use the exported metre coordinates.

## What changed

* Seven twisting porcelain towers carry stepped gardens, planted crown rims and trailing vines. The district rules also place roof gardens, street trees and palms. The Ring and North Bridge carry 2,790 and 1,098 vine placements respectively.
* The Sunhouse generator joins six halls to 115 pipe rack bays, condensers, turbines, tanks and two natural draft cells. Two operating units drive the flue volumes. The four standby units retain safety lighting.
* [TC_Cooling](pieces/TC_Cooling.glb) is the only new mesh. Its [manifest](pieces.json) lists construction ranges, pivot, socket and wet response. It includes CC0 Poly Haven concrete and steel maps. The other meshes use the existing kits.

## Views and checks

* [B3, C3 and C4 by day and night](previews/tiles_side_by_side.jpg) · [Re-import contact sheet](previews/contact_sheet.jpg) · [Three lights](inspection/lights.jpg)
* [Arcology](previews/green.png) · [Lantern](previews/crown.png) · [Sunhouse at dusk](previews/works.png) · [Sunhouse at night](previews/works_night.png) · [Header detail](inspection/rack.png)
* [Pass A against B](passes/pass1_vs_pass2.jpg) · [Review and decisions](critique.md) · [Construction references](refs.md)
* GCC and Clang pass the strict C++20 build and tests. All 25 layout exports match byte for byte and all drawing layers compare equal. All 3,522 plots retain their surveyed dimensions, location and access paths.
* [Build and data checks](build/validation.log) · [Module counts](build/usage.log) · [Final acceptance](build/accept.log)
* [Build, replay and runtime conventions](INTERFACE.md) include the shared source paths. Run the tools from this directory with the sibling job links intact.
