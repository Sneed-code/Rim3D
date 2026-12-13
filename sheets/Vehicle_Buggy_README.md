# Vehicle_Buggy

An open two-seat colony buggy with a welded steel cage, mismatched salvage panels, a rear engine and independent suspension. The GLB contains the running vehicle. The separate wreck textures use the same UVs.

[Studio contact sheet](contact_sheet.jpg) · [Motion study](preview_anim.gif) · [Rig data](rig.json) · [GLB](Vehicle_Buggy.glb)

## Geometry and scale

| Property | Value |
| --- | --- |
| Rest envelope in Blender, X × Y × Z | 1.9034 × 3.4990 × 2.0235 m including whip and pennant |
| Cage / cabin | Approx. 1.65 m to top, 0.55 m to cushion, 0.35 m at floor pan. Front skid ribs reach about 0.29 m. |
| Wheelbase / track | 2.30 m / 1.62 m |
| Tyres | 0.39 m nominal rolling radius, 0.28 m section width |
| Design mass | 650 kg |
| Runtime geometry | 115,509 triangles of 140,000, 39 rigid mesh nodes and 21 empties. Unit rest scales. |
| Surface layout | Two materials, one UV0 per mesh. The two materials use independent UV atlases. |

The origin is at ground level between the axles. Blender uses metres, +Z up, −Y forward, and −X for the driver's left side. FL and FR are the front pair, BL and BR the rear pair. The default Blender glTF export is Y-up. Convert a point or direction to glTF as (x, z, −y). The glTF front is +Z. JSON coordinates are absolute at rest in Blender space. Rest quaternion order in JSON is w, x, y, z.

## Motion

All six clips sample rigid nodes at 30 fps. The game can drive these nodes independently. The occupants, ground and lighting exist only in the preview scene.

| Clip | Duration | Inspection cue |
| --- | --- | --- |
| Idle | 2 s loop | Fan, small engine vibration through the chassis and 1 cm spring motion |
| Drive | 1 s loop | Two full turns of the four wheels and discs. Calipers remain on the upright. |
| Steer | 2 s | Both locks and return. Handwheel ±450°, front kingpins ±32°, positive to the right. |
| Suspension | 2 s | FL, BL, FR, BR in 15-frame windows. Peak compression at local frame 5 and droop at frame 11. |
| Bump | 1.5 s | A 30 cm rise passes under front then rear. The chassis pitches between them. |
| Wreck | 2 s | Eight breakaways, collapsed FL wheel. Apply the burnt material swap separately. |

### Suspension

The two front arms share the same angular delta about their individual hinge lines. Each rear arm rotates around +X. For intermediate poses, interpolate each side of rest separately and aim the shocks between the current eyes. The lower eye travels with the arm. Local +Z follows the aim direction on each shock half. Scale the spring-bearing body along that axis by live length divided by rest length and aim the rigid shaft back toward the top. The rear links and half-shafts and front rack ends telescope axially. The extra Link and CV nodes keep the rear drive geometry connected.

The front hub is offset 106 mm inboard of the wheel origin. Turn the upright and the axle offset about the kingpin, then spin the wheel around its steered X axis. The disc is part of the wheel. The caliper and steering pickup are part of the hub. See `rig.json` for axle, hub, top eye and bottom eye positions.

| Corner | State | Δ height (m) | Arm Δ (°) | Eye spacing (m) |
| --- | --- | ---: | ---: | ---: |
| FL | full bump | +0.180 | +20.980 | 0.5092 |
| FL | rest | +0.000 | +0.000 | 0.6356 |
| FL | full droop | -0.120 | -14.083 | 0.7152 |
| BL | full bump | +0.210 | +17.231 | 0.4733 |
| BL | rest | +0.000 | +0.000 | 0.6487 |
| BL | full droop | -0.140 | -11.638 | 0.7653 |
| FR | full bump | +0.180 | +20.980 | 0.5092 |
| FR | rest | +0.000 | +0.000 | 0.6356 |
| FR | full droop | -0.120 | -14.083 | 0.7152 |
| BR | full bump | +0.210 | +17.231 | 0.4733 |
| BR | rest | +0.000 | +0.000 | 0.6487 |
| BR | full droop | -0.140 | -11.638 | 0.7653 |

### Rigid parts

Values below are rest-space metres and unit axes. Zero-axis parts have no prescribed rotation axis. Detachable pivots approximate the centre of mass from surface area. Shock limits give the eye spacing for both halves. Shaft and link axes point toward their opposite endpoints.

