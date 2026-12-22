# Integration Guide — `colony::partkits` into ColonySim & Unreal

This document describes exactly how the standalone `colony::partkits` library (`PartKit.h`, `PartKit.cpp`) and its data files (`PartKitRules.json`, `PartKitTextures.json`) plug into CRASHLANDED's sim (`game/Plugins/ColonySim`) and Unreal client (`game/Source/Rim3D`), keeping every existing gun and vehicle def untouched.

---

## 1. File placement in the game repo

| Job artifact | Destination in `/home/user/rim3d` |
| --- | --- |
| `out/code/PartKit.h` | `game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/PartKit.h` |
| `out/code/PartKit.cpp` | `game/Plugins/ColonySim/Source/ColonySim/Private/PartKit.cpp` |
| `out/code/tests.cpp` | `game/Plugins/ColonySim/Tests/PartKitTests.cpp` (drop `DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN` and read via `COLONY_DATA_DIR`) |
| `out/data/PartKitRules.json` | `data/defs/Rules/PartKitRules.json` |
| `out/data/PartKitTextures.json` | `assets/partkit_textures.json` (copied to `data/defs/Rules/PartKitTextures.json` or loaded by path alongside rules) |

`PartKit.cpp` already compiles with ColonySim's exact flags (`-std=c++20 -Wall -Wextra -Wpedantic -Wshadow -Werror -fno-exceptions -fno-rtti`), uses `COLONY_API`, `colony::Rng`, `colony::splitMix64`, `#define JSON_NOEXCEPTION` before `nlohmann/json.hpp`, and prefixes every anonymous-namespace helper with `partKit` so Unreal's unity build has zero symbol collisions.

---

## 2. Load-time child def generation (`Defs.cpp` / `DefDatabase::loadDirectory`)

Every existing gun (`Weapons.json`, `WeaponsMore.json`, `Batch16.json`) and vehicle (`Aircraft.json`, `Batch19.json`, `Batch21.json`) stays untouched. Variants are registered as **children** (`"parent": "<BaseDefName>"`) inside `DefDatabase::build` right before inheritance resolution:

1. In `game/Plugins/ColonySim/Source/ColonySim/Private/Defs.cpp`:
   - In `DefDatabase::loadDirectory(dataRoot, out, errors)`:
     - Check if `<dataRoot>/defs/Rules/PartKitRules.json` and `<dataRoot>/defs/Rules/PartKitTextures.json` exist.
     - Call `colony::partkits::loadCatalog(...)`.
     - Call `generateLoadTimeGunVariants(catalog, worldSeed, catalog.defaultVariantsPerParent)` and `generateLoadTimeVehicleVariants(catalog, worldSeed, catalog.defaultVariantsPerParent)`.
     - Append two synthetic `DefSource` entries to `sources` before `DefDatabase::build(...)`:
       - `DefSource{"Things", "Generated_GunVariants.json", gunCatalogToThingDefsJson(guns)}`
       - `DefSource{"Things", "Generated_VehicleVariants.json", vehicleCatalogToThingDefsJson(vehs)}`
   - Because `DefDatabase::build` merges each child object onto its `"parent"` (`Gun_AssaultRifle`, `Vehicle_Technical`, etc.), every generated variant automatically inherits its parent's `hold`, `visual.sound`, `charge`, `verbs[0].defaultProjectile`, `aircraft.hitSpheres`, `aircraft.seat`, `aircraft.crashBlast`, and `weaponSlot`, while overriding only the modulated stats (`mass`, `marketValue`, `rangedWeaponCooldown`, `accuracy*`, `verbs[0].range`, `verbs[0].warmupTime`, `magazineSize`, `reloadTime`, `recoilPerShot`, `aircraft.maxHp`, `aircraft.armor`, `aircraft.maxSpeed`, `aircraft.accel`, `aircraft.rollG`, `aircraft.gun`) and adding `partKit` + `visual.kitAttachments` + `visual.decals`.
   - `DefDatabase::contentHash()` automatically fingerprints the generated variant defs, keeping replays and saves deterministic.

2. In `Sim.h` / `Sim.cpp`:
   - Hold a `colony::partkits::Catalog partKitCatalog_` member loaded once alongside `defs_`.
   - Expose `const colony::partkits::Catalog& partKitCatalog() const` for `RaidSystem`, `TradeSystem`, and `AircraftSystem`.

---

## 3. Raider & trader loadout hooks (`Raids.cpp`, `Trade.cpp`)

