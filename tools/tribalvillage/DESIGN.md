# Tropical Clan Village — Procedural Rules, Kit & Material Design

A grounded, photoreal tropical clan settlement generator and tiling PBR material library for Rim3D's wet tropical biomes (far-future fray world, year 6650). It replaces the placeholder square grid of wooden rooms (`ref/settlements.md`) with a lived-in, seed-driven vernacular village suited to all three clan factions (`ClanGentle`, `ClanFierce`, `ClanSavage`), scaling from 8 to 30 residents and reacting to shoreline water and terrain slope.

---

## 1. Visual & Cultural Grounding

The village blends Southeast Asian stilt longhouses and saddle-ridge roofs, Pacific open-sided cook pavilions and woven pandanus screens, and Amazonian round maloca earth huts and swidden gardens into one coherent fray-world clan tradition:

- **Materials on hand**: green-to-honey culm bamboo, split-bamboo wall laths, woven pandanus and rattan mats, deep layered palm-leaf and cogon-grass thatch, laterite earth plaster (wattle-and-daub) on dry-ground walls, and adze-hewn carved dark tropical hardwood on main posts, bargeboards, totems and dugout canoes.
- **Fray-world trace**: occasional salvaged alloy or corrugated sheet wired onto a worn roof slope (`TV_ScrapPatch`)—no plastic sci-fi, no modern concrete, no fantasy silhouettes.
- **Climate wear**: monsoon rain streaking under eaves, mossy lower thatch courses, mud splash at post bases, sun-bleached upper ridges, soot darkening over cook hearths, and damp green patina near water.
- **Attuned shamans**: every village includes a raised shaman's dwelling (`ShamanHut`) with carved spirit posts and a resonance stone altar (`TV_ShrineAltar`), reflecting how clans revere the attuned (`ref/lore_excerpt.md`).

---

## 2. Metric Grid, Coordinates & Raised Stilt Floors

### 2.1 Grid & Piece Conventions
- **Grid**: `1.0 m` cells, `3.0 m` sim storeys (`level 0` ground datum `z = 0.0`, `level 1` at `z = 3.0 m`).
- **Walls**: `0.25 m` thick, centred on the cell's centre line. Doors occupy a single `1.0 m` wall cell (`0.90 m` clear opening).
- **Axes & Origins**: Units in metres, **Z up**, piece models face **`-Y`** at `yaw = 0`. Yaw rotates counter-clockwise about Z in quarter turns (`0, 90, 180, 270`) for all architectural and structural pieces. *(Pass 2)*: **Foliage pieces only** (`TV_PalmTrunk`, `TV_PalmCanopy`, `TV_Crop`, `TV_Shrub`) may use any whole-degree yaw (`0..359`) so palm fronds, banana leaves, and jungle understory fan organically around trunks without grid-aligned silhouettes. Every piece uses **bottom-centre (`B`)** of its local bounding box as its origin `(x, y, z)` in site metres, so bounding-box stand-ins and final meshes align identically.

### 2.2 Raised Stilt Floors in a 3 m Level Colony Sim
Real tropical stilt houses stand `0.9 m` to `1.6 m` off the earth (too low for a `1.8 m` pawn to walk underneath, and much lower than a `3.0 m` full storey). Watchtowers stand a full `3.0 m` high so guards see over palisades and roof ridges. Rim3D supports both cleanly without breaking the 1 m / 3 m navigation model:

| Structure Class | Sim `level` | Deck Height `deckZ` | Space Beneath | Pawn Access |
|---|---:|---:|---|---|
| Ground buildings (`MudHut`, `CookShelter`, `Workshop`, `Plaza`, `Garden`) | `0` | `0.00 m` (local ground) | None | Direct 1 m step through doorway / open side |
| Dry-ground stilt houses (`FamilyHut`, `Longhouse`, `ShamanHut`) | `0` | `0.90–1.00 m` | Non-walkable (visual storage: firewood, jars, shade) | `TV_Steps` (bamboo/hewn steps, 1.5× move cost) on the entry approach cell |
| Flood-zone stilt houses, over-water stilt huts *(Pass 2)* & `Granary` | `0` | `1.40–1.65 m` | Non-walkable (flood clearance / shallows pilings / rat-guard posts) | `TV_NotchedLog` or `TV_Steps` on dry bank / approach cell (over-water huts bridge to the bank via a `TV_Deck` walkway on `TV_Piling`s) |
| `CanoeLanding` pier | `0` | `0.60 m` over water | Non-walkable water / submerged pilings (`z = -1.2 m`) | Flush 1 m ramp cell joining the shoreline path |
| `WatchTower` platform | `0` below, `1` above | `0.00 m` & `3.00 m` | **Walkable** `level = 0` ground between 4 corner posts | `TV_Ladder` (`3.0 m` lashed bamboo ladder) linking a `level 0` cell to `level 1` (`z = 3.0 m`) |

**Pathfinding & Walkability Contract**:
1. For stilt houses on `level = 0`, every interior and veranda deck cell is marked walkable at `level = 0` with a per-cell visual surface elevation `walkZ = deckZ`.
2. Crossing between a ground cell (`walkZ ≈ 0`) and a deck cell (`walkZ >= 0.6 m`) is **blocked** along all perimeter edges *except* the portal edge containing `TV_Steps` or `TV_NotchedLog`. Pawns enter and leave exclusively via the steps/ladder and doorway cell.
3. On a `WatchTower`, the 4 corner cells at `level = 0` hold the corner posts (`Layer::Cell`), the interior cells remain walkable at `level = 0`, and the `TV_Ladder` cell provides a vertical portal to the `3×3 m` deck at `level = 1` (`z = 3.0 m`), enclosed by `TV_Railing` guards.
4. When a site slope (`slopeX`, `slopeY`) is present, each stilt post extends from `groundZ(x, y) - 0.25 m` (embedded footing) up to the building's level `deckZ`, so every interior floor remains flat and grid-aligned.

