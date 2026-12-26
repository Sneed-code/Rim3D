# GV — Gun and Vehicle Variants from Part Kits (Pass 1 Report)

## Files Produced (all inside `/work/neon3/GV/out/`)

- **Design & Specs**:
  - `out/DESIGN.md` — part-kit rules, socket/clearance math, stat budgets, texture/decal layering, faction/wealth/naming rules.
  - `out/NEW_PIECES.md` — inventory of all reused game/Megascans meshes + 1-line briefs (kit-scale size & socket positions) for every new gun and vehicle part mesh to model.
  - `out/code/integration.md` — exact hook points into `Defs.cpp`, `Raids.cpp`, `Trade.cpp`, `Repair.cpp`, `UWeaponDrawSubsystem`, and `UAircraftSubsystem`.
- **Data JSON**:
  - `out/data/PartKitRules.json` — all families, RimWorld/Rim3D baselines, parts, sockets, AABB clearance boxes, stat mods, bounds, faction profiles, wealth bands, naming pools.
  - `out/data/PartKitTextures.json` — photo-scanned surface layers, variant groups/pools (matching `assets/terrain_textures.json`), decal pools, gun finishes, vehicle liveries, vehicle damage states.
  - `out/data/GeneratedGunVariants.json` — sample load-time output: 216 valid `Things` child defs (12 per existing gun parent).
  - `out/data/GeneratedVehicleVariants.json` — sample load-time output: 84 valid `Things` child defs (12 per existing vehicle parent).
- **C++20 Sim Code (`colony::partkits`, prefix `partKit`)**:
  - `out/code/PartKit.h`, `out/code/PartKit.cpp`, `out/code/partkit_cli.cpp`, `out/code/tests.cpp`, `out/code/Makefile`.
- **Blender Preview Tool & Renders**:
  - `out/preview.py` (`blender -b --python out/preview.py -- <json> <out.jpg>`).
  - `out/previews/gun_rifles.jpg`, `gun_cqb.jpg`, `gun_heavy.jpg`, `veh_technical.jpg`, `veh_technical_top.jpg`, `veh_buggy.jpg`, `veh_fleet.jpg`.

## Asset & Rule Counts (Reused vs New)

| Category | Total | Reused | New | Notes |
| --- | ---: | ---: | ---: | --- |
| Existing gun parents kept untouched | 18 | 18 | 0 | 9 gun families (`Weapons.json`, `WeaponsMore.json`, `Batch16.json`) |
| Existing vehicle parents kept untouched | 7 | 7 | 0 | 7 vehicle families (`Aircraft.json`, `Batch19.json`, `Batch21.json`) |
| Gun part defs (across 10 slots) | 94 | 17 | 77 | Reuses all 5 `WeaponPart_*` defs + 12 existing gun sub-meshes (`assets/guns.json`) |
| Vehicle part defs (across 10 slots) | 96 | 30 | 66 | Reuses existing vehicle/turret meshes + 10 downloaded Megascans 3D props |
| Surface texture layers (6 variant groups) | 68 | 2 | 66 | 51 Poly Haven CC0 + 9 Megascans + 2 reused `stuff_textures.json` ambientCG (10–12 scans per surface) |
| Decal textures (5 pools) | 33 | 0 | 33 | All verified downloaded Quixel Megascans atlas decals |
| Finish / Livery / Damage schemes | 28 | 0 | 28 | 12 gun finishes, 10 vehicle liveries, 6 vehicle damage states |

## Build, Test Results & Timings

- **Compiler**: `g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror -fno-exceptions -fno-rtti` — **0 warnings, 0 errors**.
- **Doctest suite (`./partkit_tests`)**: **8 / 8 test cases passed, 7,633 / 7,633 assertions passed**:
  - Determinism: identical seeds emit byte-identical gun and vehicle child def JSON.
  - Validation across 540 gun variants + 280 vehicle variants: **0 overlaps**, **0 missing sockets**, **0 detached/ungrounded parts**, **0 out-of-bounds stats**, **0 missing texture/decal/part IDs**.
  - Variety spread: across 160 samples per family, every gun family produces ≥30 unique part signatures and every vehicle family produces ≥25 unique signatures, with no single variant exceeding 25% share.
  - Faction & wealth progression: Endgame loadouts average >1.35× Early market value; Pirate gear averages >1.8× Concord wear; Concord never rolls Pirate liveries; Technicals and Buggies mount bed/roof turrets cleanly; zero RimWorld proper names emitted.
- **Load-time generation timing**: **216 gun variants + 84 vehicle variants (2,217 total attachments) in 6.18 ms**.

## Visual Preview Audit (`out/previews/`)

Rendered 7 Blender 5.3 Cycles (32 samples, 1024 px) showcases and inspected every image:
- **Iteration 1 catches & fixes**:
  1. Expanded gun showcase camera frustum framing so long-barrel sniper stocks/muzzles are never clipped.
  2. Switched `BodyPanels` and `WeaponMount` clearance to per-shape AABBs and relocated `Buggy` cargo to the rear deck + turret to the roll cage, unblocking bed/roof weapon mounts on Technicals and Buggies.
  3. Restricted decal scatter to large hull/receiver surfaces (with 25% edge inset) so decals never float off headlights or barrel tips.
  4. Tuned Blender 5.3 sky (`HOSEK_WILKIE`, balanced exposure) so vehicle paint, rust, tropical mud, and rubber contrast cleanly without sky blowout.
  5. Enforced strict faction filtering on finishes/liveries so Concord vehicles never pick Pirate rust liveries.
- **Iteration 2 verification**: All 7 previews (`gun_rifles`, `gun_cqb`, `gun_heavy`, `veh_technical`, `veh_technical_top`, `veh_buggy`, `veh_fleet`) show crisp, grounded silhouettes, flush socket attachment, zero floating/overlapping parts, and clear visual/material variety across factions.

## Open Questions

1. **Runtime vs load-time variant pool size**: `defaultVariantsPerParent = 12` generates 300 child defs in ~6 ms at startup (clean save compatibility via `defName`). Should late-game crafting/looting also support arbitrary per-item runtime seeds (requiring a `partkits` save section), or draw exclusively from a larger load-time pool (e.g., 24–32 per parent)?
2. **Animated sub-part rigging on swapped gun receivers**: `assets/guns.json` animates `bolt`, `trigger`, `pump`, `magazine`, and `barrels` by sub-mesh name. Confirm whether new modular receivers in `NEW_PIECES.md` should expose matching sub-mesh pivots or rely on fixed attachment sockets until bespoke animations are authored.
3. **Vehicle turret firing stats**: `VehicleVariant::stats.mountedWeaponDef` currently overrides `aircraft.gun` on the child def (e.g., swapping a Technical's `Gun_LMG` for `Gun_AutocannonTurret` or `Gun_TripleRocketLauncher`); confirm whether `AircraftSystem` should also scale turret fire-rate/spread per mount part or inherit the mounted gun def's base parameters directly.
