# Part Kit Meshes — Reused Inventory & New Pieces to Model (`NEW_PIECES.md`)

Coordinate convention for all kit meshes: **metres** (convert ×100 for Unreal cm), `+X` forward (muzzle / vehicle nose), `+Y` right, `+Z` up. Pivot at `[0, 0, 0]` on the part's attach point; vehicle `WheelsOrTracks` kits touch the ground plane at `z = 0`.

## Summary

- **Gun parts**: 94 total — **17 reused** from existing `assets/guns.json` & `data/defs/Things/WeaponParts.json`, **77 new** modular pieces to model.
- **Vehicle parts**: 96 total — **30 reused** from existing `assets/aircraft.json`, `assets/guns.json`, and downloaded Quixel Megascans 3D props, **66 new** modular pieces to model.
- **Existing parent models kept verbatim**: 18 gun defs (`assets/guns.json`) and 7 vehicle defs (`assets/aircraft.json`).

## 1. Existing Meshes Reused Verbatim

### 1a. Reused Gun & WeaponPart Meshes

| Part ID | Slot | Source Asset Path | Game Def / Reference |
| --- | --- | --- | --- |
| `GunRec_BoltAction` | Receiver | `/Game/Rim3D/Generated/Guns/BoltActionRifle/SM_BoltActionRifle_Body` | assets/guns.json |
| `GunRec_ShotgunPump` | Receiver | `/Game/Rim3D/Generated/Guns/Shotgun/SM_ShotgunBody` | assets/guns.json |
| `GunRec_HeavyBox` | Receiver | `/Game/Rim3D/Generated/Guns/Gun_LMG/SM_Gun_LMG_Body` | assets/guns.json |
| `GunRec_RotaryDrive` | Receiver | `/Game/Rim3D/Generated/Guns/Gun_Minigun/SM_Gun_Minigun_Body` | assets/guns.json |
| `GunRec_PistolService` | Receiver | `/Game/Rim3D/Generated/Guns/Pistol/SM_PistolBody` | assets/guns.json |
| `GunHG_PumpRibbed` | Handguard | `/Game/Rim3D/Generated/Guns/Shotgun/SM_ShotgunPump` | assets/guns.json |
| `GunBrl_PistolLong` | Barrel | `/Game/Rim3D/Generated/Buildings/WeaponPart_LongBarrel/SM_WeaponPart_LongBarrel.SM_WeaponPart_LongBarrel` | WeaponPart_LongBarrel |
| `GunBrl_LongPrecision` | Barrel | `/Game/Rim3D/Generated/Buildings/WeaponPart_LongBarrel/SM_WeaponPart_LongBarrel.SM_WeaponPart_LongBarrel` | WeaponPart_LongBarrel |
| `GunBrl_RotaryCluster` | Barrel | `/Game/Rim3D/Generated/Guns/Gun_Minigun/SM_Gun_Minigun_Barrels` | assets/guns.json |
| `GunMuz_Compensator` | Muzzle | `/Game/Rim3D/Generated/Buildings/WeaponPart_Compensator/SM_WeaponPart_Compensator.SM_WeaponPart_Compensator` | WeaponPart_Compensator |
| `GunGrp_HairTriggerGrip` | Grip | `/Game/Rim3D/Generated/Buildings/WeaponPart_HairTrigger/SM_WeaponPart_HairTrigger.SM_WeaponPart_HairTrigger` | WeaponPart_HairTrigger |
| `GunMag_PistolFlush` | Magazine | `/Game/Rim3D/Generated/Guns/Pistol/SM_PistolMagazine` | assets/guns.json |
| `GunMag_PistolExt` | Magazine | `/Game/Rim3D/Generated/Buildings/WeaponPart_ExtendedMagazine/SM_WeaponPart_ExtendedMagazine.SM_WeaponPart_ExtendedMagazine` | WeaponPart_ExtendedMagazine |
| `GunMag_ExtendedBox` | Magazine | `/Game/Rim3D/Generated/Buildings/WeaponPart_ExtendedMagazine/SM_WeaponPart_ExtendedMagazine.SM_WeaponPart_ExtendedMagazine` | WeaponPart_ExtendedMagazine |
| `GunMag_BeltBox` | Magazine | `/Game/Rim3D/Generated/Guns/Gun_LMG/SM_Gun_LMG_AmmoBox` | assets/guns.json |
| `GunOpt_HuntingScope` | Sight | `/Game/Rim3D/Generated/Buildings/WeaponPart_Scope/SM_WeaponPart_Scope.SM_WeaponPart_Scope` | WeaponPart_Scope |
| `GunRail_Bipod` | RailAccessory | `/Game/Rim3D/Generated/Guns/Gun_LMG/SM_Gun_LMG_Bipod` | assets/guns.json |

### 1b. Reused Vehicle, Turret & Megascans 3D Meshes