---

## 3. Inputs & Clan Differentiation

### 3.1 Generator Inputs (`VillageSpec`)
- `seed` (`uint64_t`): root deterministic seed.
- `clanKind` (`Gentle`, `Fierce`, `Savage`): maps directly to `ClanGentle`, `ClanFierce`, `ClanSavage`.
- `population` (`int`, default `16`, designed for `8..30`, clamped safely to `4..40`): drives bed count, longhouse length, hut count, cook shelters, granaries and plaza radius.
- `siteWidth`, `siteDepth` (`int` metres, default `44 × 44`, minimum `28 × 28`): the buildable settlement rectangle `[0, siteWidth) × [0, siteDepth)`.
- `waterEdge` (`None`, `North`, `South`, `East`, `West`): optional river or coastal shoreline along one side of the site.
- `slopeX`, `slopeY` (`float`, default `0.0f`, clamped to `[-0.04, 0.04]` m/m): gentle terrain grade hint; increases downhill stilt heights and biases water-edge drainage.

### 3.2 How Clan Kind Shapes the Village

| Trait | `ClanGentle` | `ClanFierce` | `ClanSavage` |
|---|---|---|---|
| **Layout feel** | Open, airy, welcoming plaza, generous spacing | Structured, guarded approach, bold ceremonial axis | Tight, irregular defensive cluster around fire |
| **Perimeter defences** | None (low bamboo/living garden hedges only) | Bamboo/timber palisade on landward flanks + main gate + 2 watchtowers | Full tight landward palisade + 1–2 gates + 2–3 watchtowers |
| **House construction** | More split-bamboo & woven-mat stilt houses, wide verandas | Balanced stilt hardwood/bamboo + mud-daub walls | More earth mud-daub huts, heavier timber posts, smaller verandas |
| **Decoration & wealth** | High: carved bargeboards, finials, trader awning, water jars, large gardens | Medium: war totems, red-ochre gable horns, drying racks, medium gardens | Low tidiness, raw: charcoal/ochre totems, scrap patches, compact gardens |
| **Grime range** | `0.20 – 0.45` | `0.35 – 0.65` | `0.55 – 0.85` |
| **Pigment accent** | Warm ochre, indigo-slate, lime chalk | Deep red-ochre, charcoal, pale lime | Soot charcoal, iron-red ochre, weathered ash |

---

## 4. Six-Pass Seeded Shape Grammar

Each pass derives its own independent `colony::Rng` via `colony::splitMix64(seed ^ kPassSalt)`, so tuning clutter or wear never reshuffles plot footprints or paths.

### Pass 1 — Site Analysis (`kPassSite`)
1. **Water strip**: if `waterEdge != None`, reserve a `5 m` water strip along that edge (`Water` layer). The next `7 m` inland is the **flood band** where ground huts are forbidden and stilt decks rise to `1.4–1.6 m`.
2. **Ground datum**: compute `groundZ(x, y)` from `slopeX`/`slopeY` (centred at `0.0` in the plaza, dipping `-0.15 m` at the shoreline bank).
3. **Plaza centre**: placed near the centre of the dry buildable area, pulled ~2 m toward the inland side when water is present. Radius `4.5 m` (pop ≤ 12), `5.2 m` (pop 13–22), `6.0 m` (pop ≥ 23), slightly tighter for `ClanSavage`.
4. **Zone vectors**: define `waterDir` (toward water, or `South` if none), `inlandDir` (opposite `waterDir` — preferred for gardens and longhouse), and main landward approach side (for the palisade gate).

### Pass 2 — Plot Allocation & Massing (`kPassPlots`) *(Updated Pass 2)*
Buildings are reserved on a 1 m planning grid (`Empty, Water, Plaza, Path, Building, DoorApproach, Garden, Palisade, Landing, WorkYard, KinYard`) with a minimum `2 m` clearance between structures. Rather than placing huts on one uniform circle around the plaza, Pass 2 organises the settlement into lived-in compounds along branching lanes that scale naturally to both `44×44 m` and `56×56 m` (`pop = 30`) sites:

1. **`Plaza`**: circular swept-earth clearing (`TV_GroundPatch` disc + soft `TV_Mud` verge disc) with central `TV_FirePit`, offset `TV_TradeMat`, log benches, torches, and carved clan totems.
2. **`CanoeLanding` & Over-Water Stilt Huts *(Pass 2)*** (when `waterEdge != None`):
   - `3 × 6 m` timber pier extending `4 m` into the water strip and `2 m` onto the bank, with a moored dugout canoe alongside and `1–2` additional `TV_Canoe` dugouts pulled up onto the dry bank flanking the landing.
   - `1` to `3` over-water stilt `FamilyHut`s (`4×4 m`, `deckZ = 1.45–1.65 m`) standing on submerged `TV_Piling`s out over the shallows, linked back to the dry bank by a plank `TV_Deck` walkway on pilings and `TV_Steps`.
3. **`Longhouse`** (1 per village): prestigious communal hall & barracks facing the plaza from the inland side (`7×5`, `8×5`, or `9×6 m`; `6–10` beds, front covered veranda, carved corner posts, carved door frame, steep saddle roof with upswept gable ends).
4. **Work Yard Compound *(Pass 2)***: `CookShelter` (`1–2`, `4×4 m`), open beaten-earth `WorkYard` (`4×4 m` with `TV_DryingRack`, `TV_Mortar` grain-pounding mortar, `TV_WoodStack`, `TV_BasketPile`, `TV_WaterJar`), `Granary` (`1–2`, `3×4 m`, `deckZ = 1.55 m` with rat guards & miniature saddle roof), and `Workshop` (`4×5 m`) clustered together into one functional yard.
5. **Headman's House & Residential Kin Groups *(Pass 2)***:
   - One larger **Headman's `FamilyHut`** (`5×5` or `6×5 m`, taller stilts `1.40–1.65 m`, veranda, carved door frame & front posts, `4` beds).
   - `2` to `4` **Kin Groups** anchored along secondary branch paths at varied distances across the site; each cluster places `2–4` huts (`FamilyHut` & `MudHut`) sharing a beaten-earth kin yard disc (`TV_GroundPatch`), with varied footprints (`4×4`, `5×4`, `4×5`, `5×5`), staggered setbacks, varied stilt heights (`0.85–1.55 m`), and all four quarter-turn yaws facing their shared kin yard or branch lane.
