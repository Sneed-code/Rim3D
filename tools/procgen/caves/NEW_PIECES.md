# New Pieces to Model Later (`colony::caves`)

Every existing Rim3D mesh (`assets/rock_kit.json`, `assets/terrain_props.json`, `data/defs/Things/Hives.json`, `assets/codex_art.json`) and locally downloaded Quixel Megascans 3D model (`megascans_catalogue.json`) that fits caves and mines is reused first (**50 existing Rim3D meshes** + **15 local Megascans 3D models** = **65 reused/ready meshes** in [cave_props.json](file:///work/neon3/CV/out/data/cave_props.json), including 19 pieces from `assets/rock_kit.json` for cliff faces, concave/convex tunnel corners, wall toes, portal lips, wet faces, pool rims, and boulders).

Only the **23 bespoke cave and mine pieces** below need to be modelled later (zero living creatures; no bats modelled). All dimensions are in metres (X width, Y depth, Z height), Z-up, bottom-centre origin, front facing `-Y` (matching `assets/rock_kit.json` and `TerrainDress`).

## 1. Speleothems & Cave Formations (11 pieces)

| Name | Size (m, W×D×H) | Anchor | Look | 1-line modelling brief |
| --- | --- | --- | --- | --- |
| `Cave_Stalactite_S` | `0.28 × 0.28 × 0.75` | Ceiling | Glossy wet cream-grey calcite | Small tapering karst stalactite icicle with drip-bead tip and flared ceiling root. |
| `Cave_Stalactite_M` | `0.48 × 0.48 × 1.35` | Ceiling | Banded damp limestone | Medium fluted stalactite cluster (2–3 fused cones) anchored flush against flat/rough rock ceiling. |
| `Cave_Stalactite_L` | `0.78 × 0.78 × 2.05` | Ceiling | Wet ridged travertine | Large chandelier-style stalactite mass for high chambers; hollow-free solid cap so it seats cleanly into `Roof::Thick`. |
| `Cave_Stalagmite_S` | `0.34 × 0.34 × 0.70` | Floor | Wet layered calcite | Small rounded boss stalagmite with flared mineral apron seated on cave floor. |
| `Cave_Stalagmite_M` | `0.56 × 0.56 × 1.45` | Floor | Tiered dripstone rings | Medium stepped stalagmite turret with glossy wet mineral ridges; blocks walking. |
| `Cave_Stalagmite_L` | `0.85 × 0.85 × 2.25` | Floor | Heavy banded travertine | Tall broad stalagmite boss for deep karst chambers; blocks walking. |
| `Cave_Flowstone_Column` | `0.88 × 0.88 × 4.00` | Floor | Fused wet travertine pillar | Full 4 m floor-to-ceiling dripstone column uniting stalactite and stalagmite; acts as natural chamber roof support. |
| `Cave_Flowstone_Drapery` | `1.30 × 0.42 × 3.20` | Wall | Translucent banded cream-ochre | Cascading wet calcite curtain/organ-pipe flowstone clinging flush to a vertical karst wall. |
| `Cave_Guano_Mound` | `1.20 × 1.10 × 0.24` | Floor | Dark damp earthy-brown detritus | Low organic cave guano heap with scattered mineral flecks beneath dark chamber ceilings; walkable. |
| `Cave_Ore_Glint` | `0.52 × 0.16 × 0.52` | Wall | Faceted metallic/crystalline seam | Protruding raw ore/mineral vein cluster seated flush on vertical rock faces; vertex/tint masked so one mesh tints per `Ore_*` def (steel, copper, silver, gold, jade, uranium, plasteel). |
| `Cave_Crystal_Cluster` | `0.46 × 0.46 × 0.62` | Floor | Translucent pale quartz/calcite | Six-sided radiating mineral crystal cluster catching skylight or lamp bounce in deep pockets. |

## 2. Mine Timber, Track & Shaft Structures (12 pieces)

| Name | Size (m, W×D×H) | Anchor | Look | 1-line modelling brief |
| --- | --- | --- | --- | --- |
| `Mine_TimberSet_Intact` | `2.80 × 0.42 × 3.60` | Floor | Rough-hewn damp hardwood | Full 3 m drift timber set: two stout chamfered posts, heavy cap beam, angled knee braces, and short overhead lagging boards; walkable through centre. |
| `Mine_TimberSet_Damaged` | `2.80 × 0.52 × 3.30` | Floor | Split mossy rotting timber | Cracked leaning mine timber set with sagging/splintered cap beam and loose lagging for abandoned or collapsing drifts. |
| `Mine_Rail_Straight` | `1.10 × 1.50 × 0.12` | Rail | Rusty iron on rough sleepers | 1.5 m modular 600 mm narrow-gauge steel rail section spiked onto three rough timber sleepers; walkable. |
| `Mine_Rail_Curve` | `1.45 × 1.45 × 0.12` | Rail | Rusty iron switch/bend | 90-degree narrow-gauge mine rail bend/turnout on fanned timber sleepers for cross-cut junctions; walkable. |
| `Mine_Rail_Switch` | `1.65 × 1.85 × 0.14` | Rail | Rusty iron turnout + lever | Narrow-gauge 600 mm mine turnout switch with frog, diverging rails, fanned sleepers, and upright iron throw lever for interior & exterior rail spurs; walkable. |
| `Mine_Rail_End` | `1.15 × 0.65 × 0.42` | Rail | Timber bumper with iron straps | Bolted cross-timber and bent-rail buffer stop capping the end of a mine track; blocks walking. |
| `Mine_Cart_Intact` | `0.95 × 1.38 × 1.05` | Floor | Riveted rusted steel hopper | Wheeled 600 mm gauge side-tipping ore cart seated cleanly on rails, heaped with rough stone/ore chunks; blocks walking. |
| `Mine_Cart_Derailed` | `1.15 × 1.42 × 0.85` | Floor | Bent rusted hopper off-axis | Tilted derailed ore cart resting off-track with spilled rock rubble at its lip for abandoned adits; blocks walking. |
| `Mine_Collapse_RubbleCone` | `2.40 × 2.40 × 2.85` | Floor | Fractured limestone & splinters | Steep conical roof-fall rubble mound of broken rock slabs and jutting splintered mine timbers choking a collapsed abandoned drift; blocks walking. |
| `Mine_Headframe` | `4.20 × 4.20 × 7.80` | Floor | Heavy braced timber derrick | Classic timber A-frame vertical mine shaft headframe with top iron sheave wheel, cable guide, and planked shaft collar cribbing. |
| `Mine_VentShaft_Collar` | `2.40 × 2.40 × 1.80` | RockTop | Cribbed timber chimney + grate | Surface ventilation shaft collar built from notched rough timber cribbing with a slatted iron safety grate seated over an open mine air shaft on the mountain slope. |
| `Mine_Lantern_Hanging` | `0.24 × 0.24 × 0.42` | Ceiling | Brass/iron caged miner lamp | Caged industrial oil/electric mine lantern on a short chain hooked beneath a drift cap beam; emissive glass core. |