| Part ID | Slot | Source Asset Path | Reference |
| --- | --- | --- | --- |
| `VehCh_QuadStock` | Chassis | `/Game/Rim3D/Generated/Buildings/Vehicle_QuadBike/SM_Vehicle_QuadBike.SM_Vehicle_QuadBike` | assets/aircraft.json |
| `VehCh_MotoTrail` | Chassis | `/Game/Rim3D/Generated/Buildings/Vehicle_Motorcycle/SM_Vehicle_Motorcycle.SM_Vehicle_Motorcycle` | assets/aircraft.json |
| `VehCh_BuggyTube` | Chassis | `/Game/Rim3D/Generated/Buildings/Vehicle_Buggy/SM_Vehicle_Buggy.SM_Vehicle_Buggy` | assets/aircraft.json |
| `VehCh_Tech4x4` | Chassis | `/Game/Rim3D/Generated/Buildings/Vehicle_Technical/SM_Vehicle_Technical.SM_Vehicle_Technical` | assets/aircraft.json |
| `VehCh_SkyStock` | Chassis | `/Game/Rim3D/Generated/Buildings/Drone_Skyrider/SM_Drone_Skyrider.SM_Drone_Skyrider` | assets/aircraft.json |
| `VehCh_KestrelStock` | Chassis | `/Game/Rim3D/Generated/Buildings/Gunship_Kestrel/SM_Gunship_Kestrel.SM_Gunship_Kestrel` | assets/aircraft.json |
| `VehCh_ShuttleStock` | Chassis | `/Game/Rim3D/Generated/Vehicles/VTOLShuttle` | assets/aircraft.json |
| `VehWhl_QuadStandard` | WheelsOrTracks | `/Game/Rim3D/Generated/Buildings/Vehicle_QuadBike/SM_Vehicle_QuadBike_WheelFL` | assets/aircraft.json |
| `VehWhl_MotoTrail` | WheelsOrTracks | `/Game/Rim3D/Generated/Buildings/Vehicle_Motorcycle/SM_Vehicle_Motorcycle_WheelF` | assets/aircraft.json |
| `VehWhl_BuggyDune` | WheelsOrTracks | `/Game/Rim3D/Generated/Buildings/Vehicle_Buggy/SM_Vehicle_Buggy_WheelFL` | assets/aircraft.json |
| `VehWhl_TechOffroad` | WheelsOrTracks | `/Game/Rim3D/Generated/Buildings/Vehicle_Technical/SM_Vehicle_Technical_WheelFL` | assets/aircraft.json |
| `VehWhl_SkyDuctStock` | WheelsOrTracks | `/Game/Rim3D/Generated/Buildings/Drone_Skyrider/SM_Drone_Skyrider_DuctFL` | assets/aircraft.json |
| `VehWhl_KestrelRings` | WheelsOrTracks | `/Game/Rim3D/Generated/Buildings/Gunship_Kestrel/SM_Gunship_Kestrel_NacelleL` | assets/aircraft.json |
| `VehWhl_ShuttleNacelles` | WheelsOrTracks | `/Game/Rim3D/Generated/Vehicles/VTOLShuttle` | assets/aircraft.json |
| `VehArm_QuadScrap` | ArmourPlates | `/Game/Megascans/Urban/CorrugatedMetalSheet_vb1kfhv` | Megascans `vb1kfhv` |
| `VehArm_BuggyScrapSlats` | ArmourPlates | `/Game/Megascans/Urban/CorrugatedMetalSheet_vb1lafx` | Megascans `vb1lafx` |
| `VehArm_TechScrapCage` | ArmourPlates | `/Game/Megascans/Urban/ModularMetalGuardrail_uh1kaewga` | Megascans `uh1kaewga` |
| `VehCrg_SmallCrate` | RoofRackCargo | `/Game/Megascans/Urban/MilitaryCrate_vlqjdg2` | Megascans `vlqjdg2` |
| `VehCrg_SpareTireRack` | RoofRackCargo | `/Game/Megascans/Urban/WeatheredTire_yc2kdcsqx` | Megascans `yc2kdcsqx` |
| `VehCrg_MilCrates` | RoofRackCargo | `/Game/Megascans/Urban/MilitaryCrate_wlkice0` | Megascans `wlkice0` |
| `VehCrg_TarpedBundle` | RoofRackCargo | `/Game/Megascans/Urban/TarpedCrate_vh3lbfy` | Megascans `vh3lbfy` |
| `VehCrg_FuelDrums` | RoofRackCargo | `/Game/Megascans/Urban/RustyMetalBarrel_ui1maewga` | Megascans `ui1maewga` |
| `VehCrg_SandbagBallast` | RoofRackCargo | `/Game/Megascans/Urban/SandbagStack_ydztabv` | Megascans `ydztabv` |
| `VehWpn_LightPintle` | WeaponMount | `/Game/Rim3D/Generated/Guns/HeavySMG/SM_HeavySMG_Game` | Things `Gun_HeavySMG` |
| `VehWpn_PintleLMG` | WeaponMount | `/Game/Rim3D/Generated/Buildings/Vehicle_Technical/SM_Vehicle_Technical_Turret` | Things `Gun_LMG` |
| `VehWpn_RotaryTurret` | WeaponMount | `/Game/Rim3D/Generated/Guns/Gun_Minigun/SM_Gun_Minigun_Body` | Things `Gun_Minigun` |
| `VehWpn_Autocannon` | WeaponMount | `/Game/Rim3D/Generated/Buildings/Gunship_Kestrel/SM_Gunship_Kestrel_ChinTurret` | Things `Gun_AutocannonTurret` |
| `VehWpn_RocketPod` | WeaponMount | `/Game/Rim3D/Generated/Guns/TripleRocketLauncher/SM_TripleRocketLauncher_Game` | Things `Gun_TripleRocketLauncher` |
| `VehWpn_SkyTwinNose` | WeaponMount | `/Game/Rim3D/Generated/Buildings/Drone_Skyrider/SM_Drone_Skyrider_Turret` | Things `Gun_Minigun` |
| `VehBar_SpikedPlow` | BullBars | `/Game/Megascans/Urban/ModularMetalGuardrail_uh1kbcxga` | Megascans `uh1kbcxga` |

## 2. New Gun Pieces to Model (Kit Scale & Sockets)

One brief line per piece. Sizes are `L × W × H` in cm (kit scale, `+X` forward). Sockets are local `(x, y, z)` in metres relative to part pivot.

### Gun Receivers (13)