6. **`ShamanHut`** (1): `4×4 m` raised hut (`deckZ = 1.25–1.55 m`) on a quiet flank with carved posts, steep conical thatch roof, bed, and `TV_ShrineAltar`.
7. **`AnimalPen` *(Pass 2)*** (`1`, or `2` on `56×56 m` sites): `5×4 m` bamboo-hurdle fenced paddock with trampled mud ground, open thatch lean-to shade shelter, clay water trough, and feed baskets.
8. **`WatchTower`** (`0–1` Gentle, `2–3` Fierce, `3` Savage): `3×3 m` full-storey lookout (`level 0` posts + `TV_Ladder` + `level 1` deck at `z = 3.0 m`) placed directly on the built village perimeter to guard the palisade.
9. **Tight Village-Hugging `Palisade` & `Gate` *(Pass 2)*** (`ClanFierce` and `ClanSavage`): instead of enclosing empty grass out to the site edge, the palisade bounding box is computed tightly from the actual built village + work yard + animal pen + watchtowers (`2 m` pad for Savage, `3 m` for Fierce), stopping at the water edge. Main `TV_Gate` sits on the landward approach; any secondary path to outer gardens or shoreline opens cleanly into a `TV_Gate`.
10. **`Garden` *(Pass 2)*** (`2–5` plots, `5×4` to `6×4 m`): placed on the open inland side (outside the tight palisade for fortified clans, connected by a path through a gate), with visible parallel raised tilled earth rows (`TV_GardenBed`) separated by furrows and planted with multi-piece taro clumps, banana plants, and cassava stems.

### Pass 3 — Continuous Swept-Earth Paths & Guaranteed Reachability (`kPassPaths`) *(Updated Pass 2)*
- BFS carves primary spines (plaza → main gate + 4 m outer trail, plaza → canoe landing, plaza → work yard, plaza → each kin-yard centre) and secondary connectors to every building's `doorApproach` cell (including the dry-bank steps of over-water stilt huts, animal pens, and gardens).
- *(Pass 2)* Contiguous horizontal (`yaw = 0`) and vertical (`yaw = 90`) path cells are merged into maximal **continuous `plane` strips** (`length` in `size.x`, `width = 1.65 m` on main spines / `1.25 m` on secondary lanes) at a uniform height cleanly above ground (`z = groundZ + 0.018 m`), layered over a wider softer `TV_Mud` verge margin strip (`z = groundZ + 0.007 m`). Dry-ground datum stays `>= 0.0 m` on flat sites so paths never sink into the ground plane near water. The plaza remains a single `disc` (`z = groundZ + 0.022 m`) over a soft `TV_Mud` verge disc.

### Pass 4 — Building Assembly (`kPassBuild`) *(Updated Pass 2)*
Each structure is instantiated in strict structural dependency order (`parent < childIndex`):
1. **Substructure (`Layer::Substructure`)**: plain weathered hardwood (`TV_Timber`) pilings/stilts or `TV_Bamboo` stilts (`parent = -1`), rat guards (`parent = post`), `TV_Timber` floor bearer beams (`parent = post`).
2. **Floor & Access (`Layer::Floor`)**: `1×1 m` decks (`TV_BambooSlat` or `TV_Timber`, `parent = nearest stilt`), over-water bridge walkway decks, entry steps / notched log / 3 m ladder (`parent = entry deck` or `corner post`).
3. **Envelope & Interior (`Layer::Cell` — strictly exclusive per `(x, y, level)`)**:
   - Plain `TV_Corner_A/B` (`TV_Timber`/`TV_Bamboo`) on ordinary huts; `TV_PostCarved` (`TV_CarvedWood`) reserved exclusively for Longhouse, ShamanHut, and Headman's house.
   - Plain timber (`TV_WallTimber` using `TV_Timber`), bamboo slat, woven mat, and wattle-and-daub mud walls; carved door frames (`TV_Door_B` using `TV_CarvedWood`) reserved exclusively for prestigious buildings.
   - Interior beds, hearths, craft benches, shaman altar — avoiding the cell immediately inside the doorway.
4. **Steep Deep Roofs, Upswept Saddle Prows & Ridge Caps (`Layer::Roof`) *(Pass 2)***:
   - All thatch roofs use **49°–55° steep monsoon pitch** (`roofH = 0.58–0.68 × crossSpan`, conical `coneH = 1.22–1.32 × radius`) with deep low overhanging eaves (`1.55–1.65 m` total overhang, `roofZ = deckTopZ + wallH - 0.52 m`).
   - **Longhouse & Granary saddle roofs**: multi-bay steep `TV_RoofSaddle` (`gable`) plus **two tilted upswept gable end prows** (`pyramid` tilted `-21°` outward along the ridge axis so both ends sweep dramatically upward and outward beyond the gable walls, crowned by carved `TV_GableFinial`s).
   - **Mandatory `TV_RidgeCap`**: emitted on every single gable, saddle, and hip roof (including `FamilyHut` hips, `CookShelter`, `Workshop`, `WatchTower`, and `AnimalPen` lean-to).

