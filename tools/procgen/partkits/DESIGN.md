# GV — Gun and Vehicle Variants from Part Kits (`colony::partkits`)

*Procedural rules, data schemas, and standalone C++20 generator for CRASHLANDED (year 6650, tropical fray world).*

---

## 1. Design Goal & Grounded Philosophy

Guns and vehicles across a tropical frontier planet should look **lived-in, modular, and faction-authentic** — *Borderlands-lite* in silhouette and stat variety, but strictly grounded in RimWorld's combat numbers and CRASHLANDED's lore:

- **Every existing gun and vehicle stays untouched.** All 18 existing player-usable guns (`Weapons.json`, `WeaponsMore.json`, `Batch16.json`) and 7 existing vehicles (`Aircraft.json`, `Batch19.json`, `Batch21.json`) remain unmodified parents. Variants are generated deterministically at load time as **child defs** (`"parent": "<BaseDefName>"`) with modulated stats and a topologically ordered `visual.kitAttachments` list.
- **No magic Borderlands stats.** Stat shifts follow RimWorld quality and `WeaponParts.json` scale: small, purposeful trade-offs (e.g., a chopped carbine barrel cuts range 12% and speeds aim 10%; a long fluted barrel adds +10% range, +8% accuracy, and +0.65 kg mass; bolt-on steel vehicle skirts add +12% armor and +24% HP while trimming top speed 8%). Every stat is strictly clamped per family (`statBounds`).
- **Physically honest assembly.** Parts snap strictly to parent sockets (`snapToleranceM = 1.5 cm`), and every part carries one or more 3D clearance AABBs (`clearanceBoxes`). No two parts in a generated gun or vehicle ever intersect (`clearanceMarginM = 1 mm`), and every vehicle's wheels, tracks, skids, or landing gear touch `z = 0` cleanly.

---

## 2. Gun Part-Kit Architecture

### 2.1 Gun Families (9 families, 18 existing parents)

| Family | Existing Parent Defs | Core Slots | Optional Slots |
| --- | --- | --- | --- |
| `SidearmRevolver` | `Gun_Revolver` | Receiver, Barrel, Grip, Magazine (cylinder), Sight, Finish | Muzzle, RailAccessory |
| `SidearmPistol` | `Gun_Autopistol`, `Gun_MachinePistol` | Receiver, Barrel, Grip, Magazine, Sight, Finish | Muzzle, RailAccessory |
| `SMG` | `Gun_HeavySMG` | Receiver, Handguard, Barrel, Stock, Grip, Magazine, Sight, Finish | Muzzle, RailAccessory |
| `Shotgun` | `Gun_PumpShotgun`, `Gun_ChainShotgun`, `Gun_TechShotgun` | Receiver, Handguard, Barrel, Stock, Grip, Magazine, Sight, Finish | Muzzle, RailAccessory |
| `RifleBolt` | `Gun_BoltActionRifle`, `Gun_SniperRifle` | Receiver, Handguard, Barrel, Stock, Grip, Magazine, Sight, Finish | Muzzle, RailAccessory |
| `RifleAssault` | `Gun_AssaultRifle`, `Gun_HellcatRifle` | Receiver, Handguard, Barrel, Stock, Grip, Magazine, Sight, Finish | Muzzle, RailAccessory |
| `HeavyAuto` | `Gun_LMG`, `Gun_Minigun` | Receiver, Handguard, Barrel, Stock, Grip, Magazine, Sight, Finish | Muzzle, RailAccessory |
| `Charge` | `Gun_ChargeRifle` | Receiver, Handguard, Barrel, Stock, Grip, Magazine, Sight, Finish | Muzzle, RailAccessory |
| `Launcher` | `Gun_GrenadeLauncher`, `Gun_IncendiaryLauncher`, `Gun_SmokeLauncher`, `Gun_EMPLauncher` | Receiver, Handguard, Barrel, Stock, Grip, Magazine, Sight, Finish | Muzzle, RailAccessory |

### 2.2 Socket Topology & Clearance Rules (Guns)

Coordinate frame matches `assets/guns.json` (converted from cm to metres): `+X` out the muzzle, `+Y` right, `+Z` up, origin `[0, 0, 0]` on the receiver datum.

```
         [Sight] (+Z)
            |
[Stock] <- [Receiver] -> [Handguard] -> [Barrel] -> [Muzzle] (+X)
(-X)        /     \         |    \
         [Grip] [Magazine]  |  [RailAccessory (side, +Y)]
          (-Z)    (-Z)  [RailAccessory (bottom, -Z)]
```

