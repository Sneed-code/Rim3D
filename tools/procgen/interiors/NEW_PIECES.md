# New interior pieces to model (`colony::interiors`)

Reused assets always come first: **78** existing game `ThingDefs` (`data/defs/Things/*.json`), **25** existing `FT_`/`CT_`/`TH_` preset kit pieces, **7** local Quixel Megascans 3D models (`megascans_catalogue.json`), and **24** existing stored item defs are reused directly by exact name/ID.

Only the pieces below require modelling (or are already queued in an Astra job).

## 1. Pending TC_18 (already queued in Astra job `TC_18.md`)

Referenced in `out/data/interior_props.json` and `out/data/InteriorRules.json` by exact TC_18 IDs (`"pending": "pending TC_18"`). Dimensions are metres (`W × D × H`, X along the run, Z up, `-Y` front, bottom-centre origin).

| ID | Size (m) | Base Def | Status | 1-line brief |
|---|---|---|---|---|
| `TC_Evidence` | 2.00 × 0.65 × 2.20 | `Shelf` | **pending TC_18** | Lockable mesh evidence cabinet with two hinged doors and six storage trays (`Slot01–06`, Watch evidence rooms). |
| `TC_ArmRack` | 2.00 × 0.65 × 2.00 | `Shelf` | **pending TC_18** | Rubber-lined Watch shield cradles and helmet shelf with separate straps (`Slot01–06`, Watch posts & arms shops). |
| `TC_Exam` | 2.00 × 1.00 × 1.40 | `HospitalBed` | **pending TC_18** | Articulated clinic examination couch with sealed seams, foot actuator and overhead instrument arm. |
| `TC_Dispensary` | 2.00 × 0.70 × 2.40 | `Shelf` | **pending TC_18** | Gasketed glass climate cabinet for lumen medicine vials with capsule slots (`Slot01–06`, clinics & apothecaries). |
| `TC_Archive` | 2.00 × 0.80 × 2.60 | `Bookcase` | **pending TC_18** | Secure guild/court cartridge wall with ribbed pulls, removable archival drawer and worn index rails (`Slot01–06`). |
| `TC_BenchSeat` | 2.00 × 0.60 × 1.20 | `Pew` | **pending TC_18** | Galleried court bench with brass arm ends, low kneeler and carved seat edge (Tithe Court & Concord chapels). |

## 2. New functional furniture defs (RimWorld-baseline stats in `out/data/InteriorNewDefs.json`)

Only 4 functional furniture pieces had no exact counterpart in existing `data/defs/Things/` or FT/CT/TH kits:

| ID | Cells | Size (m) | RimWorld Baseline | Look & 1-line brief |
|---|---|---|---|---|
| `BarStool` | 1 × 1 | 0.50 × 0.50 × 0.72 | `Stool` (75 HP, 25 stuff) | Tall tubular-steel tavern/noodle-bar stool with foot ring and scuffed vinyl pad. |
| `BarCounter` | 3 × 1 | 2.76 × 0.85 × 1.05 | `Table1x2`/`Table2x4` (120 HP, 45 stuff) | Timber-and-brass bar counter with recessed footrail, under-counter bottle shelf and stained dark top. |
| `ClassroomDesk` | 2 × 1 | 1.84 × 0.78 × 0.74 | `Table1x2` (75 HP, 28 stuff) | Two-student school desk with steel tube frame, laminate top and under-desk book tray. |
| `Chalkboard` | 2 × 1 | 1.84 × 0.08 × 1.15 | `PaintingHangingC` (60 HP, wall-mounted) | Wall-mounted dark slate classroom chalkboard in a teak frame with chalk ledge and eraser. |

## 3. Small cosmetic tabletop clutter pieces (10 pieces)

Low-poly set-dressing props placed strictly on supporting table/counter/desk surfaces (`MountMode::Tabletop`). All share a single 1K interior clutter atlas.

| ID | Size (m) | Look & 1-line brief |
|---|---|---|
| `Clutter_DishSet` | 0.30 × 0.26 × 0.14 | Ceramic plates, chipped enamel mugs and cutlery cluster for dining/kitchen tables. |
| `Clutter_NoodleBowls` | 0.28 × 0.24 × 0.16 | Lacquered street-food bowls, chopsticks, sauce bottles and steam basket for bars/noodle stalls. |
| `Clutter_Bottles` | 0.26 × 0.22 × 0.26 | Cluster of green/amber glass bottles and tumblers for bars, kitchens and general shops. |
| `Clutter_BooksStack` | 0.28 × 0.22 × 0.18 | Uneven stack of worn clothbound books and notebooks for living rooms, schools and archives. |
| `Clutter_PaperFiles` | 0.30 × 0.24 × 0.12 | Open ledger, clipboard, manila folders and stamped forms for offices, Watch desks and courts. |
| `Clutter_ToolTray` | 0.32 × 0.24 × 0.14 | Greasy metal tray with wrenches, calipers, solder spool and rags for workshops and arms shops. |
| `Clutter_MedTray` | 0.30 × 0.22 × 0.14 | Stainless surgical tray with bandages, syringe vials and forceps for clinics and labs. |
| `Clutter_CashTill` | 0.34 × 0.28 × 0.28 | Ruggedised merchant till/terminal with receipt roll and coin drawer for shop counters. |
| `Clutter_TeaSet` | 0.28 × 0.24 × 0.20 | Ceramic teapot, two handleless cups and lacquered tray for Concord/rich offices and foyers. |
| `Clutter_DeskLamp` | 0.22 × 0.22 × 0.38 | Articulated brass/enamel banker or task desk lamp (`light.radiusM: 2.5`) for desks and nightstands. |

## 4. Reused Megascans 3D models (already on PC, no modelling needed)

Referenced by verified `megascans_catalogue.json` IDs for storage/workshop/ruin floor clutter and indoor plants:
- `ydxseav` (`Clutter_WoodenCrate`), `vifpccsaw` (`Clutter_PlasticCrate`), `vh1icei` (`Clutter_Pallet`), `ui1maewga` (`Clutter_Barrel`), `ve2hddjga` (`Clutter_TrashBag`), `tfxteboda` (`Clutter_Rubble`), `uczkfjdva` (`Clutter_BrokenTiles`), `ukgkcilia` (`PottedPalm`), `ubxlafeja` (`PottedMonstera`), `shqke` (`PlanterLong`).