### Pass 5 — Clutter, Props & Jungle Clearing Foliage (`kPassClutter`) *(Updated Pass 2)*
- **Plaza & Work Yards**: stone-ringed `TV_FirePit`, `TV_TradeMat`, plain `TV_Timber` log benches, carved `TV_Totem_A/B` poles, `TV_TorchPost`s, `TV_DryingRack`s, `TV_Mortar` grain-pounding mortar, `TV_WaterJar`s, `TV_WoodStack`s, `TV_BasketPile`s.
- **Waterfront**: moored `TV_Canoe` at pier plus `1–2` `TV_Canoe`s pulled up onto the dry bank.
- **Real Foliage Stand-Ins & Surrounding Jungle Ring *(Pass 2)***:
  - **Coconut/betel palms**: tilted `TV_Timber` cylinder trunk (`4°–10.5°` lean) + `10–12` arching/drooping thin `box` fronds (`TV_PalmCanopy`) in upper & lower tiers fanned round by whole-degree yaw.
  - **Rainforest broadleaf canopy trees**: sturdy `TV_Timber` trunk (`5.2–7.6 m`) + `5` overlapping flattened `disc` canopy boughs.
  - **Banana plants**: short cylinder pseudostem + `5` drooping broad paddle-leaf `box` pieces.
  - **Shrubs, taro & cassava**: low radiating clusters of `4–5` tilted broad-leaf `box` pieces (`TV_Shrub`, `TV_Crop`).
  - A **dense perimeter jungle ring** (`24–34` palms/rainforest trees + `20–30` banana/fern clumps) surrounds the outside of the village / palisade so the settlement sits inside a tropical clearing, plus `5–7` shade palms inside yards.

### Pass 6 — Wear, Grime & Tint Palette (`kPassWear`)
- Rolls per-building `grime` around the clan mean (`±0.15`), boosted `+0.10` inside the flood band.
- Selects A vs B worn mesh variants (dirtier huts get more `TV_WallBamboo_B`, `TV_WallMud_B`, `TV_RoofGable_B`, and `TV_ScrapPatch`).
- Assigns linear RGB `tint` per piece from natural tropical material palettes (golden-straw to rain-darkened brown thatch; pale-green to silvered-honey bamboo; warm laterite to umber earth; clan-painted wood trims) and small organic `tilt` (`±1.5°` on rustic posts/torches/fences, `0°` on load-bearing decks/walls).

---

## 5. Hit Points, Structural Collapse, Fire & Save Format

### 5.1 RimWorld Baseline Numbers
All HP values derive from RimWorld's `Wall = 300`, `Door = 160`, and Rim3D's kit material rules (`ShopRow.h`, `UrbStreet_DESIGN.md`):

| Material Class | RimWorld / Rim3D Basis | Stuff Factor | Wall / Structural HP | Door HP | Dressing HP | Flammability |
|---|---|---:|---:|---:|---:|---:|
| **Structural & Carved Hardwood (`TV_Timber`, `TV_CarvedWood`) *(Pass 2)*** | RimWorld `WoodLog` | `0.65` | `195` | `104` | `110–150` | `1.0` (`0.3` wet piling) |
| **Wattle-and-Daub (`TV_Mud`)** | Earth plaster (`EarthDaub`, below `ShopRow` rendered block `0.80`, above wood `0.65`) | `0.70` | `210` | — | `60` (clay jars) / `150` (hearth) | `0.15` (`0.0` fired clay/hearth) |
| **Whole Bamboo (`TV_Bamboo`)** | Structural culm / palisade (`0.55` of `Wall`) | `0.55` | `165` (`160` palisade) | — | `70–90` | `1.1` |
| **Split Bamboo (`TV_BambooSlat`)** | Light wall lath (matches Rim3D timber dressing `100`) | `0.33` | `100` | `104` | `120` (deck) | `1.2` |
| **Plant Fibre (`TV_Thatch`, `TV_WovenMat`)** | Brief & `ShopRow` cloth/plant-fibre baseline | — | `60` | — | `60` | `1.8` thatch / `1.4` mat |
| **Salvaged Alloy (`TV_ScrapPatch`)** | Rim3D steel dressing | — | — | — | `150` | `0.0` |
| **Stone / Hearth (`Stone`)** | Rim3D masonry/stone | — | — | — | `250` | `0.0` |

### 5.2 Dependency Collapse (`hit`)
- Piece indices are zero-based globally across all buildings concatenated (`Village::buildings_`).
- Every piece stores a primary `parent_` (global index `< self`, or `-1` if grounded) and up to 3 additional structural supports (`otherSupport_`, `thirdSupport_`, `fourthSupport_`, used on multi-post beams, decks, and roofs).
- `hit(village, index, amount)` subtracts `amount` (clamped at `0`). When a piece transitions to `0 HP`, a single forward pass breaks any intact piece whose `parent_` OR any active support (`otherSupport_`, `thirdSupport_`, `fourthSupport_`) just broke—and cascades cleanly to its own dependents (e.g., breaking a stilt post drops its deck/corner post → walls & roof bay → ridge cap, fascia, finials, and interior beds!). Returns all broken global indices.

### 5.3 Fire Propagation (`flammability`, `fireTargets`)
Thatch villages are acutely vulnerable to fire—a key tactical and survival feature in Rim3D:
- `flammability(piece)` returns `0.0` to `1.8` per the table above.
- `fireTargets(village, index)` returns intact flammable neighbour global indices in priority order:
  1. **Upward climb** (`dz > 0.2 m`, `dXY <= 2.2 m`, `dz <= 3.5 m`): wall fire flashes straight into palm thatch eaves.
  2. **Thatch ember jump** (when source `flammability >= 1.5`, `dXY <= 4.5 m`, `|dz| <= 3.0 m`): burning palm thatch throws windborne embers onto nearby roofs and palisades.
  3. **Lateral spread** (`dist3D <= 2.5 m`): flame walks along bamboo walls, verandas, fences and drying racks.
  4. **Falling embers** (`dz < -0.2 m`, `dXY <= 2.0 m`, `dz >= -3.5 m`): burning roof sections ignite mats and furniture below.

