# New Pieces Needed (`colony::ruins`, Pass 1)

Every existing game mesh (vehicles, aircraft, shuttle, ship parts, title wreck sections, pods, Remnant war machines, wall kits, chunks, barricades, turrets, trees, ferns, moss) and downloaded Quixel Megascans 3D asset (concrete/brick/asphalt/limestone rubble piles, broken barriers, rusty barrels, concrete pipes, scaffolding, military trench sandbags & crates, temple jungle roots, ivy) is reused directly in [ruin_props.json](file:///work/neon3/RW/out/data/ruin_props.json).

Wrecks of existing vehicles, aircraft, shuttles, ship parts, and Remnant mechs reuse their existing models with a shader-side `damagedMaterial` flag (`damaged` or `burnt`, driving scorch/rust/crack overlays) rather than duplicating meshes.

Only **11 new standalone pieces** need to be modelled later (all CC0/project-authored, Nanite static meshes or decals under `/Game/Rim3D/Generated/Ruins/<Kind>/SM_<Kind>`):

| Name | Size (m) | Category | Look & Material Notes | 1-Line Brief |
| --- | --- | --- | --- | --- |
| `Ruin_RebarStub_A` | `0.45 x 0.22 x 0.55` | `rebar` | 3-5 bent, corroded 14 mm steel reinforcing bars emerging from a jagged spalled concrete cap (`rusted_metal` + concrete dust). | Cluster of bent rusty rebar rods sticking up out of a fractured concrete wall top. |
| `Ruin_RebarStub_B` | `0.65 x 0.24 x 0.35` | `rebar` | Wide horizontal-angled rebar mesh torn along a snapped precast concrete wall seam (`rusted_metal`, torn ends). | Horizontal frayed steel rebar mat jutting from the broken end of a reinforced bunker wall. |
| `Ruin_CollapsedRoofSlab_A` | `2.10 x 1.80 x 0.24` | `roof_collapse` | Cracked, tilted reinforced-concrete ceiling slab with fractured edge and bent wire mesh (`weathered_concrete`). | Fallen concrete roof slab cracked into two joined wedges lying flat or leaning on interior rubble. |
| `Ruin_CollapsedTimberRoof_A` | `2.20 x 1.60 x 0.32` | `roof_collapse` | Charred and splintered timber rafters with broken roof battens and torn corrugated/shingle scraps (`scorched_paint` + wood). | Caved-in wooden colony roof truss section with snapped rafters and scorched planks. |
| `Ruin_CraterRim_A` | `4.20 x 4.20 x 0.45` | `battlefield_crater` | Irregular torn-earth blast ring with scorched inner lip, splintered rock chunks, and radial ejecta grooves (`rubble_ground` + scorch). | Open annular blast-crater rim skirt blending seamlessly over a carved shell crater depression. |
| `Ruin_WindDrift_SandMud` | `1.40 x 0.90 x 0.32` | `wind_drift` | Softly sculpted tapered wedge of wind-blown sand/silt banking cleanly up to 32 cm against a wall or wreck face (`mud_sand_drifts`). | Tapered windward sand/mud drift mound banking up against the base of a standing wall or chassis. |
| `Ruin_Puddle_A` | `1.50 x 1.20 x 0.02` | `puddle` | Thin organic puddle decal/plane with glossy reflective muddy water interior and wet-darkened feathered rim (`roughness ~0.04`). | Irregular rainwater puddle with wet rim for unroofed ruin floors and shell-crater bottoms. |
| `Ruin_SootPatch_A` | `2.20 x 1.80 x 0.02` | `soot_decal` | Matte charcoal soot and ash blast-feathering decal with radial streaks (`burned_ground_01`, alpha feathered). | Feathered black soot and ash ground decal for old hearth fires, vehicle burn-outs, and crash trails. |
| `Ruin_BunkerBlastDoor_Jammed` | `1.80 x 0.32 x 2.30` | `structural_ruin` | Heavy pre-Hush Lattice steel-and-concrete bulkhead door warped off its track with rusted handwheel and stencilled numbers (`rusted_metal`). | Heavy pre-war bunker blast door forced half-open and jammed at an angle off its steel frame. |
| `Ruin_TempleAltar_Broken` | `2.00 x 1.20 x 1.05` | `structural_ruin` | Split carved limestone/marble sanctuary plinth with eroded Lattice-era geometric reliefs and moss-filled fracture seam (`mossy_stone`). | Ancient stone temple dais altar split diagonally in two with weathered carvings and creeping moss. |
| `Wreck_HullRib_Twisted` | `3.60 x 1.10 x 2.10` | `wreck_ship_debris` | Curved starship/shuttle bulkhead frame rib sheared and bent outward with scorched thermal tiles and dangling conduit stubs (`scorched_paint`). | Twisted curved spacecraft hull structural rib embedded half-upright along a crash debris field. |

## Reused Existing Assets (Zero New Modelling Needed)
- **Existing game meshes (38)**:
  - Aircraft & spacecraft: `Shuttle_VTOL` (`/Game/Rim3D/Generated/Vehicles/VTOLShuttle`), `Gunship_Kestrel`, `Drone_Skyrider`, `TitleWreckHull`, `TitleWreckEngine`, `TitleWreckDebris`, `ShipStructuralBeam`, `ShipChunk`, `LandingPod`, `CargoPodMedium`.
  - Vehicles: `Vehicle_Technical`, `Vehicle_Buggy`, `Vehicle_QuadBike`, `Vehicle_Motorcycle`.
  - Remnant war machines: `Mech_Centroid`, `Mech_Juggernaut`, `Mech_Centurion`, `Mech_Reaper`, `Mech_Lancer`, `Mech_Dragoon`, `Mech_Disruptor`.
  - Buildings, cover, chunks & trees: `Wall`, `AncientWall`, `Column`, `Barricade`, `Sandbags`, `Turret_Mini`, `Turret_Autocannon`, `CryptosleepCasket`, `Bed`, `Table1x2`, `Battery`, `ChemfuelGenerator`, `ChunkGranite`, `ChunkLimestone`, `ChunkSandstone`, `ChunkSlagSteel`, `Plant_TreeOak`, `Plant_TreeCecropia`, `Plant_TreePalm`.
  - Existing terrain props: `SM_CustomMoss_01`, `SM_BostonFern_01`, `SM_SilverLadyFern_01`.
- **Downloaded Quixel Megascans 3D assets (25)**:
  - Rubble & masonry: `tgdtfg0da`, `vlsqei0`, `vlsscck`, `tfcnacapa`, `ubxbejwda`, `tlhjacuva`, `uczkfjdva`, `vb1kfhv`, `vb1lafx`, `ujzjee0va`, `vlvnbdcdw`, `tmgobaefa`, `sdsbo`.
  - Industrial & battlefield: `sdhxp`, `ui1maewga`, `vijnbjz`, `vilidaw`, `xffkaht`, `xiwcfassc`, `yc2kdcsqx`, `xcwofizdw`, `yd0laif`, `ydyqaads`, `yd0tae2`, `ydymfjv`, `wlkice0`, `ydxseav`.
  - Overgrowth: `tjztef0fa`, `wgxjfhr`, `rkEit`, `xfcnebhqx`, `sjBby`.