- **`GunRec_Stamped`** (24.0×4.9×8.4 cm, attach `root`, sockets: `handguard` (0.162, 0.000, 0.044); `stock` (-0.082, 0.000, 0.042); `grip` (-0.038, 0.000, -0.002); `magazine` (0.100, 0.000, -0.002); `sight` (0.040, 0.000, 0.086)) — stamped steel receiver for RifleAssault/SMG/Shotgun (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_Milled`** (24.8×5.1×8.8 cm, attach `root`, sockets: `handguard` (0.170, 0.000, 0.046); `stock` (-0.082, 0.000, 0.044); `grip` (-0.038, 0.000, -0.002); `magazine` (0.108, 0.000, -0.002); `sight` (0.044, 0.000, 0.090)) — milled billet receiver for RifleAssault/RifleBolt/SMG/Shotgun (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_ScrapWelded`** (23.6×5.3×8.8 cm, attach `root`, sockets: `handguard` (0.158, 0.000, 0.046); `stock` (-0.082, 0.000, 0.044); `grip` (-0.038, 0.000, -0.002); `magazine` (0.096, 0.000, -0.002); `sight` (0.038, 0.000, 0.090)) — welded scrap receiver for RifleAssault/SMG/Shotgun/RifleBolt/Launcher (Neolithic styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_AlloyLight`** (23.5×4.5×8.0 cm, attach `root`, sockets: `handguard` (0.157, 0.000, 0.042); `stock` (-0.082, 0.000, 0.040); `grip` (-0.038, 0.000, -0.002); `magazine` (0.095, 0.000, -0.002); `sight` (0.037, 0.000, 0.082)) — lightweight alloy receiver for RifleAssault/SMG/RifleBolt (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_ChargeCore`** (25.5×5.5×9.4 cm, attach `root`, sockets: `handguard` (0.177, 0.000, 0.049); `stock` (-0.082, 0.000, 0.047); `grip` (-0.038, 0.000, -0.002); `magazine` (0.115, 0.000, -0.002); `sight` (0.048, 0.000, 0.096)) — pulse capacitor chassis for Charge/Shotgun/RifleAssault (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_ConcordMonolith`** (25.2×4.9×8.8 cm, attach `root`, sockets: `handguard` (0.174, 0.000, 0.046); `stock` (-0.082, 0.000, 0.044); `grip` (-0.038, 0.000, -0.002); `magazine` (0.112, 0.000, -0.002); `sight` (0.046, 0.000, 0.090)) — Concord fluted vantium chassis for Charge/RifleAssault/RifleBolt/SMG (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_LauncherBreech`** (24.0×7.0×10.5 cm, attach `root`, sockets: `handguard` (0.162, 0.000, 0.055); `stock` (-0.082, 0.000, 0.052); `grip` (-0.038, 0.000, -0.002); `magazine` (0.100, 0.000, -0.002); `sight` (0.040, 0.000, 0.107)) — break-action ordnance breech for Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_LauncherRotary`** (26.0×8.2×11.8 cm, attach `root`, sockets: `handguard` (0.182, 0.000, 0.061); `stock` (-0.082, 0.000, 0.059); `grip` (-0.038, 0.000, -0.002); `magazine` (0.120, 0.000, -0.002); `sight` (0.050, 0.000, 0.120)) — indexed drum-breech receiver for Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_PistolCompact`** (12.8×2.8×4.1 cm, attach `root`, sockets: `barrel` (0.117, 0.000, 0.031); `grip` (-0.015, 0.000, -0.002); `magazine` (0.036, 0.000, -0.002); `sight` (0.041, 0.000, 0.053); `rail_bottom` (0.087, 0.000, 0.004)) — compact alloy slide for SidearmPistol (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_PistolMatch`** (16.5×3.4×4.8 cm, attach `root`, sockets: `barrel` (0.150, 0.000, 0.036); `grip` (-0.015, 0.000, -0.002); `magazine` (0.036, 0.000, -0.002); `sight` (0.053, 0.000, 0.061); `rail_bottom` (0.112, 0.000, 0.004)) — long-slide competition frame for SidearmPistol (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_RevolverService`** (13.4×3.4×8.4 cm, attach `root`, sockets: `barrel` (0.102, 0.000, 0.060); `grip` (-0.022, 0.000, -0.002); `magazine` (0.042, 0.000, 0.043); `sight` (0.038, 0.000, 0.088); `rail_bottom` (0.076, 0.000, -0.002)) — solid-frame wheelgun chassis for SidearmRevolver (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_RevolverHeavy`** (13.9×3.8×8.8 cm, attach `root`, sockets: `barrel` (0.106, 0.000, 0.063); `grip` (-0.022, 0.000, -0.002); `magazine` (0.042, 0.000, 0.045); `sight` (0.038, 0.000, 0.092); `rail_bottom` (0.080, 0.000, -0.002)) — heavy bull-frame revolver chassis for SidearmRevolver (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRec_RevolverSalvage`** (13.1×3.6×8.2 cm, attach `root`, sockets: `barrel` (0.099, 0.000, 0.059); `grip` (-0.022, 0.000, -0.002); `magazine` (0.042, 0.000, 0.042); `sight` (0.038, 0.000, 0.086); `rail_bottom` (0.075, 0.000, -0.002)) — crude break-top frame for SidearmRevolver (Neolithic styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.

### Gun Handguards (8)

- **`GunHG_WoodClassic`** (21.0×4.4×5.4 cm, attach `handguard`, sockets: `barrel` (0.212, 0.000, 0.012)) — oiled wood forend for RifleAssault/RifleBolt/Shotgun/SMG (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunHG_CompactStub`** (13.0×4.2×6.1 cm, attach `handguard`, sockets: `barrel` (0.132, 0.000, 0.012); `rail_bottom` (0.073, 0.000, -0.039); `rail_side` (0.094, 0.025, -0.006)) — stubby polymer forend for SMG/Shotgun/RifleAssault/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunHG_VentedSteel`** (23.0×4.8×6.4 cm, attach `handguard`, sockets: `barrel` (0.232, 0.000, 0.012); `rail_bottom` (0.129, 0.000, -0.042); `rail_side` (0.166, 0.028, -0.006)) — perforated steel shroud for RifleAssault/SMG/Shotgun/HeavyAuto/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunHG_QuadRail`** (24.0×4.8×6.5 cm, attach `handguard`, sockets: `barrel` (0.242, 0.000, 0.012); `rail_bottom` (0.134, 0.000, -0.043); `rail_side` (0.173, 0.028, -0.006)) — machined quad-rail handguard for RifleAssault/SMG/RifleBolt/Shotgun/Charge (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunHG_FreeFloat`** (27.0×4.4×6.3 cm, attach `handguard`, sockets: `barrel` (0.272, 0.000, 0.012); `rail_bottom` (0.151, 0.000, -0.041); `rail_side` (0.194, 0.026, -0.006)) — free-float precision tube for RifleBolt/RifleAssault/Charge (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunHG_ScrapWrap`** (18.0×4.8×5.5 cm, attach `handguard`, sockets: `barrel` (0.182, 0.000, 0.012)) — cord-wrapped scrap guard for RifleAssault/SMG/Shotgun/RifleBolt/Launcher (Neolithic styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunHG_HeavyHeatshield`** (26.0×6.6×7.6 cm, attach `handguard`, sockets: `barrel` (0.262, 0.000, 0.012); `rail_bottom` (0.146, 0.000, -0.052); `rail_side` (0.187, 0.037, -0.006)) — heavy ventilated barrel jacket for HeavyAuto/Launcher/Shotgun (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunHG_ConcordShroud`** (25.0×4.8×6.6 cm, attach `handguard`, sockets: `barrel` (0.252, 0.000, 0.012); `rail_bottom` (0.140, 0.000, -0.044); `rail_side` (0.180, 0.028, -0.006)) — Concord composite magnetic shroud for Charge/RifleAssault/RifleBolt/Shotgun (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.

### Gun Barrels (12)

- **`GunBrl_Snub`** (5.5×2.2×2.2 cm, attach `barrel`, sockets: `muzzle` (0.057, 0.000, 0.000)) — snub barrel for SidearmRevolver/SidearmPistol (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_PistolStandard`** (9.5×2.4×2.4 cm, attach `barrel`, sockets: `muzzle` (0.097, 0.000, 0.000)) — standard service barrel for SidearmRevolver/SidearmPistol (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_RevolverRib`** (13.5×3.2×3.2 cm, attach `barrel`, sockets: `muzzle` (0.137, 0.000, 0.000)) — vent-rib bull barrel for SidearmRevolver (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_CarbineShort`** (12.0×2.8×2.8 cm, attach `barrel`, sockets: `muzzle` (0.122, 0.000, 0.000)) — chopped carbine barrel for SMG/Shotgun/RifleAssault/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_StandardRifle`** (22.0×2.8×2.8 cm, attach `barrel`, sockets: `muzzle` (0.222, 0.000, 0.000)) — standard rifled barrel for SMG/Shotgun/RifleAssault/RifleBolt/HeavyAuto (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_HeavyFluted`** (31.0×4.0×4.0 cm, attach `barrel`, sockets: `muzzle` (0.312, 0.000, 0.000)) — heavy fluted bull barrel for RifleBolt/RifleAssault/HeavyAuto (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_PulseRails`** (26.0×4.0×4.0 cm, attach `barrel`, sockets: `muzzle` (0.262, 0.000, 0.000)) — twin magnetic pulse rails for Charge/Shotgun/RifleAssault (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_PulseCompact`** (16.5×3.6×3.6 cm, attach `barrel`, sockets: `muzzle` (0.167, 0.000, 0.000)) — compact carbine pulse rails for Charge/SMG (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_PulseLance`** (35.5×4.4×4.4 cm, attach `barrel`, sockets: `muzzle` (0.357, 0.000, 0.000)) — extended capacitor accelerator barrel for Charge/RifleBolt (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_SMGPorted`** (17.5×3.6×3.6 cm, attach `barrel`, sockets: `muzzle` (0.177, 0.000, 0.000)) — ported shrouded SMG barrel for SMG (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_OrdnanceTube`** (21.0×6.4×6.4 cm, attach `barrel`, sockets: `muzzle` (0.212, 0.000, 0.000)) — smoothbore 40mm launch tube for Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunBrl_OrdnanceLong`** (30.0×6.8×6.8 cm, attach `barrel`, sockets: `muzzle` (0.302, 0.000, 0.000)) — extended rifled launch tube for Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.

### Gun Muzzles (7)

- **`GunMuz_BareCrown`** (1.5×2.6×2.6 cm, attach `muzzle`, sockets: none) — bare recessed crown for SidearmRevolver/SidearmPistol/SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Neolithic styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMuz_FlashHider`** (5.5×3.0×3.0 cm, attach `muzzle`, sockets: none) — three-prong flash hider for SidearmPistol/SMG/RifleAssault/RifleBolt/HeavyAuto/Charge (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMuz_HeavyBrake`** (7.5×4.4×4.4 cm, attach `muzzle`, sockets: none) — baffled tank muzzle brake for RifleBolt/RifleAssault/HeavyAuto/Shotgun (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMuz_Suppressor`** (15.5×4.2×4.2 cm, attach `muzzle`, sockets: none) — baffled suppressor can for SidearmPistol/SMG/RifleAssault/RifleBolt (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMuz_ShotgunChoke`** (6.0×4.4×4.4 cm, attach `muzzle`, sockets: none) — tightened duckbill choke for Shotgun (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMuz_ScrapBaffle`** (6.5×4.8×4.8 cm, attach `muzzle`, sockets: none) — welded pipe baffle for SMG/Shotgun/RifleAssault/HeavyAuto/Launcher (Neolithic styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMuz_FocusCoil`** (8.5×5.2×5.2 cm, attach `muzzle`, sockets: none) — magnetic focusing collar for Charge/Launcher (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.

### Gun Stocks (8)

- **`GunStk_WoodFull`** (24.0×4.2×9.7 cm, attach `stock`, sockets: none) — carved walnut buttstock for RifleAssault/RifleBolt/Shotgun/SMG/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunStk_WireFolder`** (19.5×3.3×6.2 cm, attach `stock`, sockets: none) — folding wire stock for SMG/Shotgun/RifleAssault/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunStk_PolyCollapsible`** (22.0×4.2×9.2 cm, attach `stock`, sockets: none) — adjustable polymer stock for RifleAssault/SMG/Shotgun/Charge/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunStk_MarksmanCheek`** (25.5×4.6×11.6 cm, attach `stock`, sockets: none) — adjustable cheek-rest precision stock for RifleBolt/RifleAssault/Charge (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunStk_HeavyPad`** (25.0×5.4×11.9 cm, attach `stock`, sockets: none) — cushioned heavy support stock for HeavyAuto/Shotgun/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunStk_ScrapStub`** (11.0×4.0×7.8 cm, attach `stock`, sockets: none) — sawed-off scrap brace for SMG/Shotgun/RifleAssault/Launcher/RifleBolt (Neolithic styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunStk_SkeletonAlloy`** (22.5×3.7×8.6 cm, attach `stock`, sockets: none) — skeletonized alloy stock for RifleAssault/SMG/Charge/RifleBolt (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunStk_SpadeGrip`** (16.0×8.5×12.8 cm, attach `stock`, sockets: none) — twin spade buffer assembly for HeavyAuto (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.

### Gun Grips (6)

- **`GunGrp_WoodCheckered`** (4.4×3.0×9.8 cm, attach `grip`, sockets: none) — checkered hardwood grip for SidearmRevolver/SidearmPistol/SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunGrp_PolymerErgo`** (4.4×3.0×10.2 cm, attach `grip`, sockets: none) — ergonomic polymer grip for SidearmRevolver/SidearmPistol/SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunGrp_RubberRibbed`** (4.4×3.0×10.4 cm, attach `grip`, sockets: none) — ribbed rubber overmold grip for SidearmRevolver/SidearmPistol/SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunGrp_CordWrap`** (4.4×3.0×9.6 cm, attach `grip`, sockets: none) — cord-wrapped scrap grip for SidearmRevolver/SidearmPistol/SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Neolithic styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunGrp_TargetPalm`** (4.4×3.0×11.2 cm, attach `grip`, sockets: none) — palm-shelf match grip for SidearmRevolver/SidearmPistol/RifleBolt/Charge (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunGrp_ConcordInlaid`** (4.4×3.0×10.5 cm, attach `grip`, sockets: none) — Concord gilded composite grip for SidearmRevolver/SidearmPistol/SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.

### Gun Magazines (10)

- **`GunMag_CylSix`** (4.4×3.8×3.8 cm, attach `magazine`, sockets: none) — six-shot fluted cylinder for SidearmRevolver (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMag_CylSpeed`** (4.4×4.0×4.0 cm, attach `magazine`, sockets: none) — moon-clip speed cylinder for SidearmRevolver (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMag_CylEight`** (4.6×4.6×4.6 cm, attach `magazine`, sockets: none) — oversized eight-shot cylinder for SidearmRevolver (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMag_PistolCompact`** (3.0×2.0×7.0 cm, attach `magazine`, sockets: none) — sub-compact polymer mag for SidearmPistol (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMag_CompactBox`** (5.8×2.6×10.8 cm, attach `magazine`, sockets: none) — flush patrol box mag for RifleAssault/RifleBolt/SMG/Shotgun (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMag_CurvedStandard`** (6.2×2.8×16.8 cm, attach `magazine`, sockets: none) — standard curved magazine for RifleAssault/SMG/Shotgun/RifleBolt (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMag_Drum`** (9.2×13.6×13.6 cm, attach `magazine`, sockets: none) — high-capacity drum magazine for RifleAssault/SMG/Shotgun/HeavyAuto (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMag_ChargeCell`** (6.4×3.4×10.8 cm, attach `magazine`, sockets: none) — standard pulse power cell for Charge/Launcher/Shotgun (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMag_ChargeOvercap`** (7.2×4.4×15.2 cm, attach `magazine`, sockets: none) — twin-bank capacitor cartridge for Charge (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunMag_SingleBreech`** (6.8×5.2×6.0 cm, attach `magazine`, sockets: none) — single-shell breech block for Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.

### Gun Sights (7)

- **`GunOpt_IronNotch`** (2.8×1.6×2.0 cm, attach `sight`, sockets: none) — open iron notch sights for SidearmRevolver/SidearmPistol/SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Neolithic styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunOpt_GhostRing`** (3.4×2.2×2.6 cm, attach `sight`, sockets: none) — aperture ghost-ring sight for SidearmRevolver/SidearmPistol/SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunOpt_ReflexDot`** (4.8×2.8×3.4 cm, attach `sight`, sockets: none) — compact reflex red-dot for SidearmRevolver/SidearmPistol/SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunOpt_HoloSight`** (7.2×3.8×4.6 cm, attach `sight`, sockets: none) — hooded holographic sight for SMG/Shotgun/RifleAssault/HeavyAuto/Charge/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunOpt_Prism2x`** (11.5×4.4×5.0 cm, attach `sight`, sockets: none) — armoured 2x prism optic for RifleAssault/RifleBolt/HeavyAuto/Charge/SMG (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunOpt_LongRangeVar`** (24.0×5.2×6.1 cm, attach `sight`, sockets: none) — variable long-range sniper optic for RifleBolt/Charge (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunOpt_SmartLink`** (8.8×3.8×4.4 cm, attach `sight`, sockets: none) — Concord smart-link HUD optic for Charge/RifleAssault/RifleBolt/SMG/SidearmPistol (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.

### Gun RailAccessorys (6)

- **`GunRail_TacLight`** (7.2×2.8×2.8 cm, attach `rail_bottom`, sockets: none) — underbarrel tactical lamp for SidearmRevolver/SidearmPistol/SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRail_LaserModule`** (6.8×2.8×2.6 cm, attach `rail_side`, sockets: none) — side-mount targeting laser for SMG/Shotgun/RifleBolt/RifleAssault/HeavyAuto/Charge/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRail_PistolLaser`** (4.6×2.2×2.2 cm, attach `rail_bottom`, sockets: none) — compact under-rail laser for SidearmRevolver/SidearmPistol (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRail_AngledGrip`** (8.4×2.8×4.2 cm, attach `rail_bottom`, sockets: none) — angled polymer foregrip for SMG/Shotgun/RifleAssault/Charge/Launcher (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRail_VertGrip`** (3.6×3.6×10.4 cm, attach `rail_bottom`, sockets: none) — vertical broomhandle foregrip for SMG/Shotgun/RifleAssault/HeavyAuto/Charge (Industrial styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.
- **`GunRail_ThermalPod`** (8.4×3.8×3.6 cm, attach `rail_side`, sockets: none) — Concord rangefinder & thermal pod for RifleBolt/RifleAssault/Charge/HeavyAuto (Spacer styling); clean UV0 for `M_PartKitPBR` metal/wood/wear layering.

## 3. New Vehicle Pieces to Model (Kit Scale & Sockets)

One brief line per piece. Sizes are `L × W × H` in metres (kit scale, `+X` nose, `+Z` up, grounded at `z = 0`). Sockets are local `(x, y, z)` in metres.

### Vehicle Chassis (10)

- **`VehCh_QuadLifted`** (1.66×0.64×0.36 m, attach `root`, sockets: `body_panels` (0.000, 0.000, 0.720); `wheels_tracks` (0.000, 0.000, 0.000); `armour_plates` (0.000, 0.000, 0.790); `roof_cargo` (-0.580, 0.000, 0.970); `weapon_mount` (0.540, 0.000, 1.090); `lights` (0.840, 0.000, 0.870); `bull_bars` (0.860, 0.000, 0.570)) — lifted long-travel quad frame for QuadBike (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCh_QuadHeavy`** (1.66×0.64×0.36 m, attach `root`, sockets: `body_panels` (0.000, 0.000, 0.650); `wheels_tracks` (0.000, 0.000, 0.000); `armour_plates` (0.000, 0.000, 0.720); `roof_cargo` (-0.580, 0.000, 0.900); `weapon_mount` (0.540, 0.000, 1.020); `lights` (0.840, 0.000, 0.800); `bull_bars` (0.860, 0.000, 0.500)) — welded heavy-duty quad frame for QuadBike (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCh_MotoOutrider`** (0.70×0.36×0.46 m, attach `root`, sockets: `body_panels` (0.000, 0.000, 0.740); `wheels_tracks` (0.000, 0.000, 0.000); `armour_plates` (0.000, 0.000, 0.480); `roof_cargo` (-0.440, 0.000, 1.060); `weapon_mount` (0.240, 0.000, 1.100); `lights` (0.560, 0.000, 0.940); `bull_bars` (0.580, 0.000, 0.740)) — stretched desert outrider frame for Motorcycle (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCh_BuggyReinforced`** (2.76×1.12×0.56 m, attach `root`, sockets: `body_panels` (0.000, 0.000, 0.700); `wheels_tracks` (0.000, 0.000, 0.000); `armour_plates` (0.000, 0.000, 0.780); `roof_cargo` (-1.060, 0.000, 0.940); `weapon_mount` (-0.080, 0.000, 1.600); `lights` (1.400, 0.000, 0.860); `bull_bars` (1.420, 0.000, 0.520)) — gusseted heavy rail chassis for Buggy (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCh_BuggyConcord`** (2.76×1.12×0.56 m, attach `root`, sockets: `body_panels` (0.000, 0.000, 0.700); `wheels_tracks` (0.000, 0.000, 0.000); `armour_plates` (0.000, 0.000, 0.780); `roof_cargo` (-1.060, 0.000, 0.940); `weapon_mount` (-0.080, 0.000, 1.600); `lights` (1.400, 0.000, 0.860); `bull_bars` (1.420, 0.000, 0.520)) — Concord lightweight vantium chassis for Buggy (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCh_TechHeavy`** (4.56×1.22×0.36 m, attach `root`, sockets: `body_panels` (0.000, 0.000, 0.820); `wheels_tracks` (0.000, 0.000, 0.000); `armour_plates` (0.000, 0.000, 1.000); `roof_cargo` (0.350, 0.000, 2.020); `weapon_mount` (-1.220, 0.000, 1.440); `lights` (2.300, 0.000, 1.060); `bull_bars` (2.320, 0.000, 0.660)) — reinforced six-leaf suspension frame for Technical (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCh_TechConcord`** (4.56×1.22×0.36 m, attach `root`, sockets: `body_panels` (0.000, 0.000, 0.820); `wheels_tracks` (0.000, 0.000, 0.000); `armour_plates` (0.000, 0.000, 1.000); `roof_cargo` (0.350, 0.000, 2.020); `weapon_mount` (-1.220, 0.000, 1.440); `lights` (2.300, 0.000, 1.060); `bull_bars` (2.320, 0.000, 0.660)) — Concord armoured carrier chassis for Technical (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCh_SkyArmored`** (2.10×0.72×0.63 m, attach `root`, sockets: `body_panels` (0.000, 0.000, 0.750); `wheels_tracks` (0.000, 0.000, 0.000); `armour_plates` (0.000, 0.000, 0.780); `roof_cargo` (-0.640, 0.000, 1.030); `weapon_mount` (1.120, 0.000, 0.540); `lights` (1.080, 0.000, 0.880); `bull_bars` (1.100, 0.000, 0.240)) — armoured gun-drone spine for Skyrider (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCh_KestrelHeavy`** (11.20×2.40×2.25 m, attach `root`, sockets: `body_panels` (0.400, 0.000, 2.420); `wheels_tracks` (0.000, 0.000, 0.000); `armour_plates` (0.400, 0.000, 1.650); `roof_cargo` (-1.400, 0.000, 3.120); `weapon_mount` (5.400, 0.000, 1.000); `lights` (5.250, 0.000, 2.250); `bull_bars` (5.300, 0.000, 1.700)) — reinforced assault fuselage for Gunship (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCh_ShuttleConcord`** (10.40×3.40×1.90 m, attach `root`, sockets: `body_panels` (-0.300, 0.000, 2.820); `wheels_tracks` (0.000, 0.000, 0.000); `armour_plates` (0.000, 0.000, 1.850); `roof_cargo` (-0.800, 0.000, 3.650); `weapon_mount` (5.400, 0.000, 1.200); `lights` (5.350, 0.000, 2.550); `bull_bars` (5.400, 0.000, 1.850)) — Concord Palatine courier hull for Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.

### Vehicle BodyPanels (17)

- **`VehBody_QuadStock`** (1.56×0.62×0.29 m, attach `body_panels`, sockets: none) — moulded ATV cowling for QuadBike (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_QuadStripped`** (1.34×0.50×0.22 m, attach `body_panels`, sockets: none) — stripped scout fenders for QuadBike (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_QuadScrap`** (1.60×0.64×0.24 m, attach `body_panels`, sockets: none) — bolted scrap-sheet fairing for QuadBike (Neolithic styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_MotoTrail`** (0.87×0.34×0.22 m, attach `body_panels`, sockets: none) — stripped trail tank & seat for Motorcycle (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_MotoFairing`** (0.98×0.38×0.30 m, attach `body_panels`, sockets: none) — aerodynamic Concord nose fairing for Motorcycle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_BuggyOpenCage`** (1.88×1.06×0.86 m, attach `body_panels`, sockets: none) — open sand-rail roll cage for Buggy (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_BuggyFlared`** (1.91×1.14×0.88 m, attach `body_panels`, sockets: none) — flared composite desert body for Buggy (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_BuggyScrap`** (1.85×1.12×0.86 m, attach `body_panels`, sockets: none) — welded scrap-metal buggy cab for Buggy (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_TechCab`** (4.47×1.26×1.16 m, attach `body_panels`, sockets: none) — utility 4x4 cab & open steel bed for Technical (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_TechArmouredCab`** (4.50×1.30×1.16 m, attach `body_panels`, sockets: none) — up-armoured welded cab & high bed walls for Technical (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_TechFlatbed`** (4.49×1.24×1.14 m, attach `body_panels`, sockets: none) — stripped heavy logistics flatbed for Technical (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_SkyCowling`** (1.85×0.68×0.31 m, attach `body_panels`, sockets: none) — aerodynamic saddle fairing for Skyrider (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_SkyRecon`** (1.70×0.58×0.27 m, attach `body_panels`, sockets: none) — stripped recon canopy fairing for Skyrider (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_KestrelDorsal`** (7.60×2.10×0.62 m, attach `body_panels`, sockets: none) — armoured cockpit & dorsal spine for Gunship (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_KestrelStealth`** (7.70×2.04×0.58 m, attach `body_panels`, sockets: none) — faceted low-observable cowling for Gunship (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_ShuttleDorsal`** (8.20×3.00×0.74 m, attach `body_panels`, sockets: none) — pressurized cabin fairing & spine for Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBody_ShuttleCargoShell`** (8.50×3.16×0.78 m, attach `body_panels`, sockets: none) — expanded freight fuselage spine for Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.

### Vehicle WheelsOrTracks (11)

- **`VehWhl_QuadMudBogger`** (1.98×1.28×0.70 m, attach `wheels_tracks`, sockets: none) — oversized tropical mud-boggers for QuadBike (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWhl_QuadTracks`** (1.73×1.26×0.64 m, attach `wheels_tracks`, sockets: none) — bolt-on winter/mud track pods for QuadBike (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWhl_MotoFat`** (2.22×0.20×0.72 m, attach `wheels_tracks`, sockets: none) — wide-tread sand tires for Motorcycle (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWhl_MotoRunFlat`** (2.20×0.16×0.70 m, attach `wheels_tracks`, sockets: none) — armoured airless mesh wheels for Motorcycle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWhl_BuggyPaddle`** (3.14×2.09×0.84 m, attach `wheels_tracks`, sockets: none) — heavy mud & sand paddle tires for Buggy (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWhl_BuggyTracked`** (2.86×2.08×0.80 m, attach `wheels_tracks`, sockets: none) — caterpillar crawler tracks for Buggy (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWhl_TechRunFlat`** (3.90×2.27×0.90 m, attach `wheels_tracks`, sockets: none) — armoured beadlock run-flats for Technical (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWhl_TechHalfTrack`** (3.62×2.28×0.88 m, attach `wheels_tracks`, sockets: none) — rear half-track bogie conversion for Technical (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWhl_SkyTurboDuct`** (2.56×2.56×0.68 m, attach `wheels_tracks`, sockets: none) — high-bypass turbo-duct pods for Skyrider (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWhl_KestrelArmoredRings`** (5.90×11.86×2.19 m, attach `wheels_tracks`, sockets: none) — shrouded heavy-lift fan rings for Gunship (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWhl_ShuttleLongRange`** (7.90×6.34×2.97 m, attach `wheels_tracks`, sockets: none) — extended high-impulse nacelles for Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.

### Vehicle ArmourPlates (9)

- **`VehArm_QuadPlate`** (0.46×0.78×0.24 m, attach `armour_plates`, sockets: none) — angled steel knee-plates for QuadBike (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehArm_MotoPlates`** (0.48×0.49×0.24 m, attach `armour_plates`, sockets: none) — welded engine-guard plates for Motorcycle (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehArm_BuggySteelSkirts`** (1.26×1.29×0.42 m, attach `armour_plates`, sockets: none) — bolted steel side skirts for Buggy (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehArm_BuggyCeramic`** (1.26×1.29×0.42 m, attach `armour_plates`, sockets: none) — Concord composite side ERA for Buggy (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehArm_TechSteelPlate`** (1.80×1.48×0.56 m, attach `armour_plates`, sockets: none) — bolted ballistic steel skirts for Technical (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehArm_TechCeramic`** (1.80×1.48×0.56 m, attach `armour_plates`, sockets: none) — Concord reactive ceramic plating for Technical (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehArm_SkyCheeks`** (0.88×0.85×0.24 m, attach `armour_plates`, sockets: none) — ballistic rider cheek-plates for Skyrider (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehArm_KestrelBelly`** (3.20×2.68×0.96 m, attach `armour_plates`, sockets: none) — titanium cockpit cheek-armour for Gunship (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehArm_ShuttleHullPlate`** (4.60×3.74×1.10 m, attach `armour_plates`, sockets: none) — layered vantium hull belts for Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.

### Vehicle RoofRackCargo (4)

- **`VehCrg_FuelCans`** (0.30×0.38×0.30 m, attach `roof_cargo`, sockets: none) — twin chemfuel jerry cans for QuadBike/Motorcycle/Skyrider (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCrg_AmmoLocker`** (0.76×0.62×0.30 m, attach `roof_cargo`, sockets: none) — Concord sealed munitions pod for Buggy/Technical/Skyrider (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCrg_AircraftPod`** (3.20×1.40×0.60 m, attach `roof_cargo`, sockets: none) — dorsal avionics & supply pod for Gunship/Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehCrg_ShuttleDropRack`** (4.20×1.80×0.68 m, attach `roof_cargo`, sockets: none) — external orbital cargo rails for Shuttle/Gunship (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.

### Vehicle WeaponMount (2)

- **`VehWpn_ChargeTurret`** (1.14×0.30×0.63 m, attach `weapon_mount`, sockets: none) — Concord auto-charge pulse turret for Technical/Buggy/Skyrider/Gunship/Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehWpn_ShuttleNosePod`** (1.24×0.56×0.36 m, attach `weapon_mount`, sockets: none) — retractable defence pulse pod for Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.

### Vehicle Lights (7)

- **`VehLgt_StockHalogen`** (0.06×0.58×0.10 m, attach `lights`, sockets: none) — twin halogen headlamps for QuadBike/Buggy/Technical/Skyrider (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehLgt_MotoSingle`** (0.10×0.18×0.18 m, attach `lights`, sockets: none) — caged round trail headlamp for Motorcycle (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehLgt_MotoDual`** (0.10×0.31×0.13 m, attach `lights`, sockets: none) — twin rally spotlamps for Motorcycle (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehLgt_LedBar`** (0.08×0.56×0.09 m, attach `lights`, sockets: none) — high-output LED flood bar for QuadBike/Buggy/Technical/Skyrider (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehLgt_BlackoutSlits`** (0.08×0.64×0.11 m, attach `lights`, sockets: none) — armoured blackout slit-lamps for QuadBike/Buggy/Technical (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehLgt_AircraftBeacons`** (0.22×1.46×0.22 m, attach `lights`, sockets: none) — landing flood & strobe array for Gunship/Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehLgt_ConcordBeacon`** (0.12×0.62×0.12 m, attach `lights`, sockets: none) — Concord optic searchlight bar for Buggy/Technical/Skyrider/Gunship/Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.

### Vehicle BullBars (6)

- **`VehBar_QuadBrush`** (0.14×0.72×0.22 m, attach `bull_bars`, sockets: none) — tubular brush bumper for QuadBike (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBar_MotoGuard`** (0.12×0.34×0.20 m, attach `bull_bars`, sockets: none) — fork brush guard for Motorcycle (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBar_TubularGuard`** (0.24×1.24×0.34 m, attach `bull_bars`, sockets: none) — tubular steel brush bar for Buggy/Technical (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBar_WinchBumper`** (0.31×1.32×0.38 m, attach `bull_bars`, sockets: none) — recovery winch bull bar for Buggy/Technical (Industrial styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBar_SkyGuard`** (0.18×0.62×0.14 m, attach `bull_bars`, sockets: none) — nose sensor & impact hoop for Skyrider (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
- **`VehBar_AircraftSensor`** (0.72×0.68×0.42 m, attach `bull_bars`, sockets: none) — electro-optical nose sensor boom for Gunship/Shuttle (Spacer styling); clean UV0 for `M_PartKitPBR` livery/wear/mud layering.