### 5.4 Save Format (`Save`, `save`, `restore`)
- Villages are generated on map creation from `(VillageSpec, seed)`.
- Saves store **only** `VillageSpec` (seed, clan kind, population, site rect, water edge, slope) plus a sparse ascending vector of `(globalPieceIndex, remainingHp)` for pieces with `hp < maxHp` (`Damage`).
- `restore` regenerates the exact village from `spec`, validates indices (in-bounds, strictly ascending, `0 <= hp <= maxHp`), applies damaged HP, and replays dependency collapse so broken posts never leave floating roofs. Invalid save data returns `false` without mutating the output village.

---

## 6. Piece Register (66 Distinct Authored Pieces) *(Updated Pass 2)*

All origins are **B** (bottom-centre of local bounding box), facing `-Y`, Z up. Dimensions are nominal `X × Y × Z` in metres. *(Pass 2)*: All plain structural wood now uses **`TV_Timber`**; **`TV_CarvedWood`** is restricted strictly to `TV_PostCarved`, `TV_Door_B`, `TV_EaveFascia`, `TV_GableFinial_A/B`, `TV_ShrineAltar`, and `TV_Totem_A/B`.

### TV_1 • Substructure, Stilts & Access (12 pieces)
| Mesh | Part | Size (m) | Shape | Material | HP | Flam | Description |
|---|---|---|---:|---|---:|---:|---|
| `TV_Post_A` | `TV_Post` | `0.23×0.23×1.50` | `cylinder` | `TV_Timber` | 195 | 1.0 | Adze-hewn hardwood stilt post with bark-stripped foot |
| `TV_Post_B` | `TV_Post` | `0.24×0.24×1.50` | `cylinder` | `TV_Bamboo` | 165 | 1.1 | Lashed structural bamboo stilt post |
| `TV_PostCarved` | `TV_PostCarved` | `0.28×0.28×2.60` | `cylinder` | `TV_CarvedWood` | 195 | 1.0 | Ceremonial carved hardwood main post (longhouse / shaman / headman) |
| `TV_Beam_A` | `TV_Beam` | `1.00×0.18×0.18` | `cylinder_x` | `TV_Timber` | 150 | 1.1 | Hewn hardwood floor bearer / tie beam |
| `TV_Deck_A` | `TV_Deck` | `1.00×1.00×0.16` | `box` | `TV_BambooSlat` | 120 | 1.2 | Split-bamboo 1×1 m stilt deck tile with rattan ties |
| `TV_Deck_B` | `TV_Deck` | `1.00×1.00×0.16` | `box` | `TV_Timber` | 150 | 1.0 | Weathered hardwood plank 1×1 m deck tile (longhouse / pier / walkway) |
| `TV_RatGuard` | `TV_RatGuard` | `0.62×0.62×0.06` | `disc` | `TV_Timber` | 80 | 0.8 | Circular timber rodent-guard disc fitted on granary stilts |
| `TV_Steps` | `TV_Steps` | `0.96×1.05×0.95` | `box` | `TV_Timber` | 130 | 1.0 | Wide timber entry steps (low stilts & over-water walkways) |
| `TV_NotchedLog` | `TV_NotchedLog` | `0.42×1.05×1.45` | `box` | `TV_Timber` | 120 | 1.0 | Traditional notched single-log ladder (high stilts / granary) |
| `TV_Ladder` | `TV_Ladder` | `0.55×0.16×3.00` | `box` | `TV_Bamboo` | 90 | 1.1 | 3.0 m lashed bamboo vertical ladder (level 0 → level 1) |
| `TV_Piling` | `TV_Piling` | `0.24×0.24×2.20` | `cylinder` | `TV_Timber` | 195 | 0.3 | Wet-cured ironwood water piling with waterline moss |
| `TV_PierRamp` | `TV_PierRamp` | `1.00×1.00×0.48` | `box` | `TV_Timber` | 140 | 0.8 | Sloped timber plank bridge joining shoreline to pier deck |

### TV_2 • Walls, Corners & Openings (15 pieces)
| Mesh | Part | Size (m) | Shape | Material | HP | Flam | Description |
|---|---|---|---:|---|---:|---:|---|
| `TV_WallBamboo_A` | `TV_WallBamboo` | `1.00×0.25×2.50` | `box` | `TV_BambooSlat` | 100 | 1.2 | Neat vertical split-bamboo wall cell with rattan lashings |
| `TV_WallBamboo_B` | `TV_WallBamboo` | `1.00×0.25×2.50` | `box` | `TV_BambooSlat` | 100 | 1.2 | Weathered patched split-bamboo wall with split canes |
| `TV_WallMat_A` | `TV_WallMat` | `1.00×0.25×2.50` | `box` | `TV_WovenMatOpen` | 60 | 1.4 | Open-weave rattan wall screen on bamboo frame |
| `TV_WallMat_B` | `TV_WallMat` | `1.00×0.25×2.50` | `box` | `TV_WovenMat` | 60 | 1.4 | Tight diagonal-twill pandanus privacy wall panel |
| `TV_WallMud_A` | `TV_WallMud` | `1.00×0.25×2.50` | `box` | `TV_Mud` | 210 | 0.15 | Smooth hand-plastered laterite wattle-and-daub wall |
| `TV_WallMud_B` | `TV_WallMud` | `1.00×0.25×2.50` | `box` | `TV_Mud` | 210 | 0.15 | Rain-eroded earth plaster wall showing inner twig wattle |
| `TV_WallTimber` | `TV_WallTimber` | `1.00×0.25×2.50` | `box` | `TV_Timber` | 195 | 1.0 | Adze-dressed plain hardwood plank wall (longhouse / headman) |
| `TV_Corner_A` | `TV_Corner` | `0.26×0.26×2.50` | `cylinder` | `TV_Timber` | 195 | 1.0 | Structural plain hardwood corner post closing two wall lines |
| `TV_Corner_B` | `TV_Corner` | `0.26×0.26×2.50` | `cylinder` | `TV_Bamboo` | 165 | 1.1 | Bundled bamboo corner post with rattan cross-lashing |
| `TV_Window_A` | `TV_Window` | `1.00×0.25×2.50` | `box` | `TV_BambooSlat` | 90 | 1.2 | Split-bamboo wall with propped top-hung rain shutter |
| `TV_Window_B` | `TV_Window` | `1.00×0.25×2.50` | `box` | `TV_Mud` | 160 | 0.25 | Mud wall with wooden lintel and rattan lattice window |
| `TV_Door_A` | `TV_Door` | `1.00×0.25×2.50` | `box` | `TV_BambooSlat` | 104 | 1.1 | Split-bamboo framed clan doorway with woven leaf |
| `TV_Door_B` | `TV_Door` | `1.00×0.25×2.50` | `box` | `TV_CarvedWood` | 104 | 1.0 | Carved hardwood ceremonial door frame (longhouse / shaman / headman) |
| `TV_Railing_A` | `TV_Railing` | `1.00×0.14×1.00` | `box` | `TV_Bamboo` | 80 | 1.1 | Cross-lashed bamboo veranda / watchtower rail |
| `TV_Railing_B` | `TV_Railing` | `1.00×0.14×1.00` | `box` | `TV_Timber` | 110 | 1.0 | Plain hewn hardwood balustrade (longhouse / headman porch) |

