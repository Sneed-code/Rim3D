# Elevated Roads, Flyovers, Interchanges & Ramps — Procedural Rules Design (`colony::highways`)

A grounded, civil-engineered procedural elevated-highway and under-deck urban-life system for CRASHLANDED (Thalassa and major Concord/Reach/Fray cities, tropical coastal planet, lore year 6650). It **extends** — and never replaces — Thalassa's `astra_tcr` elevated layer (`CT_20` expressway pieces, `CT_21` maglev pieces, `TC_8` North Bridge bents), PR 647 road props (`RD_S_*`), and `StreetDress` ground-level street rules.

---

## 1. Visual & Civil-Engineering Grounding

Elevated urban highways look believable when every structural and geometric proportion follows real civil-engineering constraints rather than arbitrary splines:

- **Box-girder concrete + monsoon asphalt**: Wide prestressed concrete viaduct decks (`18–24 m`) carry rain-darkened weathered asphalt wearing courses blended across `18 m` material patches from **105 verified photo scans** (59 Poly Haven CC0 + 45 Quixel Megascans 4K + 1 procedural thermoplastic lane/gore marking mask in [highway_textures.json](file:///work/neon3/HW/out/assets/highway_textures.json)).
- **Clear vertical hierarchy**: Ground streets run at `z = groundZ`, Level-1 elevated decks (Ringway, Expressways, Spokes) clear streets at `+12.0 m` (`+14.0 m + 1.85 m` bearing on North Bridge), Level-2 directional flyovers stack cleanly `+6.5 m` above at `+18.5 m`, and Level-3 sweeping flyovers crest at `+25.0 m` before descending flush into Level-2 — never leaving awkward dead-end overhangs.
- **No floating piers or blocked streets**: Piers embed `0.50 m` into sloped terrain (`groundZ - 0.50 m`), space every `25–40 m` along continuous global chainage (never restarting at `1 km` tile seams), shift up to `±6 m` to clear doorways (`3.5 m` keep-out) and lanes, and **automatically upgrade to a twin-column Portal Frame** (`HW_PortalStraddle`) whenever a pier falls over an active ground carriageway.
- **Tropical coastal aging & under-the-bridge life**: Because Thalassa is a hot, rain-soaked coastal sprawl city, elevated structures carry district-weighted weathering — clean Concord marble-adjacent corridors in `PA` vs. rust-streaked joints, tie-hole runoff stains, graffiti tags, hanging tropical vines, rainwater downspouts, suspended cable trays, and vibrant sheltered **night-market bays** (`HA`, `CC`, `ST`) inspired by concept art A3.

---

## 2. Geometry Rules (All Data-Driven in [highway_rules.json](file:///work/neon3/HW/out/assets/highway_rules.json))

### 2.1 Design Speed, Curve Radius, Grade & Superelevation
Every curve obeys AASHTO horizontal equilibrium $R_{\min} = V^2 / (127 \cdot (e_{\max} + f_s))$ with $e_{\max} = 6\%$, $f_s = 0.14$, and comfort lateral threshold $f_{\text{comfort}} = 0.08$:

| Route Class | Design Speed | Min Radius $R_{\min}$ | Max Grade | Max Superelevation | Diverge / Merge Taper | Deck Width & Lanes |
| --- | ---: | ---: | ---: | ---: | --- | --- |
| `Ringway` | `100 km/h` | `435 m` | `3.5%` | `6.0%` (`3.43°`) | `1:18` / `1:22` (`64 / 80 m`) | `24.0 m` (`2×3` × `3.5 m` + median + shoulders) |
| `Expressway` / `NorthBridge` | `80 km/h` | `250 m` | `4.0%` | `6.0%` | `1:16` / `1:20` (`56 / 72 m`) | `18.0 m` (`2×2` × `3.5 m` + median + shoulders) |
| `Flyover` | `60 km/h` | `135 m` | `4.5%` | `6.0%` | `1:15` / `1:18` (`48 / 60 m`) | `12.0 m` (`2` × `3.5 m` one-way + shoulders) |
| `Ramp` | `45 km/h` | `65 m` | `6.0%` (nom. `5.5%`) | `6.0%` | `1:15` / `1:20` (`40 / 48 m`) | `12.0 m` (`2` × `3.75 m` + outer/inner shoulders) |
| `LoopRamp` | `35 km/h` | `38 m` | `6.0%` (nom. `5.5%`) | `6.0%` | `1:12` / `1:16` (`36 / 44 m`) | `9.0 m` (`1` × `4.2 m` widened curve lane + shoulders) |
| `Maglev` | `160 km/h` | `600 m` | `6.0%` (station approach) | `6.0%` | — | `10.0 m` twin guideway (`CT_X_MagTrack`) |

- **Vertical clearance**: Hard minimum `5.0 m` clear headroom beneath deck soffit (`2.09 m` `CT_X_Deck` / `1.85 m` bearing depth) over every crossed street (`≥ 5.5 m` target over boulevards; typical Ringway/Expressway gives `9.4–9.9 m` headroom, allowing double-deck markets and trucks cleanly beneath!).
- **Parabolic vertical curves**: Every ramp uses a $C^1$ parabola-linear-parabola vertical profile (`verticalCurveLengthM = 24 m`) so vehicles transition smoothly at the crest and street-level touchdown without scraping, while strictly clamping slope `|grade| ≤ 0.06`.
- **Gore noses & barriers**: Every deck and ramp carries `0.60 m × 0.95 m` Jersey barriers (`RD_S_Barrier_Jersey` outer, `MsConcreteBarrier` median on bidirectional decks), crash-cushion gore attenuators (`HW_GoreAttenuator`) at ramp splits, overhead sign gantries (`CT_X_Gantry` every `320 m`), expansion joints (`CT_X_Joint` + `HW_ExpansionPlate` every `96 m`), and continuous `3.2 m` acoustic noise walls (`HW_NoiseWallPanel`) along residential/civic flanks (`PA`, `HG`, `CC`, `ST`).

### 2.2 Substructure & Pier Selection Rules (`25–40 m` Spacing)
At every pier station (`40 m` mainline, `32 m` ramp, `28 m` tight curve, continuous global chainage across tile seams):
1. **Abutment (`HW_AbutmentWall`)**: Automatically replaces piers once ramp soffit clearance drops below `3.2 m`, grounding the ramp into an approach slab flush with the street network.
2. **Clearance check & chainage shift**: Checks street carriageways (`+1.8 m` margin) and building footprints/doors (`3.5 m` door clearance). If blocked, searches `±6 m` along chainage in `2 m` steps while keeping adjacent spans within `[25 m, 40 m]`.
3. **Portal Frame (`HW_PortalStraddle`)**: If no clear single-column spot exists (e.g., highway running over or diagonally crossing a boulevard), upgrades automatically to two straddle legs standing cleanly outside the street + pedestrian aisle carrying an overhead crossbeam.
4. **Double-Column Bent (`TC_Bent` + `TC_Crosshead`)**: Used on North Bridge (`+14 m` deck) and tall multi-level stacks (`≥ 15 m`).
5. **Hammerhead (`CT_X_Pier` + `HW_HammerheadCap`)**: Default for wide `18–24 m` Ringways & Expressways in open corridors.
6. **Single Column (`CT_X_Pier`) / Maglev Column (`CT_X_MagPier`)**: Used on `9–12 m` ramps, loops, flyovers, and Maglev guideways.

---

## 3. Interchange & Ringway Topologies

All five topologies are parameterized in [highway_rules.json](file:///work/neon3/HW/out/assets/highway_rules.json) and share identical structural/clearance/under-deck passes:
- **Diamond**: Four diagonal `216 m` ramps descending at `5.5–5.6%` to land directly on a cross-arterial street (`Arterial_NS`), with portal frames straddling the cross-street and night markets tucked beneath the elevated mainline bays.
- **Partial Cloverleaf (`Parclo`)**: Two opposite-quadrant `270°` superelevated loop ramps (`R = 44 m`, `6%` banking) touching down cleanly on the cross-arterial plus two outer directional ramps — ideal for coastal/riverfront corridors where two quadrants are blocked by water or dense blocks.
- **Trumpet**: Three-way T-interchange joining a major spoke (`SpokeNorth`) into an elevated expressway/ringway using one large-radius (`145 m`) Level-2 directional flyover, one inner `245°` loop (`R = 46 m`), and a street-level service ramp with checkpoint (`CT_P_BoomBarrier` + `CT_P_GuardBooth`).
- **Stacked (3-Level Hub)**: Level-1 Ringway (`24 m @ 12 m`) + Level-2 Expressway (`18 m @ 18.5 m`) + two sweeping direct Level-1→Level-2 curved flyovers (`R = 150 m`) + one Level-3 (`25 m`) semi-directional flyover arching cleanly over the central stack and descending flush into Level-2, plus street touchdown ramps.
- **Ringway**: Closed elliptical elevated beltway (`260 × 220 m` standalone showcase, or Thalassa's surveyed `Ring Expressway` in `astra_tcr`) with continuous superelevation, acoustic noise walls, and periodic tangent off-ramps landing onto the city street network.

---

## 4. Under-the-Bridge Life & District Weathering

Every span between consecutive piers is evaluated as an **under-deck bay**:
- **Street Crossing Bays**: Zero ground obstructions; fascia receives a retroreflective `HW_ClearanceSign` and warm soffit `TC_UnderLight`.
- **Usable Dry-Ground Bays** (`headroom ≥ 3.4 m`, dry land): Weighted deterministically by the local Thalassa district profile (`districtProfiles` in `highway_rules.json`):
  - **Night Market & Noodle Bays** (`HA` 72%, `ST` 50%, `CC` 45%, requiring `≥ 5.2 m` headroom & `≥ 14 m` deck width): `UR_Counter`, `TC_Awning`, `UR_Fly`, `CT_P_FoodCart`, `CT_P_NoodleBar`, `CT_P_FishCrates`, `TC_Stockpot`, `TC_Produce`, `TC_Stool`, `PH_CafeRoundTable`, `CT_P_BladeSign`, and glowing `2150 K` `CT_P_LanternString`s — always preserving a **clear `3.4 m` central pedestrian spine** and anchoring awnings/trays strictly to placed stalls so nothing floats.
  - **Transit & Informal Shelters**: `TC_Shelter`, `TC_Kiosk`, `UR_Bench`, `TC_CallBox` in civic/Reach districts; corrugated `HW_UnderDeckShelter`, `PH_BarrelBrazier`, `MsTarpedCrate`, `MsSandbagBarrier` in Fray districts.
  - **Maintenance & Utility Yards** (`FU` 70%, `NA` 50%): `MsTarpedPallet`, `MsConcretePipe`, `MsCableReel`, `MsRustyBarrel`, `PH_PortableGenerator`, `MsConcreteBarrier`.
- **Structural Services & Tropical Decay**: Every non-abutment pier gets a vertical `HW_DrainDownspout` feeding a ground `UR_Inlet` catch basin; girders carry suspended `HW_CableTray`s and `2950 K` `TC_UnderLight`s; aged piers receive Megascans leak runoff stains, rust streaks, cracks, graffiti (suppressed in Concord `PA`), and hanging tropical vines/ferns (`MsHangingVine`, `MsLeatherFern`).

---

## 5. Seven-Pass Seeded Pipeline & Sim Output Contract

Each pass uses an independent `colony::Rng` stream derived via `colony::splitMix64(seed ^ kStreamSalt)`:
1. **Pass 1 (`Layout`)**: Expands standalone `InterchangeSpec`s or parses `astra_tcr` tile routes (`Expressway`, `NorthBridge`, `Ramp`, `Maglev`), computing exact 4 m station tangents, grades, curvatures, and superelevation.
2. **Pass 2 (`Piers`)**: Places abutments, single columns, hammerheads, double-column bents, maglev columns, and automatic street-straddling portal frames (`supportIndex = -1`).
3. **Pass 3 (`Superstructure`)**: Places `CT_X_Deck`, `CT_X_Ramp`, `CT_X_Joint`, `CT_X_Gantry`, `CT_X_MagTrack`/`Platform`/`Canopy`, Jersey barriers, continuous noise walls, gore attenuators, and road lamps with acyclic `supportIndex < index` and RimWorld/UR HP (`300` / `600`).
4. **Pass 4 (`Surfaces`)**: Assigns `18 m` primary + `7 m` detail secondary scan layers from `variantGroups` in `highway_textures.json` (keeping every single variant strictly `< 25%` share).
5. **Pass 5 (`UnderDeck`)**: Populates bay clusters, downspouts, cable trays, under-deck lights, clearance signs, weathering decals, and pier overgrowth with full street/door/pier/sibling collision checks.
6. **Pass 6 (`WalkableCells`)**: Emits metric `WalkableDeckCell` records (`cellX, cellY, level, deckZ, groundZ, slopeX, slopeY, vehiclePassable, pawnPassable, isRampPortal, isUnderDeckCover`) for `ColonySim`'s multi-level pathfinder.
7. **Pass 7 (`Stats`)**: Computes deterministic telemetry (excluding wall-clock `elapsedMs` from serialized JSON for byte-identical determinism).