| Node | Pivot (x, y, z) | Axis (x, y, z) | Motion or limits |
| --- | --- | --- | --- |
| `ArmLowerFL` | -0.2070, -1.1500, 0.3220 | 0, 1.0000, 0 | -14.083 to 20.980° |
| `ArmLowerFR` | 0.2070, -1.1500, 0.3220 | 0, -1.0000, 0 | -14.083 to 20.980° |
| `ArmTrailBL` | -0.5350, 0.4500, 0.4490 | 1.0000, 0, 0 | -11.638 to 17.231° |
| `ArmTrailBR` | 0.5350, 0.4500, 0.4490 | 1.0000, 0, 0 | -11.638 to 17.231° |
| `ArmUpperFL` | -0.2070, -1.1500, 0.5300 | 0, 1.0000, 0 | -14.083 to 20.980° |
| `ArmUpperFR` | 0.2070, -1.1500, 0.5300 | 0, -1.0000, 0 | -14.083 to 20.980° |
| `Body` | 0, 0, 0 | 0, 0, 0 | fixed |
| `BullBar` | 0, -1.5844, 0.5265 | 0, 0, 0 | detachable |
| `CVBL` | -0.1400, 1.1500, 0.4350 | -0.9965, 0, -0.0832 | aim and telescope to rear upright |
| `CVBR` | 0.1400, 1.1500, 0.4350 | 0.9965, 0, -0.0832 | aim and telescope to rear upright |
| `Fan` | 0, 1.5050, 0.7260 | 0, 1.0000, 0 | continuous |
| `HubBL` | -0.7040, 1.1500, 0.3900 | 0, 0, 1.0000 | 0.000 to 0.000° |
| `HubBR` | 0.7040, 1.1500, 0.3900 | 0, 0, 1.0000 | 0.000 to 0.000° |
| `HubFL` | -0.7040, -1.1500, 0.3900 | 0, 0, 1.0000 | -32.000 to 32.000° |
| `HubFR` | 0.7040, -1.1500, 0.3900 | 0, 0, 1.0000 | -32.000 to 32.000° |
| `JerryCan1` | -0.5267, 0.7476, 1.0059 | 0, 0, 0 | detachable |
| `JerryCan2` | 0.5267, 0.7476, 1.0059 | 0, 0, 0 | detachable |
| `LightBar` | 0, -0.4284, 1.5736 | 0, 0, 0 | detachable |
| `LinkBL` | -0.1400, 1.1500, 0.3410 | -0.9965, 0, -0.0832 | aim and telescope to rear upright |
| `LinkBR` | 0.1400, 1.1500, 0.3410 | 0.9965, 0, -0.0832 | aim and telescope to rear upright |
| `PanelBonnet` | 0, -1.0633, 0.8366 | 0, 0, 0 | detachable |
| `PanelSideL` | -0.6598, -0.0111, 0.6076 | 0, 0, 0 | detachable |
| `PanelSideR` | 0.6598, -0.0111, 0.6076 | 0, 0, 0 | detachable |
| `ShockBodyBL` | -0.4430, 0.9820, 1.0570 | -0.1773, 0.1017, -0.9789 | 0.473 to 0.765 m |
| `ShockBodyBR` | 0.4430, 0.9820, 1.0570 | 0.1773, 0.1017, -0.9789 | 0.473 to 0.765 m |
| `ShockBodyFL` | -0.4220, -1.1500, 0.9220 | -0.2093, 0, -0.9779 | 0.509 to 0.715 m |
| `ShockBodyFR` | 0.4220, -1.1500, 0.9220 | 0.2093, 0, -0.9779 | 0.509 to 0.715 m |
| `ShockShaftBL` | -0.5580, 1.0480, 0.4220 | 0.1773, -0.1017, 0.9789 | 0.473 to 0.765 m |
| `ShockShaftBR` | 0.5580, 1.0480, 0.4220 | -0.1773, -0.1017, 0.9789 | 0.473 to 0.765 m |
| `ShockShaftFL` | -0.5550, -1.1500, 0.3005 | 0.2093, 0, 0.9779 | 0.509 to 0.715 m |
| `ShockShaftFR` | 0.5550, -1.1500, 0.3005 | -0.2093, 0, 0.9779 | 0.509 to 0.715 m |
| `SpareTyre` | 0, 1.2419, 1.2528 | 0, 0, 0 | detachable |
| `SteeringWheel` | -0.3090, -0.3210, 0.9570 | 0, 0.8976, 0.4407 | -450.000 to 450.000° |
| `TieRodFL` | -0.2070, -1.2670, 0.4030 | -0.9981, 0, -0.0623 | aim at steering arm |
| `TieRodFR` | 0.2070, -1.2670, 0.4030 | 0.9981, 0, -0.0623 | aim at steering arm |
| `WheelBL` | -0.8100, 1.1500, 0.3900 | 1.0000, 0, 0 | continuous |
| `WheelBR` | 0.8100, 1.1500, 0.3900 | 1.0000, 0, 0 | continuous |
| `WheelFL` | -0.8100, -1.1500, 0.3900 | 1.0000, 0, 0 | continuous |
| `WheelFR` | 0.8100, -1.1500, 0.3900 | 1.0000, 0, 0 | continuous |

### Sockets

HAND_L and HAND_R are children of SteeringWheel. LIGHT_BAR follows LightBar and FUEL follows JerryCan1. Foot and hand targets are reference points for occupant placement.