### TV_3 • Roofs, Ridges & Eave Trim (10 pieces)
| Mesh | Part | Size (m) | Shape | Material | HP | Flam | Description |
|---|---|---|---:|---|---:|---:|---|
| `TV_RoofGable_A` | `TV_RoofGable` | `bayW×bayD×steep` | `gable` | `TV_Thatch` | 60 | 1.8 | Steep 50–55° overhanging layered palm-thatch pitched gable roof |
| `TV_RoofGable_B` | `TV_RoofGable` | `bayW×bayD×steep` | `gable` | `TV_Thatch` | 60 | 1.8 | Moss-darkened, rain-weathered steep pitched thatch gable roof |
| `TV_RoofHip_A` | `TV_RoofHip` | `bayW×bayD×steep` | `pyramid` | `TV_Thatch` | 60 | 1.8 | Steep 49–53° four-slope hip palm-thatch roof with deep eaves |
| `TV_RoofSaddle` | `TV_RoofSaddle` | `bayW×bayD×steep` | `gable`/`pyramid` | `TV_Thatch` | 60 | 1.8 | Steep saddle-ridge thatch roof + tilted upswept gable end prows *(Pass 2)* |
| `TV_RoofCone` | `TV_RoofCone` | `bayW×bayD×steep` | `cone` | `TV_Thatch` | 60 | 1.8 | Steep 51–54° conical palm-thatch roof (mud hut, shaman hut) |
| `TV_RidgeCap` | `TV_RidgeCap` | `len×0.36×0.34` | `cylinder_x` | `TV_Thatch` | 60 | 1.8 | Tightly bound palm-fibre waterproof ridge roll (on every gable & hip) |
| `TV_EaveFascia` | `TV_EaveFascia` | `len×0.12×0.30` | `box` | `TV_CarvedWood` | 100 | 1.0 | Carved hardwood bargeboard / eave valence trim |
| `TV_GableFinial_A` | `TV_GableFinial` | `0.22×0.22×1.05` | `box` | `TV_CarvedWood` | 80 | 1.0 | Crossed ridge horns with carved bird motif (gentle/ceremonial) |
| `TV_GableFinial_B` | `TV_GableFinial` | `0.26×0.26×1.20` | `box` | `TV_CarvedWood` | 80 | 1.0 | Tall jagged carved ridge spike / ochre war finial |
| `TV_ScrapPatch` | `TV_ScrapPatch` | `1.15×0.85×0.06` | `box` | `Stone` | 150 | 0.0 | Salvaged dull corrugated alloy sheet lashed over leaky thatch |

### TV_4 • Furniture, Hearths & Workstations (10 pieces)
| Mesh | Part | Size (m) | Shape | Material | HP | Flam | Description |
|---|---|---|---:|---|---:|---:|---|
| `TV_BedMat_A` | `TV_BedMat` | `0.86×0.92×0.14` | `box` | `TV_WovenMat` | 60 | 1.4 | Rolled pandanus sleeping mat with woven head bolster |
| `TV_BedMat_B` | `TV_BedMat` | `0.88×0.92×0.42` | `box` | `TV_Bamboo` | 80 | 1.2 | Low split-bamboo sleeping cot with pandanus top mat |
| `TV_Hearth` | `TV_Hearth` | `0.96×0.96×0.34` | `disc` | `TV_Mud` | 150 | 0.0 | Clay cook hearth box with stone pot-rests and wood ash |
| `TV_FirePit` | `TV_FirePit` | `2.40×2.40×0.34` | `disc` | `Stone` | 250 | 0.0 | Central communal stone-ringed fire pit & stacked logs |
| `TV_Bench` | `TV_Bench` | `1.75×0.44×0.42` | `cylinder_x` | `TV_Timber` | 120 | 1.0 | Split hardwood log bench around the plaza or veranda |
| `TV_CraftBench` | `TV_CraftBench` | `1.85×0.80×0.84` | `box` | `TV_Timber` | 130 | 1.0 | Bowyer / weaver / carpenter worktable with pegged joints |
| `TV_TradeMat` | `TV_TradeMat` | `2.10×2.10×0.06` | `box` | `TV_WovenMat` | 60 | 1.3 | Patterned woven trader's exchange mat (marks trader spot) |
| `TV_DryingRack` | `TV_DryingRack` | `1.80×0.62×1.48` | `box` | `TV_Bamboo` | 70 | 1.3 | Bamboo A-frame drying rack for fish, cassava and hides |
| `TV_ShrineAltar` | `TV_ShrineAltar` | `0.92×0.72×1.10` | `box` | `TV_CarvedWood` | 150 | 0.8 | Carved shaman offering table with smooth resonance stone |
| `TV_Mortar` *(Pass 2)* | `TV_Mortar` | `0.54×0.54×0.72` | `cylinder` | `TV_Timber` | 110 | 0.9 | Hollowed hardwood grain-pounding mortar & pestle in work yards |