- **Raiders (`game/Plugins/ColonySim/Source/ColonySim/Private/Raids.cpp`)**:
  - Where a raiding pawn's weapon def is picked (e.g. `RaidSystem::spawnRaider` / pawn kind gear spawn), instead of always spawning the bare parent (`Gun_AssaultRifle`, `Gun_PumpShotgun`, `Gun_Revolver`), call:
    ```cpp
    const auto gv = colony::partkits::pickRaiderGunVariant(
        sim.partKitCatalog(), factionDefName, colonyWealth, weaponSlot, raiderSeed);
    ```
    Then look up the matching pre-generated child def in `defs_.find("Things", gv.defName)` (or choose the closest generated variant from the load-time pool matching `(gv.parentDefName, gv.factionId, gv.wealthBandId)` so save files always resolve `defName` cleanly across reloads).
  - For mechanized/motorized raids (when vehicle raiders are enabled), call `pickFactionVehicleVariant(catalog, factionDefName, colonyWealth, "", raidSeed)` to spawn faction-styled technicals, buggies, quad bikes, or Concord skyriders.

- **Traders (`game/Plugins/ColonySim/Source/ColonySim/Private/Trade.cpp`)**:
  - In `TradeSystem::buildStock` for `CombatSupplier`, `WarMerchant`, and `ExoticGoods` traders:
    - Call `pickTraderStockGuns(catalog, visit.faction, colonyWealth, gunCount, stockSeed)` and add each chosen variant's `defName` as a `TradeLine{defName, 1}` so traders carry visually and statistically distinct faction-appropriate weapons scaled to colony wealth.

- **Bench upgrades (`Repair.h` / `Repair.cpp`)**:
  - Existing bench upgrades (`WeaponPart_Scope`, `WeaponPart_ExtendedMagazine`, `WeaponPart_LongBarrel`, `WeaponPart_Compensator`, `WeaponPart_HairTrigger`) continue to work unchanged on both base guns and variant child defs because `RepairSystem::refreshMods` multiplies `WeaponMods` on top of the def's stats.
  - Because `PartKitRules.json` links those exact 5 `WeaponPart_*` defs via `reusesWeaponPartDef`, fitting one at a bench can also swap the corresponding `kitAttachments` slot mesh on the Unreal side.

---

## 4. Snapshot & Save integration (`Snapshot.h`, `Save.cpp`)

- Because every variant is a real `Things` child def with a deterministic `defName` (`<ParentDef>_Var_<HEX8>`), **zero new ECS components are required for load-time catalog variants**: `ThingView::weapon` and `AircraftView::def` already carry the `DefId`, and `Save.cpp` already saves every thing/aircraft by `defName`.
- If runtime-seeded ad-hoc variants (outside the load-time pool) are added later, store a compact `PartKitSeed { uint64_t seed; std::string faction; uint8_t wealthBand; }` component in a new save section `partkits` version `1` and include it in `StateHasher`.

---

## 5. Unreal rendering bridge (`UWeaponDrawSubsystem`, `UAircraftSubsystem`)

- **Shared texture-array loader (`PartKitMaterials` commandlet)**:
  - `assets/partkit_textures.json` uses the exact same `layers` + `variantGroups` + `variantPools` schema as `assets/terrain_textures.json` (`TerrainMaterials` commandlet).
  - Pack each variant group (`gun_metal`, `rust_corrosion`, `gunstock_wood`, `grip_polymer_leather`, `vehicle_paint`, `tropical_mud`) into a 2D TextureArray (`BaseColor` + `NormalDX` + `ORM`).
  - Drive a single master material `M_PartKitPBR` per surface class via Per-Instance Custom Data / Material Instance parameters: `TintRGB`, `Wear` (0..1), `Rust` (0..1), `Mud` (0..1, masked by local Z height), `Scratches` (0..1), and `DentSeverity` (0..1).
- **Socket attachment (`UWeaponDrawSubsystem` & `UAircraftSubsystem`)**:
  - When drawing a gun or vehicle def whose JSON contains `visual.kitAttachments`:
    1. Spawn the root attachment (`parentSocket == "root"`, i.e., `Receiver` or `Chassis`) as the base `UStaticMeshComponent`.
    2. For each subsequent attachment in array order (already topologically sorted), attach its `UStaticMeshComponent` (`meshAsset`) at `pos * 100.0` cm and `rotDeg` (matching `assets/guns.json` and `assets/aircraft.json` frame conventions; apply `noseYaw: -90` on vehicles imported with Blender `-Y` nose).
    3. Preserve animated role bindings from `assets/guns.json` (`bolt`, `trigger`, `pump`, `magazine`, `barrels`) and `assets/aircraft.json` (`steer`, `wheel`, `tilt`, `spin`, `yaw`, `pitch`) by binding matching slots (`WheelsOrTracks`, `WeaponMount`, `Magazine`, `Barrel`) to their existing animation controllers.
    4. Attach deferred decals or mesh-projected decal cards from `visual.decals` using the Megascans atlas IDs (`decalId` -> `megascansPath`) at each decal's `pos`, `yawDeg`, `scaleM`, and `opacity`.
- **Fallback**: If a new part mesh listed in `out/NEW_PIECES.md` has not been modelled yet, Unreal falls back cleanly to the parent def's existing complete mesh (`existingModel` from `assets/guns.json` / `assets/aircraft.json`) tinted with the variant's `partKit` finish/livery parameters!