| Empty | World position at rest (m) |
| --- | --- |
| `CONTACT_FL` | -0.8100, -1.1500, 0 |
| `CONTACT_BL` | -0.8100, 1.1500, 0 |
| `CONTACT_FR` | 0.8100, -1.1500, 0 |
| `CONTACT_BR` | 0.8100, 1.1500, 0 |
| `LIGHT_L` | -0.4200, -1.4280, 0.6940 |
| `EXHAUST_L` | -0.3920, 1.6080, 0.8560 |
| `LIGHT_R` | 0.4200, -1.4280, 0.6940 |
| `EXHAUST_R` | 0.3920, 1.6080, 0.8560 |
| `LIGHT_BAR` | 0, -0.4850, 1.6020 |
| `SEAT` | -0.3090, 0.1170, 0.6320 |
| `FOOT_L` | -0.4140, -0.5700, 0.4760 |
| `FOOT_R` | -0.2040, -0.5700, 0.4760 |
| `SEAT2` | 0.3090, 0.1170, 0.6320 |
| `FOOT2_L` | 0.2040, -0.5700, 0.4760 |
| `FOOT2_R` | 0.4140, -0.5700, 0.4760 |
| `HAND_L` | -0.4640, -0.3604, 1.0373 |
| `HAND2_L` | 0.1560, -0.3900, 0.8840 |
| `HAND_R` | -0.1540, -0.3604, 1.0373 |
| `HAND2_R` | 0.4620, -0.3900, 0.8840 |
| `ENGINE` | 0, 0.8970, 0.7930 |
| `FUEL` | -0.5200, 0.6460, 1.2480 |

## Materials

All files are 2048 × 2048 PNGs. Chassis uses the main set. RunningGear uses the Gear set, including the spare. BaseColor and Emissive use sRGB. Normal is tangent-space OpenGL +Y. ORM is linear, with occlusion in red, roughness in green and metallic in blue. Colour textures omit baked illumination. The seven running textures are embedded in the GLB.

- `T_Vehicle_Buggy_BaseColor.png`
- `T_Vehicle_Buggy_BaseColor_Burnt.png`
- `T_Vehicle_Buggy_Emissive.png`
- `T_Vehicle_Buggy_Gear_BaseColor.png`
- `T_Vehicle_Buggy_Gear_BaseColor_Burnt.png`
- `T_Vehicle_Buggy_Gear_Normal.png`
- `T_Vehicle_Buggy_Gear_ORM.png`
- `T_Vehicle_Buggy_Gear_ORM_Burnt.png`
- `T_Vehicle_Buggy_Normal.png`
- `T_Vehicle_Buggy_ORM.png`
- `T_Vehicle_Buggy_ORM_Burnt.png`

For the wreck, swap both BaseColor and both ORM textures to their corresponding Burnt files. Keep the normal maps and turn off emission. Use the red regions of the emissive texture for the rear combination lamps. Runtime brake intensity is game-controlled.

## Review and rebuild

[Front](preview_front.png) · [Side](preview_side.png) · [Three-quarter](preview_34.png) · [Detail](preview_close.png) · [Scale](preview_scale.png) · [Seated pair](preview_rider.png) · [30° steering](preview_steer.png) · [Low angle](preview_under.png) · [Suspension extremes](preview_suspension.png) · [Wreck](preview_wreck.png) · [Rear](preview_rear.png) · [Cockpit](preview_cockpit.png)

The first full renders exposed a brace passing through the door skin, a crowded shock tower and tyre dirt concentrated near ground level. The second pass inset the door bracing, cut back the bonnet, added twin shock mounting ears, reservoirs and other fasteners, closed exposed tube ends, connected the rear lower links to the differential saddle, and redistributed tread mud. The pass also differentiated the torn upholstery repairs and strengthened the lens fracture.

The preview scripts import the exported GLB into a fresh Blender scene, evaluate its animation slots and use Cycles. The GIF samples alternate frames at 15 fps with labels. The static and seated mannequins represent 1.8 m adults. The import test compares all 12 suspension endpoints and rest poses to the tables and checks full steering lock. The GLB check verifies triangles, UV area, bounds, pivots, embedded texture pixels, unit scales, action timing and spin. UV packing checks for overlap on each atlas.

Run `python run.py` in this folder to regenerate the asset, validation and renders. Use `python run.py build` for only the model, textures, export and binary checks. The launcher targets local Blender 5.3 Beta and Windows Python with NumPy, SciPy, Pillow, OpenCV and Numba. It writes temporary geometry, layout, render strips and logs locally. The source of the part geometry is `model.py`. See `paint.py`, `export.py`, `studio.py`, `motion.py`, `finish.py` and `verify.py` for the other stages.

## Integration limits

The checks cover Blender and the exported glTF. Unreal import, in-game collisions and physics tuning remain untested. The motion clips demonstrate kinematics. The Wreck trajectory is authored, and the engine vibration is carried by Body. The rigid assembly uses intersecting welded and fastened shells, with some buried surfaces at joints. The grip recesses and cooling perforations are dark insets. The harnesses stay on the seats when the preview occupants are added.