### TV_5 • Storage, Lighting & Clan Totems (7 pieces)
| Mesh | Part | Size (m) | Shape | Material | HP | Flam | Description |
|---|---|---|---:|---|---:|---:|---|
| `TV_WaterJar_A` | `TV_WaterJar` | `0.50×0.50×0.66` | `cylinder` | `TV_Mud` | 60 | 0.0 | Wide-mouth fired clay rainwater catchment jar under eaves |
| `TV_WaterJar_B` | `TV_WaterJar` | `0.42×0.42×0.76` | `cylinder` | `TV_Mud` | 60 | 0.0 | Tall narrow-neck clay water & ferment storage amphora |
| `TV_BasketPile` | `TV_BasketPile` | `0.82×0.76×0.64` | `cylinder` | `TV_WovenMatOpen` | 60 | 1.4 | Nested rattan grain baskets and cassava hampers |
| `TV_WoodStack` | `TV_WoodStack` | `1.20×0.58×0.72` | `box` | `TV_Timber` | 90 | 1.5 | Split seasoned firewood & spare timber logs |
| `TV_TorchPost` | `TV_TorchPost` | `0.20×0.20×1.95` | `cylinder` | `TV_Bamboo` | 70 | 1.2 | Resin-cupped bamboo torch post lighting paths & plaza |
| `TV_Totem_A` | `TV_Totem` | `0.42×0.42×3.50` | `cylinder` | `TV_CarvedWood` | 195 | 0.9 | Carved ancestor & spirit guardian pole (ochre/lime accents) |
| `TV_Totem_B` | `TV_Totem` | `0.44×0.44×3.60` | `cylinder` | `TV_CarvedWood` | 195 | 0.9 | Fierce painted clan boundary / war-trophy totem pole |

### TV_6 • Defences, Fences & Watercraft (6 pieces)
| Mesh | Part | Size (m) | Shape | Material | HP | Flam | Description |
|---|---|---|---:|---|---:|---:|---|
| `TV_Palisade_A` | `TV_Palisade` | `1.00×0.25×2.55` | `box` | `TV_Bamboo` | 160 | 1.1 | Sharpened double-row giant bamboo defensive palisade |
| `TV_Palisade_B` | `TV_Palisade` | `1.00×0.25×2.55` | `box` | `TV_Timber` | 195 | 1.0 | Heavy sharpened hardwood log palisade with cross-rail |
| `TV_Gate` | `TV_Gate` | `1.00×0.34×2.80` | `box` | `TV_Timber` | 195 | 1.0 | Lashed hardwood gatehouse frame & swinging leaf |
| `TV_Fence_A` | `TV_Fence` | `0.98×0.16×1.10` | `box` | `TV_Bamboo` | 70 | 1.2 | Low split-bamboo woven garden & animal-pen hurdle fence |
| `TV_Fence_B` | `TV_Fence` | `0.96×0.34×1.05` | `box` | `Plant` | 60 | 0.9 | Living tropical hedge of trimmed bamboo & flowering shrub |
| `TV_Canoe` | `TV_Canoe` | `3.50×0.82×0.52` | `box` | `TV_Timber` | 130 | 0.9 | Hollowed ironwood dugout river canoe (moored & beached on bank) |

### TV_7 • Foliage & Crops (6 pieces) *(Updated Pass 2)*
| Mesh | Part | Size (m) | Shape | Material | HP | Flam | Description |
|---|---|---|---:|---|---:|---:|---|
| `TV_Crop_A` | `TV_Crop` | multi-leaf | `box` | `Plant` | 40 | 0.7 | Taro broadleaf clump (radiating tilted leaves on raised bed row) |
| `TV_Crop_B` | `TV_Crop` | stem+leaves | `cylinder`+`box` | `Plant` | 50 | 0.7 | Fruiting banana stool (short trunk + 5 arching paddle leaves) |
| `TV_Crop_C` | `TV_Crop` | stem+clump | `cylinder`+`box` | `Plant` | 40 | 0.8 | Woody cassava stem topped with palmate leaf cluster |
| `TV_PalmTrunk` | `TV_PalmTrunk` | `0.32×0.32×5.5` | `cylinder` | `TV_Timber` | 150 | 0.9 | Tilted palm trunk (`4–10°` lean) or tall rainforest hardwood trunk |
| `TV_PalmCanopy` | `TV_PalmCanopy` | frond/bough | `box`/`disc` | `Plant` | 60 | 1.0 | Drooping palm fronds (`10–12` per palm) or multi-lobe jungle boughs |
| `TV_Shrub` *(Pass 2)* | `TV_Shrub` | low clump | `box` | `Plant` | 40 | 0.8 | Low tropical fern & rainforest understory shrub clump |

*Site terrain stand-in overlays (`TV_GroundPatch`, `TV_WaterPatch`, `TV_GardenBed`) are landscape decals/terrain stamps in Unreal rather than authored static meshes; the kit totals **66 distinct authored meshes** (69 entries including terrain stamps), cleanly inside the 40–70 piece budget.*

---

## 7. Procedural Texture Library & Unreal Disk Budget *(Updated Pass 2)*

### 7.1 Shared Tiling PBR Materials (`textures/make_textures.py`)
All **8** materials are generated deterministically in pure Python (`numpy` + `Pillow`) with exact periodic / wrap-around synthesis (no mirroring), output five PBR maps each (`BaseColor` sRGB, OpenGL `+Y` `Normal`, `ORM`, 16-bit `Height`, RGBA `Mask`), and write `tile_sizes.json` next to the maps for automated world-space tiling:

| Material | Tile Size (m) | Resolution | Texel Density | Structure & Mapping Notes |
|---|---:|---:|---:|---|
| `TV_Thatch` *(Pass 2)* | `2.0 × 2.0` | `2048²` | `1024 px/m` | Irregular overlapping attap palm-leaf panels with wavy frayed lower edges of varied length, individual splayed leaf strands/midribs, sun-bleached silver-grey highlights, russet fronds, dark brown troughs & green-black moss; **V runs up slope** |
| `TV_Bamboo` *(Pass 2)* | `0.4 × 0.4` | `2048²` | `5120 px/m` | **Single round bamboo culm wrapping once around U** (real culm diameters `6–15 cm`, circumference `~0.20–0.47 m`, zero inter-culm stripes), **1 double-lipped nodal ring + pale powdery silica collar per `0.4 m` along V** |
| `TV_BambooSlat` | `2.0 × 2.0` | `2048²` | `1024 px/m` | 24 vertical flattened split-bamboo slats across U with dark shadow seams, node scars, and 4 horizontal twin-strip smoked-rattan binding lashings |
| `TV_Mud` *(Pass 2)* | `2.0 × 2.0` | `2048²` | `1024 px/m` | Hand-pressed smeared earth plaster with palm/finger sweeps, chopped straw binder, fewer finer shallow warm-umber shrinkage cracks, vertical rain runs, and subtle irregular eroded patches revealing mud-caked woven wattle twigs underneath |
| `TV_CarvedWood` *(Pass 2)* | `2.0 × 2.0` | `2048²` | `1024 px/m` | **6-band deep V-gouge & chisel-faceted hardwood trim sheet** with organic hand-carved wobble, continuous wood grain, worn bare convex ridges, and faded mineral pigments (red ochre, weathered lime white, soot black) trapped in recesses; used exclusively on carved posts, bargeboards, finials, totems, carved door frames & shaman altars |
| `TV_Timber` *(Pass 2 NEW)* | `2.0 × 2.0` | `2048²` | `1024 px/m` | Plain weathered split & hand-adzed tropical ironwood/teak planks and log faces: sun-bleached silver-grey grain highlights, warm aged heartwood, darker rain-soaked patina & checks; used for all plain structural wood (stilts, pilings, posts, beams, decks, benches, palisades, canoes, trunks) |
| `TV_WovenMat` *(Pass 2)* | `1.0 × 1.0` | `2048²` | `2048 px/m` | Fine pandanus-leaf **2/2 diagonal diamond-twill** weave with subtle natural vegetable-dyed accent strands (softened contrast, no harsh checkerboard) |
| `TV_WovenMatOpen` | `1.0 × 1.0` | `2048²` | `2048 px/m` | Coarser **split-rattan paired-cane basketweave** with airy dark shadow interstices for open tropical wall screens and baskets |

### 7.2 Unreal Engine Disk Budget (BC7 / BC5 / BC4 with Full Mip Chains)
In Unreal 5, 2048×2048 textures with full mip chains (`× 4/3` area) cost `5.333 MiB` (BC7/BC5) and 1024² optional BC4 Height maps cost `0.667 MiB`:

| Asset Category | Count | Format & Size | Cooked MiB |
|---|---:|---|---:|
| BaseColor (`sRGB`) | 8 | BC7 `2048²` + mips | `42.67 MiB` |
| Normal (`+Y` → UE `-Y` flip on import) | 8 | BC5 `2048²` + mips | `42.67 MiB` |
| ORM (`AO / Rough / Metal`) | 8 | BC7 `2048²` + mips | `42.67 MiB` |
| Mask (`Tint / Grime / Wear / Wet`) | 8 | BC7 `2048²` + mips | `42.67 MiB` |
| Height (optional POM/blending) | 8 | BC4 `1024²` + mips | `5.33 MiB` |
| **Total Cooked Texture Payload** | **40 maps** | **8 shared materials** | **`176.00 MiB`** |

With ~80–120 MiB of Nanite static meshes + fracture chunks for the 66-piece kit, the entire tropical village library fits under **~295 MiB** on disk.

### 7.3 Shader Instancing Strategy (Zero Unique Per-House Textures)
Each Unreal HISM instance receives 4 floats of Per-Instance Custom Data (`tint.r, tint.g, tint.b, grime`):
- **Tint**: `BaseColor = lerp(BaseColor, BaseColor * InstanceTint, Mask.R)` so one thatch or wood texture produces fresh golden straw, weathered grey-brown palm, and clan-painted ochre/indigo/charcoal trims.
- **Grime & Moss**: `Mask.G * InstanceGrime` blends damp tropical moss/soot darkening into roof troughs, post feet, and wall bases while pushing roughness upward (`+0.12`).
- **Wetness**: global rain state × `Mask.A` × sky exposure darkens albedo (`× 0.58`) and tightens roughness (down to `0.18–0.28` on bamboo and carved hardwood, staying matte `0.55+` on absorbent mud and thatch).

---

## 8. What to Do Next

1. **Compile, test & visual layout pass (Pass 2)**: compile `TribalVillage.cpp`, `village_cli.cpp` and `tests.cpp` under GCC 13 (`-Wall -Wextra -Wpedantic -Wshadow -Werror`) and MSVC (`/W4`), generate JSON dumps across all three clan kinds and water edges, and render Blender/Cycles layout views alongside 2048² texture swatches.
2. **Kit art production (`TV_1`–`TV_7`)**: commission the 64 GLB meshes + fracture chunks in batches, binding every mesh exclusively to the 7 shared `TV_*` materials (and landscape/foliage shaders for `Plant`/`Stone`).
3. **Sim settlement integration**: wire `colony::tribalvillage::generate()` into `Sim::buildSettlement` (`ref/settlements.md`) for tropical biomes—registering walls, doors, beds, campfires, trader spot, and raised-deck `walkZ` + step/ladder portals directly into the colony sim, and routing combat/fire hits through `hit()` and `fireTargets()`.
4. **Unreal HISM & fire FX bridge**: spawn per-mesh HISMs with custom tint/grime data, swap `0 HP` pieces to fracture chunks, and drive rapid roof-to-roof thatch fire particle emitters from `fireTargets`.