- **Sidearms (`SidearmRevolver`, `SidearmPistol`)** omit the separate `Handguard`; the `Barrel` attaches directly to the receiver's front `barrel` socket, and compact lights/lasers mount on the receiver's under-frame `rail_bottom` socket.
- **Revolver frames** expose three disjoint clearance boxes (standing breech, top strap, bottom bar) so fluted 6-shot, speedloader, or oversized 8-shot cylinders seat cleanly inside the frame window without false collision.
- **Tag-gated compatibility**: Rail accessories (`GunRail_*`) require tag `has_rail` (provided by railed handguards or railed pistol/heavy revolver frames). Unrailed classic wood forends and cord-wrapped scrap guards naturally prevent tactical rail attachments.
- **Real clearance enforcement**: Wide drum magazines (`GunMag_Drum`, radius 6.8 cm) and vertical foregrips (`GunRail_VertGrip`) on short stubby handguards (`GunHG_CompactStub`) are tested against each other's world-space AABBs; colliding pairs are automatically excluded before weighted selection.
- **Reuse of existing upgrades & meshes**: All 5 existing defs in `data/defs/Things/WeaponParts.json` (`WeaponPart_Scope`, `WeaponPart_ExtendedMagazine`, `WeaponPart_LongBarrel`, `WeaponPart_Compensator`, `WeaponPart_HairTrigger`) plus 12 existing gun sub-meshes from `assets/guns.json` (`SM_BoltActionRifle_Body`, `SM_ShotgunBody`, `SM_ShotgunPump`, `SM_PistolBody`, `SM_PistolMagazine`, `SM_Gun_LMG_Body`, `SM_Gun_LMG_AmmoBox`, `SM_Gun_LMG_Bipod`, `SM_Gun_Minigun_Body`, `SM_Gun_Minigun_Barrels`) are reused directly by exact path.

---

## 3. Vehicle Part-Kit Architecture

### 3.1 Vehicle Families (7 families, all 7 existing parents)

| Family | Existing Parent Def | Box Size (m) | Ground / Air |
| --- | --- | --- | --- |
| `QuadBike` | `Vehicle_QuadBike` | 2.0 × 1.2 × 1.15 | Ground (4 wheels or bolt-on tracks) |
| `Motorcycle` | `Vehicle_Motorcycle` | 2.2 × 0.85 × 1.25 | Ground (2 wheels, leans into turns) |
| `Buggy` | `Vehicle_Buggy` | 3.4 × 1.9 × 1.65 | Ground (4 wheels or crawler tracks) |
| `Technical` | `Vehicle_Technical` | 5.1 × 2.0 × 2.70 | Ground (4x4 off-road or half-track bogies) |
| `Skyrider` | `Drone_Skyrider` | 2.8 × 2.4 × 1.15 | Rideable quad-duct VTOL drone |
| `Gunship` | `Gunship_Kestrel` | 13.5 × 11.5 × 3.90 | Twin tilt-ring gunship |
| `Shuttle` | `Shuttle_Flyer` | 12.0 × 6.0 × 4.70 | 10-seat VTOL crew/cargo shuttle |

### 3.2 Ten Vehicle Part Slots & Grounding Rules

Every vehicle assembles topologically from `Chassis` (`root`) through `BodyPanels`, `WheelsOrTracks`, `ArmourPlates`, `RoofRackCargo`, `WeaponMount`, `Lights`, `BullBars`, `PaintLivery`, and `DamageState`:

- **Multi-box clearance**: Symmetric kits (`WheelsOrTracks`, `ArmourPlates`, wing/ducted fan assemblies) declare individual per-wheel / per-plate `clearanceBoxes`, keeping wheel arches, chassis rails, body cabs, and side skirts strictly disjoint.
- **Grounded support (`z = 0`)**: Every `WheelsOrTracks` assembly (tires, track pods, landing skids, tricycle gear, belly pads) rests with `minZ == 0.0` m; the validator rejects any variant whose lowest box deviates by more than ±2 cm from `z = 0`.
- **Reused weapons & Megascans 3D props**:
  - Vehicle weapon mounts reuse existing game weapons and turret meshes verbatim (`Gun_LMG`, `Gun_HeavySMG`, `Gun_Minigun`, `Gun_AutocannonTurret`, `Gun_TripleRocketLauncher`, `Gun_AutoChargeTurret`).
  - Cargo, scrap armor, and ram-plow kits reuse downloaded Quixel Megascans 3D props directly: wooden military crates (`wlkice0`, `vlqjdg2`), weathered spare tire (`yc2kdcsqx`), tarped crate (`vh3lbfy`), rusty fuel barrels (`ui1maewga`), sandbag stacks (`ydztabv`), corrugated scrap sheets (`vb1kfhv`, `vb1lafx`), and modular steel guardrails (`uh1kaewga`, `uh1kbcxga`).

---

## 4. Materials, Finishes, Liveries & Decal Layering (`PartKitTextures.json`)

`PartKitTextures.json` mirrors `assets/terrain_textures.json` (`layers` + `variantGroups` + `variantPools`) so Unreal can share one texture-array material pipeline:

- **68 verified photo-scanned surface layers** across 6 variant groups (10–12 real scans per surface):
  - `gun_metal` (12 scans): blued/parkerized/painted/galvanized steel from Poly Haven, Megascans, and reused `MetalPlates013` / `MetalPlates004` (`assets/stuff_textures.json`).
  - `rust_corrosion` (12 scans): coarse rust, corroded sheet metal, salt-eaten shutters (Poly Haven + Megascans).
  - `gunstock_wood` (12 scans): American/European/black/smoked walnut, rosewood, fine-grained hardwood, field plywood (Poly Haven).
  - `grip_polymer_leather` (10 scans): stippled rubber, knurled tiles, brown/red/white leather, worn canvas/denim wraps (Poly Haven).
  - `vehicle_paint` (12 scans): chipped utility enamel, olive paint, shipping-container panels, corrugated galvanized sheets (Poly Haven + Megascans).
  - `tropical_mud` (10 scans): tropical laterite red mud, wet forest mud, dried clay (Poly Haven + Megascans).
- **33 verified Megascans atlas decals** across 5 pools (`rust_streaks`, `mud_splashes`, `oil_and_scratches`, `faction_stripes`, `pirate_graffiti`).
- **12 Gun Finish Schemes**, **10 Vehicle Livery Schemes**, and **6 Vehicle Damage States** pair a base surface array, furniture/secondary array, accent trim, wear/rust/mud/scratch envelopes, and decal pools. On vehicles, tropical red-brown mud is height-masked toward the lower chassis and wheel arches (`z < 0.45..1.3 m`), while rust accumulates in seams and coastal factions.

---

## 5. Faction Styles, Wealth Scaling & Seeded Naming

### 5.1 Faction Identity (from `data/defs/Factions/Factions.json` & `docs/design/lore.md`)

- **Fray Compact (`FrayCompact`)**: Practical Industrial service gear — blued steel, walnut or matte polymer, utility blue-grey & savanna ochre vehicles, light field wear.
- **Free Hold (`FreeHold`)**: Rugged frontier builds — heavy frames, mud-boggers, field-welded patches, olive/primer patchwork, higher mud & wear.
- **Pirates (`Pirate`)**: Chopped barrels, drum mags, scrap slats, spiked ram-plows, hazard-yellow & salt-rusted liveries, heavy graffiti/rust decals.
- **Clans (`ClanGentle`, `ClanFierce`, `ClanSavage`)**: Neolithic/salvaged aesthetic — cord-wrapped hardwood, break-top/welded receivers, low-tech iron sights, heavy mud and patina.
- **The Concord (`Concord`)**: Spacer precision — fluted vantium chassis, smart-link HUD optics, pulse barrels, Palatine ivory-ceramic & rosewood/gold finishes, near-zero rust/wear.
- **Old Crews (`OldCrews`)**: Pre-Hush Lattice relics — survey teal & amber trim, composite alloys, clean archival specs with subtle age wear.
- **Colony (`Colony`)**: Balanced workshop builds spanning Industrial to late-game Spacer craft.

### 5.2 Wealth Bands & Loadout Selection

Aligned with `data/defs/Rules/RaidRules.json` wealth milestones:

| Band | Colony Wealth | Common / Uncommon / Rare / Relic | Wear Bias | Max Tech |
| --- | --- | --- | --- | --- |
| `Early` | ≤ 30,000 | 76% / 20% / 3.5% / 0.5% | +0.14 (rougher) | Industrial |
| `Mid` | ≤ 120,000 | 54% / 32% / 12% / 2% | +0.05 | Industrial |
| `Late` | ≤ 400,000 | 34% / 38% / 22% / 6% | −0.06 | Spacer |
| `Endgame` | > 400,000 | 18% / 34% / 34% / 14% | −0.14 (cleaner) | Spacer |

`pickRaiderGunVariant`, `pickTraderStockGuns`, and `pickFactionVehicleVariant` combine colony wealth, faction tech/tags, and weapon slot to pick authentic, balanced loadouts.

### 5.3 Seeded Naming Rules

Names combine a faction lore-grounded maker/origin (`Thalassa`, `Kyrene`, `Sardis`, `Tarsa`, `Phocaea`, `Basileia`, `Palatine`, `Seven Shores`, `Freehold`, `Ironhold`, `Reef`, `Lattice`, etc.) + a functional role modifier triggered by the assembled parts (`Stub`, `Marksman`, `Hushed`, `Drum`, `Scoped`, `Armoured`, `Half-Track`, `Hauler`, `Scout`) + the plain base noun (`assault rifle`, `revolver`, `technical`, `buggy`) + optional pattern code (`Mk-III`, `Mod-B`, `Type-7`). **Zero RimWorld proper names are ever used.**

---

## 6. Determinism & Random Streams

All randomness uses `colony::Rng` (PCG32) seeded via `colony::splitMix64`, isolated across 5 independent streams:
1. `kPartKitStreamParts (101)` — topological part assembly
2. `kPartKitStreamFinish (202)` — finish/livery/damage & wear parameters
3. `kPartKitStreamDecals (303)` — decal pool selection and surface placement
4. `kPartKitStreamNaming (404)` — seeded variant display names
5. `kPartKitStreamLoadout (505)` — raider/trader parent selection

Same seed + rules JSON always produces byte-identical variant JSON across platforms.
