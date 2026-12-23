# Astra art jobs: town hall and city kit (2026-12-20)

Briefs for every model and sound the town hall (`docs/design/town-hall.md`) and the city
(`docs/design/city-buildings.md`, `city-districts.md`) need. 32 model jobs (TH_1 to TH_4, CT_1 to CT_28, about 5
pieces each, 165 pieces) and 2 sound jobs (TH_S, CT_S). CT_20 to CT_28 (2026-12-20, third city version) add what
Thalassa's first three tiles need: the expressway, the maglev, the Lattice Spire and megablock facades, the Concord's
stone-and-gold pieces, checkpoints, street utilities, garrison and court furniture, and the Night Market. Written ready to run; nothing is queued yet (the PC test line
comes first).

## Running them (sneed's standing art rules)
- **Codex gpt-6.3-astra, HIGH effort, iterate to final quality** (sneed 2026-12-15). Never "one pass", never "lower
  detail". Passes per `tools/astra_final_quality.md`: A form, B surface, C inspection fixing every defect; D and E only
  for a fault still visible at game distance or a functional one; cap 5. When a concept picture is given, compare
  side by side every pass until it matches.
- **Small jobs, one at a time.** Each job here is one run. Run them through the PC queue side lane with
  `run_astra.py` (or `tools/presets/run_ft.ps1 -Batch <job>` for the TH jobs, which belong to the FT kit), chained with
  `after` so only one runs at once, **and paused while any PR test runs** (sneed 12-20: no PR fails from Astra RAM use).
- **Order:** TH_1 first for the hall (it adds the 4 civic materials), then TH_2 to TH_4, TH_S. For the city, CT_1
  first (it makes the city material library), then CT_2 to CT_28 in order (CT_24 before CT_25 and CT_27, which reuse its materials), CT_S last. CT_10 after CT_8 and CT_9.
- **Job folders:** `Rim3D_Codex\_presets\TH\` (TH jobs share it; copy in the FT `shared_textures/`, concepts,
  layouts, plans) and `Rim3D_Codex\_city\CT\` (CT jobs share it). Each job's brief = its section below + the shared
  rules for its kit + `tools/astra_final_quality.md`.
- **Inputs to make first** (by the build thread, cloud plus sneed's Chrome): the concept pictures (`concepts/19_townhall.png`
  and `concepts/CT_*.png`, one per city building plus one style sheet), the plans and layouts from `layout.py`. A job
  whose concept is missing uses this brief's words and the style section; it says so in its README.
- **After each job:** copy `pieces.json` into `tools/presets/pieces/<job>.json`, GLBs into `Rim3D_Codex\<Piece>\`,
  run `make_preset.py`, the art steps and Solids measuring (as in `preset-buildings.md`, Pipeline).
- Token and time guide from the FT runs: about 40 minutes and 150k to 250k tokens per 5-piece job at HIGH.
  34 jobs: roughly 23 hours of PC time and 6 to 8 million tokens, spread over several days.

## Shared rules: TH jobs
The TH pieces are Frontier Tropical kit pieces. Append the FT shared rules exactly as `tools/presets/make_briefs.py`
writes them ("Frontier Tropical kit: rules for every model batch", changed to HIGH), so the hall matches the 18.

## Shared rules: CT jobs ("Tropic Metro city kit: rules for every model job")
Append the FT shared rules (as above) and then this block, which **wins where they differ**:

```
# Tropic Metro city kit: changes to the Frontier Tropical rules  [Codex Astra 6.3, HIGH]

What this is: the same game, now its one big city, Thalassa: a tropical sprawl-world megacity, a vassal city of the
Concord, that grew in layers for 750 years (docs/design/city-districts.md). Lattice-era towers (pale ceramic-clad precast, fine joints, deep fins; upper
floors dead and stripped since the Hush), Fray-era patch-building (render, scrap, stilts, cables) and Reach-era new
money (steel, cladding, glass) stand side by side, and the ruling Concord's buildings are white stone, gold and
bronze, clean and guarded (CT_24). The city is built from a second modular kit, "Tropic Metro". Same climate and wear as the FT kit (rain streaks under
every ledge, black mould low and in shade, red dust at the foot, rust at fixings, sun-faded paint), different
materials.

The look (sneed judges it against concepts/CT_*.png):
- board-formed and precast concrete, grey-beige; rendered block in faded pastel paint (paint colour comes from the
  ORM alpha tint mask, so model the paint as a light neutral and mask it);
- aluminium windows with steel security grilles, split air-con units with drip stains, roller shutters on shops;
- towers: concrete frames with deep vertical sun fins and dark recessed glass; offices: blue-grey curtain wall with
  half-down blinds;
- industry: ribbed steel cladding, sawtooth roofs, pipe racks, chain-link, hazard stripes;
- slums: salvaged corrugated sheet, plywood, tarps, rope, cable tangles, washing;
- signs: blank sign bands, poster and billboard areas carry a decal slot (a flat quad named <Piece>_Decal with
  material CT_Decal). NO real brands, logos or text from anything real; NOT neon everywhere.
Original design: copy no game or film (no Cyberpunk, Blade Runner, GTA look-alikes).

Changes to the game rules:
- City ground floors stand on a 0.15 m slab (kerb height), not the 0.5 m FT plinth: exterior walls continue down to
  z -0.15 (not -0.5) with a plain concrete foot. Everything else in the wall, door, prop, storage, chunk and frame
  rules stays.
- Material library: names start with CT_ (CT_Concrete, CT_ConcreteBoard, CT_Render, CT_Block, CT_Aluminium,
  CT_GlassClear, CT_GlassTint, CT_SteelGalv, CT_SteelPaint, CT_Cladding, CT_SheetRusty, CT_Plywood, CT_Tile,
  CT_Plaster, CT_Asphalt, CT_Rubber, CT_Decal, CT_Inside, about 18). CT_1 makes it; later CT jobs reuse it from
  shared_textures/ and add at most 8 of their own named CT_<Job>_<Name>. CT_Inside is the fracture-face material
  (concrete aggregate with rebar, block cores, torn sheet, splintered ply).
- Facade bays (kind "facade", jobs CT_8 to CT_10): 4.0 m along X (x -2..2) by 3.0 m tall (z 0..3 = one storey), the
  outer face on y = -0.125 like walls, depth up to 0.6 m inward (+Y) and fins or balconies up to 1.2 m outward (-Y).
  The top and bottom edges meet the bay above and below with no gap (slab edge line at z 0 belongs to the bay).
  Corners are 1 x 1 m and finish both outer faces. Bays are seen from 20 to 300 m: detail goes into big forms (fins,
  sills, balconies, AC units, blinds) and the normal map, not tiny bolts. Each bay also needs a "night" emissive
  mask on its glass (CT_GlassTint emissive, 30 % of panes lit, picked by a vertex colour the game varies).
  Gutted bays (CT_10) must have exactly the same outline as their intact twins.
- Big props (containers, cranes, chimney, wrecks): chunks 8-16, and the containers' corner castings sit exactly on
  the 6.06 / 12.19 x 2.44 x 2.59 m real sizes so stacks line up.
```

## Sound jobs

### TH_S: town hall sounds  [Codex Astra 6.3 HIGH, final quality]
Same instructions and checks as `FT_Sounds` (make_briefs.py): real, weighty, physical sounds; analyse spectrum,
attack, tail, loudness; variants really different; iterate until none sounds synthetic. Cues and what they sound like:
`docs/design/town-hall.md`, Sounds (10 cues, 2 to 4 variants each; the bell cues 3 variants with different stroke
counts, natural bronze partials and a 6 s tail).

### CT_S: city sounds  [Codex Astra 6.3 HIGH, final quality]
Same instructions as TH_S. Cues: `docs/design/city-buildings.md`, Sounds (about 35 cues). The four district ambience
beds are 60 s seamless loops with no recognisable speech, no music, no car traffic (the city has no moving traffic yet),
and nothing that repeats noticeably in 5 minutes.

## Model jobs

### TH_1: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the town hall's civic shell pieces: arched window wall, grand door leaf, vault door, terrazzo floor and the founder bust. **TH_1 checks the FT material library fits a civic building and adds at most 4 materials** (`FT_TH_Terrazzo`, `FT_TH_Brass`, `FT_TH_Precast`, `FT_TH_Bronze`) that TH_2 to TH_4 reuse.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_TH_1.jpg`; notes go in `README.md` under a heading `TH_1`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `TH_W_Arch` | 1 x 1 | wall | block | `TH_W_Arch_Glass`, `TH_W_Arch_ShutterL`, `TH_W_Arch_ShutterR` | - | 30k | Civic version of FT_W_Block_A: same 0.5 m plinth band and render, with a tall round-arched window (0.6-2.7 m, 0.9 m wide), keystone and moulded sill in pale precast concrete, sage-green steel frame with 3 x 4 glazing bars, teak louvre shutters each side hinged open (separate objects <Piece>_ShutterL/_ShutterR), pane <Piece>_Glass. |
| `TH_D_Grand` | 1 x 1 | door | timber | `TH_D_Grand_Leaf` | - | 30k | One leaf of the town hall's 2 m double front door: 1.0 x 2.6 m panelled teak leaf with brass kick plate and a long pull handle, half of a round-headed precast surround with a fanlight; two cells side by side make the pair (the east cell is mirrored). Leaf hinges at the outer jamb, swings in. |
| `TH_D_Vault` | 1 x 1 | door | steel | `TH_D_Vault_Leaf`, `TH_D_Vault_Bolts` | - | 35k | Round 1.0 m strongroom door in a heavy square frame set in FT_W_Heavy: spoked wheel handle, dial, 6 locking bolts that slide (separate <Piece>_Bolts), hinge pin; brushed steel with paint wear. |
| `TH_F_Terrazzo` | 1 x 1 | terrain | concrete | - | - | - | Floor style: polished terrazzo (cream with grey and teak-red chips), brass divider strips on a 1 m grid, worn dull paths at doors. |
| `TH_P_Bust` | 1 x 1 | prop | concrete | - | - | 25k | Stone bust of a generic founder on a 1.2 m plinth with a brass plaque (text decal slot). |

Set previews: `set_facade.png`: a 10 m run of the hall's front: pier, Block A, arched window, Block B, arched window, then the tower base with the grand door pair (leaves half open) on a plinth strip, front and inside views; `set_vault.png`: the vault door in a heavy wall, open and shut; `materials.png` for the new materials.

Inputs: this folder's `concepts/19_townhall.png`, `layouts/19_townhall.json`, `plans/19_townhall.png` and the FT `shared_textures/`. The hall must read as the same family as the 18 presets but grander: precast trims, arches, terrazzo, brass.

### TH_2: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the tower top and the square: the clock and bell cupola, the clock works, the fountain, the crash monument and the bandstand.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_TH_2.jpg`; notes go in `README.md` under a heading `TH_2`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `TH_RF_Belfry` | 4 x 4 | roofFitting | timber | `TH_RF_Belfry_Vane`, `TH_RF_Belfry_Bell`, `TH_RF_Belfry_HourN`, `TH_RF_Belfry_HourE`, `TH_RF_Belfry_HourS`, `TH_RF_Belfry_HourW`, `TH_RF_Belfry_MinN`, `TH_RF_Belfry_MinE`, `TH_RF_Belfry_MinS`, `TH_RF_Belfry_MinW` | - | 60k | Sits on the tower's hipped roof: a 4 x 4 m, 5 m tall open timber-and-steel cupola, four sage-green posts, corrugated pyramid cap with a finial and weather vane (<Piece>_Vane spins), a 1.6 m clock face on each side (white enamel, black numerals, hands <Piece>_HourN/E/S/W and _MinN/E/S/W turn), a 0.9 m bronze bell on a yoke (<Piece>_Bell swings). |
| `TH_P_ClockWorks` | 2 x 2 | prop | steel | `TH_P_ClockWorks_Pendulum` | - | 40k | Turret clock movement in an iron cage frame: gear train, pendulum (<Piece>_Pendulum swings), drive rods up to the cupola, oil can; ticks. |
| `TH_P_Fountain` | 4 x 4 | prop | concrete | `TH_P_Fountain_Water` | - | 40k | Town square fountain 4 x 4 m: octagonal precast basin 0.5 m high, central column with three spouts; water surface <Piece>_Water (game swaps in its water material), moss and lime stains. |
| `TH_P_Monument` | 2 x 2 | prop | concrete | - | - | 30k | Square memorial: a 3.5 m sliver of a crashed ship hull plate set upright in a concrete plinth, rust streaks, names plaque (decal slot). |
| `TH_P_Bandstand` | 6 x 6 | prop | timber | - | - | 50k | Open hexagonal bandstand on a 0.6 m deck with 3 steps, six sage-green posts, corrugated tent roof with fretwork eaves. Set dressing in v1 (pawns walk round it, not onto it). |

Set previews: `set_tower.png`: an 8 x 8 m tower top (block walls to 9 m, FT corrugated hipped roof) with the cupola on it, clock reading 10:10, from the square and close up; `set_square.png`: fountain, monument 10 m in front, bandstand to one side, on flagstones.

Inputs: this folder's `concepts/19_townhall.png`, `layouts/19_townhall.json`, `plans/19_townhall.png` and the FT `shared_textures/`. The hall must read as the same family as the 18 presets but grander: precast trims, arches, terrazzo, brass.

### TH_3: 6 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the council chamber furniture.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_TH_3.jpg`; notes go in `README.md` under a heading `TH_3`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `TH_P_CouncilTable` | 6 x 2 | prop | timber | - | - | 30k | 6 x 2 m boat-shaped teak council table on two steel trestle bases, inlaid town map in the middle, cable grommets, water jugs and papers (static). |
| `TH_P_CouncilChair` | 1 x 1 | prop | timber | - | - | 15k | High-backed teak chair with a woven rattan seat, armrests. |
| `TH_P_LeaderSeat` | 2 x 1 | prop | timber | - | - | 30k | Wide carved teak chair of office on the dais, tall back with the faction emblem panel (emblem is a decal slot), red cushion, side table built in. |
| `TH_P_Lectern` | 1 x 1 | prop | timber | - | - | 15k | Speaker's lectern: teak, slanted top, gooseneck microphone, cable. |
| `TH_P_PublicBench` | 3 x 1 | prop | timber | - | - | 20k | Gallery pew: 3 m teak bench with back, steel ends, numbered brass plates. |
| `TH_P_Chandelier` | 1 x 1 | prop | steel | - | - | 20k | Hangs from the ceiling: industrial ring chandelier, sage-green steel ring 1.2 m with 8 caged bulbs, chains. |

Set previews: `set_chamber.png`: the council table with 12 chairs, leader's seat and lectern on a 0.25 m dais, 4 public benches, 2 chandeliers hung at 5.75 m, in a 14 x 7 m double-height hall of FT walls.

Inputs: this folder's `concepts/19_townhall.png`, `layouts/19_townhall.json`, `plans/19_townhall.png` and the FT `shared_textures/`. The hall must read as the same family as the 18 presets but grander: precast trims, arches, terrazzo, brass.

### TH_4: 6 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the hall's storage and wall pieces: banners, records and vault shelves (EMPTY, with slots), notice board, portrait frame, town model.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_TH_4.jpg`; notes go in `README.md` under a heading `TH_4`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `TH_P_Banner` | 1 x 1 | prop | fabric | `TH_P_Banner_Cloth` | - | 10k | Wall-hung 0.9 x 2.4 m cloth banner on a teak rod, faction colours and emblem decal slot; cloth part <Piece>_Cloth sways. |
| `TH_P_RecordsShelf` | 2 x 1 | prop | steel | - | 10 | 25k | Rolling archive shelving 2 x 0.6 x 2.2 m, sage-green steel, 5 shelves, crank wheel; EMPTY: 10 slots (Slot01-10) for stored books/records/items. |
| `TH_P_VaultShelf` | 2 x 1 | prop | steel | `TH_P_VaultShelf_Doors` | 6 | 25k | Heavy steel strongroom shelf with lockable mesh doors (<Piece>_Doors swing), EMPTY: 6 slots for silver, gold, jewels. |
| `TH_P_NoticeBoard` | 2 x 1 | prop | timber | - | - | 15k | Wall-mounted 2 x 1.2 m cork notice board in a teak frame with a small corrugated hood, pinned papers, bounty posters and a town map. |
| `TH_P_Portrait` | 1 x 1 | prop | timber | - | - | 8k | Wall-mounted 0.8 x 1.0 m framed portrait; canvas is a decal slot (leader's mugshot). |
| `TH_P_TownModel` | 2 x 2 | prop | timber | `TH_P_TownModel_Glass` | - | 40k | Glass-topped 2 x 2 m table holding a 1:200 card-and-balsa model of the town (generic blocks, roads, wall), pane <Piece>_Glass. |

Set previews: `set_records.png`: records shelves filled with test boxes in their slots and empty; `set_wall.png`: banners, notice board and portrait on an FT block wall; `set_vault.png`: vault shelves with silver bars in their slots, doors open.

Inputs: this folder's `concepts/19_townhall.png`, `layouts/19_townhall.json`, `plans/19_townhall.png` and the FT `shared_textures/`. The hall must read as the same family as the 18 presets but grander: precast trims, arches, terrazzo, brass.

### CT_1: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the first city walls. **CT_1 makes the shared city material library** (`textures/`, names `CT_*`) every later CT job reuses: get every material to final quality here, with the material sheet preview.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_1.jpg`; notes go in `README.md` under a heading `CT_1`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_W_Concrete_A` | 1 x 1 | wall | concrete | - | - | 30k | Board-formed concrete wall 1 m wide x 3 m tall x 0.25 m: timber board marks, tie holes, rain streaks and black mould from the top, rust bleed under a steel bracket, grey-beige; inside face painted plaster, scuffed skirting. Base for every city ground floor. |
| `CT_W_Concrete_B` | 1 x 1 | wall | concrete | - | - | 30k | As CT_W_Concrete_A with different staining, a surface conduit and junction box, an old fly-posted paper scrap (decal slot) on the outside. |
| `CT_W_Render` | 1 x 1 | wall | block | - | - | 30k | Rendered block wall, faded pastel paint (tint mask: the game picks the colour) peeling to grey render, hairline cracks, damp line 0.4 m high at the foot. Tenements, shops' upper floors, corner shops. |
| `CT_W_Window` | 1 x 1 | wall | block | `CT_W_Window_Glass`, `CT_W_Window_Bars`, `CT_W_Window_AC` | - | 30k | CT_W_Render with an aluminium window 0.9-2.2 m (sliding sash), pane <Piece>_Glass, a steel security grille <Piece>_Bars (game hides it on rich buildings), a split air-con unit <Piece>_AC on a bracket under it with a drip stain (hidden at random). |
| `CT_W_Pier` | 1 x 1 | wall | concrete | - | - | 20k | Joint pier for corners, tees and ends: square concrete column 0.4 m with a cast downpipe; finished on all sides. |

Set previews: `set_street_wall.png`: a 10 m ground-floor street wall (pier, Concrete A, Concrete B, Window x 2, Render, pier) from the pavement and inside; `materials.png`: a sphere and a 1 m tile of every library material.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_2: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes shopfronts, lobby glass, inner walls, tiled walls and columns.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_2.jpg`; notes go in `README.md` under a heading `CT_2`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_W_Shopfront` | 1 x 1 | wall | glass | `CT_W_Shopfront_Glass`, `CT_W_Shopfront_Shutter` | - | 30k | Shopfront cell: aluminium-framed glass 0.4-2.6 m on a tiled stall riser, roller shutter box above with the slatted shutter <Piece>_Shutter (rolls down, game animates), sign band 2.6-3.0 m blank (decal slot for faded painted shop names, no brands). |
| `CT_W_Curtain` | 1 x 1 | wall | glass | `CT_W_Curtain_Glass` | - | 25k | Ground-floor lobby curtain wall: full-height glass in dark bronze mullions, dirty glass, a few cracked panes; pane <Piece>_Glass. |
| `CT_W_Inner` | 1 x 1 | wall | block | - | - | 15k | Interior partition: painted plaster both faces, skirting, a power point and light switch on one face. |
| `CT_W_Tile` | 1 x 1 | wall | block | - | - | 15k | Interior partition with white wall tiles to 2.1 m both faces (toilets, hospital, kitchens), grime in the grout. |
| `CT_W_Column` | 1 x 1 | wall | concrete | - | - | 15k | Free-standing round concrete column 0.5 m, 3 m, scuffed paint band at 1 m; holds a ceiling like a wall (podiums, car parks, arcades). Mostly open. |

Set previews: `set_shops.png`: three 4 m shopfronts in a CT_1 wall run, one shutter down, one half, one up; `set_lobby.png`: a 6 m lobby glass front with columns behind.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_3: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes industrial cladding, shack sheet walls, raw block, security grille and office glass partitions.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_3.jpg`; notes go in `README.md` under a heading `CT_3`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_W_Cladding` | 1 x 1 | wall | steel | - | - | 25k | Factory wall: 1 m block dado then ribbed steel cladding to 3 m (grey-green, chalky, rust at laps and fixings), translucent roof-light strip at the top. |
| `CT_W_Sheet` | 1 x 1 | wall | steel | - | - | 25k | Shack wall: patchwork of salvaged corrugated sheet, plywood and an old sign panel nailed to timber posts, gaps of light, rope ties. Every cell looks a bit different (two UV offsets). |
| `CT_W_Block` | 1 x 1 | wall | block | - | - | 20k | Raw grey concrete block, unpainted, mortar runs, a hole knocked through for a pipe; backs of tenements, slum infill. |
| `CT_W_Grille` | 1 x 1 | wall | mesh | - | - | 20k | Steel security grille panel 3 m in a heavy frame: vertical bars and expanded mesh, padlock plate; see-through (police yard, cells front, shop cage). |
| `CT_W_GlassInner` | 1 x 1 | wall | glass | `CT_W_GlassInner_Glass` | - | 20k | Office glazed partition: aluminium frame, frosted band at 1.2-1.5 m, pane <Piece>_Glass. |

Set previews: `set_factory_wall.png`, `set_shack.png` (a 6 x 6 m shack of sheet walls), `set_grille.png`.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_4: 6 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the city doors (each a frame piece plus a separate leaf).

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_4.jpg`; notes go in `README.md` under a heading `CT_4`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_D_Glass` | 1 x 1 | door | glass | `CT_D_Glass_Leaf` | - | 25k | Lobby sliding glass door leaf (1 m segment, two cells = a pair), aluminium frame, push bar, scratched glass; slides into the next cell. |
| `CT_D_Shutter` | 1 x 1 | door | steel | `CT_D_Shutter_Leaf` | - | 25k | Roller shutter door 1 m segment, galvanised slats, padlock eye at the foot, graffiti decal slot; rolls up (shops, garages). |
| `CT_D_Steel` | 1 x 1 | door | steel | `CT_D_Steel_Leaf` | - | 20k | Steel fire door 0.9 x 2.1 m, painted grey, push bar, closer arm, 'EXIT' plate (no brand), dents. |
| `CT_D_Flat` | 1 x 1 | door | timber | `CT_D_Flat_Leaf`, `CT_D_Flat_Gate` | - | 20k | Apartment door: flush timber door with peephole and number plate, and a steel security gate in front <Piece>_Gate (both hinge). |
| `CT_D_Scrap` | 1 x 1 | door | steel | `CT_D_Scrap_Leaf` | - | 15k | Shack door: plywood and tin on a timber frame, leather strap hinges, wire loop latch. |
| `CT_D_Sectional` | 1 x 1 | door | steel | `CT_D_Sectional_Leaf` | - | 25k | Industrial sectional door 1 m segment, 4 m runs, insulated panels with a vision strip, slides up into the roof track. |

Set previews: `set_doors.png`: every door with its leaf half open, in the matching wall; the two glass door leaves as a pair.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_5: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the city floor styles (terrain textures with a 1 m test tile each).

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_5.jpg`; notes go in `README.md` under a heading `CT_5`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_F_Polished` | 1 x 1 | terrain | concrete | - | - | - | Floor style: polished grey concrete with saw cuts every 4 m, scuffs. |
| `CT_F_Lino` | 1 x 1 | terrain | concrete | - | - | - | Floor style: speckled vinyl sheet, worn paths, (offices, hospital, flats). |
| `CT_F_Asphalt` | 1 x 1 | terrain | concrete | - | - | - | Floor style: car-park asphalt with faded white bay lines and oil stains (marks on a 2.5 x 5 m bay module). |
| `CT_F_Industrial` | 1 x 1 | terrain | concrete | - | - | - | Floor style: factory epoxy, yellow walk-lane lines, tyre marks, oil. |
| `CT_F_Dirt` | 1 x 1 | terrain | concrete | - | - | - | Floor style: packed earth with scraps of lino and pallets, puddles (shacks, market lanes). |

Set previews: `set_floors.png`: a 4 x 4 m patch of each floor style under the same light; a car park patch with 2 bays.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_6: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes upper slabs, the concrete stair, tenement walkways and the flat roof kit.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_6.jpg`; notes go in `README.md` under a heading `CT_6`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_U_Slab` | 1 x 1 | upper | concrete | - | - | 10k | Upper floor: 0.2 m concrete slab cell with soffit, edge drip; top takes the floor style. |
| `CT_Stair` | 1 x 3 | access | concrete | - | - | 30k | Concrete stair 1 x 3 m with steel handrails both sides, nosings, chewing-gum stains. |
| `CT_U_Walkway` | 1 x 1 | upper | concrete | - | - | 15k | Tenement access balcony: slab cell with a 1.1 m steel rail and mesh at the outer edge, plant pots, a bike (static). |
| `CT_R_Flat` | 1 x 1 | roof | concrete | - | - | 5k | Flat roof cell: bitumen membrane with a gravel patch and a puddle; one in 20 with a drain outlet. |
| `CT_R_Parapet` | 1 x 1 | roof | concrete | - | - | 10k | Roof edge: 1.0 m parapet with concrete coping, rust streaks down the face; corner and end pieces auto-made by bevel. |

Set previews: `set_tenement_edge.png`: two storeys of slab, walkway with rail and a stair; `set_roof.png`: a 10 x 6 m flat roof with parapet, corners and a drain.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_7: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the factory and shack roofs and the roof fittings.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_7.jpg`; notes go in `README.md` under a heading `CT_7`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_R_Sawtooth` | 1 x 1 | roof | steel | `CT_R_Sawtooth_Glass` | - | 15k | Factory sawtooth roof strip 1 m wide x 6 m bay: north glazing <Piece>_Glass on steel trusses, ribbed sheet slope; repeats along the bay. |
| `CT_R_LeanTo` | 1 x 1 | roof | steel | - | - | 10k | Shack lean-to roof cell: rusty corrugated sheet on poles, held by tyres and rocks. |
| `CT_RF_ACPlant` | 2 x 1 | roofFitting | steel | `CT_RF_ACPlant_Fan` | - | 20k | Roof AC condenser pair on a steel frame, fan <Piece>_Fan spins, pipes into the roof. |
| `CT_RF_WaterTank` | 2 x 2 | roofFitting | steel | - | - | 20k | Black poly water tank 2,000 l on a steel stand, overflow stain; tenements and shops. |
| `CT_RF_Billboard` | 4 x 1 | roofFitting | steel | - | - | 25k | Roof billboard frame 6 x 3 m on lattice legs, faded paper poster (decal slot: our own generic ads, no brands), catwalk, two lamps. |

Set previews: `set_factory_roof.png`: 3 sawtooth bays over a 9 m hall; `set_roof_clutter.png`: flat roof with AC plant, water tank and billboard.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_8: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the office and high-rise facade bays for shell storeys.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_8.jpg`; notes go in `README.md` under a heading `CT_8`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_FS_Office` | 4 x 1 | facade | glass | `CT_FS_Office_Glass` | - | 40k | Shell storey bay 4 m x 3 m: unitised curtain wall, blue-grey glass with some blinds half down, aluminium spandrel at the slab, mullion every 1.33 m; inside a dark office silhouette card. Faces outward; stacked per storey. |
| `CT_FS_OfficeCorner` | 1 x 1 | facade | glass | `CT_FS_OfficeCorner_Glass` | - | 20k | Office shell corner: wrap-round glazed corner column for CT_FS_Office. |
| `CT_FS_Tower` | 4 x 1 | facade | concrete | `CT_FS_Tower_Glass`, `CT_FS_Tower_AC` | - | 40k | High-rise shell bay: precast concrete frame with deep vertical sun fins, recessed dark glazing, two AC units <Piece>_AC (hidden at random), rain streaks from every sill. |
| `CT_FS_TowerB` | 4 x 1 | facade | concrete | `CT_FS_TowerB_Glass` | - | 40k | High-rise bay variant with a 1.2 m balcony, steel rail, plants and washing; used on 1 bay in 4. |
| `CT_FS_TowerCorner` | 1 x 1 | facade | concrete | - | - | 20k | High-rise corner column for CT_FS_Tower. |

Set previews: `set_tower.png`: a 12 x 12 m tower, 8 storeys of shell bays with corners and the crown (from CT_9 if made, else a box) on a CT_2 lobby podium; `set_office.png`: same with office bays; day and dusk (window lights).

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_9: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the tenement and hospital facade bays and the crown bay.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_9.jpg`; notes go in `README.md` under a heading `CT_9`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_FS_Tenement` | 4 x 1 | facade | block | `CT_FS_Tenement_Glass`, `CT_FS_Tenement_Bars` | - | 40k | Tenement shell bay: painted render (tint mask), two windows with grilles, a tiny balcony with washing and an AC unit, rust stains, a cable bundle; stacked above the walkable floors. |
| `CT_FS_TenementCorner` | 1 x 1 | facade | block | - | - | 15k | Tenement corner pier with downpipe and cable riser. |
| `CT_FS_Hospital` | 4 x 1 | facade | concrete | `CT_FS_Hospital_Glass` | - | 35k | Hospital shell bay: white precast panels with a horizontal ribbon window, sun hood, a faded red cross panel on 1 bay in 8 (plain cross, no emblem). |
| `CT_FS_HospitalCorner` | 1 x 1 | facade | concrete | - | - | 15k | Hospital corner piece. |
| `CT_FS_Crown` | 4 x 1 | facade | concrete | - | - | 25k | Top-of-shell crown bay: parapet with a louvred plant screen, aerial, bird mess; goes on top of every shell stack. |

Set previews: `set_tenement.png`: a 20 x 14 m tenement shell stack of 3 storeys over 4 walkable storeys (use CT_1/CT_6 pieces or boxes); `set_hospital.png`.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_10: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the gutted (burnt-out) facade bays and the burnt floor section seen through them. Match CT_8/CT_9 bays exactly in outline so the game can swap them.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_10.jpg`; notes go in `README.md` under a heading `CT_10`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_FS_OfficeGutted` | 4 x 1 | facade | glass | - | - | 40k | CT_FS_Office after fire and blast: glass gone, twisted mullions, black soot plumes up the face, a hanging blind. |
| `CT_FS_TowerGutted` | 4 x 1 | facade | concrete | - | - | 40k | CT_FS_Tower burnt out: blown windows, spalled concrete, exposed rebar, soot. |
| `CT_FS_TenementGutted` | 4 x 1 | facade | block | - | - | 40k | CT_FS_Tenement burnt out: blackened render, empty frames, bent grille hanging. |
| `CT_FS_HospitalGutted` | 4 x 1 | facade | concrete | - | - | 40k | CT_FS_Hospital burnt out. |
| `CT_FS_Floor` | 4 x 4 | facade | concrete | - | - | 30k | Seen through gutted bays: 4 x 4 m slab-and-ceiling section with burnt furniture lumps, fallen ceiling tiles, ash; one per gutted bay, set back 0.5 m. |

Set previews: `set_gutted.png`: an 8-storey tower with a band of 6 gutted bays among intact ones, each set side by side with its intact twin.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_11: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the big port and power pieces: shipping containers, gantry and quay cranes, the chimney.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_11.jpg`; notes go in `README.md` under a heading `CT_11`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_Container20` | 6 x 3 | prop | steel | `CT_P_Container20_DoorL`, `CT_P_Container20_DoorR` | 8 | 25k | 20 ft shipping container 6.06 x 2.44 x 2.59 m in 6 x 3 cells: corrugated, corner castings, lock bars, doors <Piece>_DoorL/_DoorR open; tint mask for colour (rust red, blue, green, white); stackable 4 high (snap points); climbable. EMPTY inside: 8 slots. |
| `CT_P_Container40` | 12 x 3 | prop | steel | `CT_P_Container40_DoorL`, `CT_P_Container40_DoorR` | 16 | 30k | 40 ft container 12.19 m, as the 20 ft; EMPTY: 16 slots. |
| `CT_P_GantryCrane` | 26 x 8 | prop | steel | `CT_P_GantryCrane_Trolley`, `CT_P_GantryCrane_Spreader` | - | 60k | Rubber-tyred container gantry crane 26 x 8 m base, 18 m tall: two portal legs on 8 tyres, trolley <Piece>_Trolley rides the girder, spreader <Piece>_Spreader hangs on cables; yellow, rust, hazard stripes. |
| `CT_P_QuayCrane` | 30 x 16 | prop | steel | `CT_P_QuayCrane_Boom` | - | 80k | Ship-to-shore quay crane on the docks: A-frame 35 m, boom <Piece>_Boom raised, machinery house, legs on rails; faded blue and white. |
| `CT_P_Chimney` | 3 x 3 | prop | concrete | - | - | 30k | Power plant chimney 40 m, tapered concrete, red-white bands near the top, access ladder, soot crown; Unreal adds the smoke. |

Set previews: `set_container_yard.png`: rows of containers stacked 1 to 4 high with doors open on two, the gantry crane over one row; `set_quay.png`: the quay crane on the docks edge; `set_chimney.png` with a person for scale.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_12: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes power and factory machinery.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_12.jpg`; notes go in `README.md` under a heading `CT_12`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_Transformer` | 3 x 2 | prop | steel | - | - | 40k | Substation transformer 3 x 2 m: cooling fins, bushings, oil stains, warning plates; hums (set dressing). |
| `CT_P_PipeRack` | 1 x 4 | prop | steel | - | - | 25k | Steel pipe rack module 1 x 4 m, 4 m high, 3 lagged pipes and a cable tray; joins end to end over alleys. |
| `CT_P_Silo` | 3 x 3 | prop | steel | - | - | 30k | Steel silo 3 m diameter 10 m tall on legs, cone bottom, caged ladder, chute. |
| `CT_P_TurbineSet` | 8 x 4 | prop | steel | `CT_P_TurbineSet_Shaft` | - | 70k | Power plant turbine-generator set 8 x 4 m under acoustic housings, shaft guard <Piece>_Shaft spins, control cabinet; base is the game's fueled generator (power numbers stay RimWorld's). |
| `CT_P_Press` | 3 x 3 | prop | steel | `CT_P_Press_Ram` | - | 50k | Factory stamping press 3 x 3 m, 4 m tall, ram <Piece>_Ram moves, guard cage, yellow; works as a machining table. |

Set previews: `set_power_hall.png`: turbine sets and transformers with a pipe rack; `set_factory.png`: press and silo.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_13: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes factory line pieces and street wrecks.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_13.jpg`; notes go in `README.md` under a heading `CT_13`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_Conveyor` | 1 x 4 | prop | steel | `CT_P_Conveyor_Belt` | - | 20k | Roller conveyor module 1 x 4 m, belt <Piece>_Belt scrolls (UV), side guides, stop button. |
| `CT_P_CNC` | 2 x 2 | prop | steel | `CT_P_CNC_Door` | - | 45k | CNC machine cabinet 2 x 2 m: sliding window door <Piece>_Door, control panel arm, coolant stains; works as a fabrication bench. |
| `CT_P_Skip` | 3 x 2 | prop | steel | - | - | 20k | Steel skip bin 3 x 2 m, dented, rubbish inside (static), lifting lugs. |
| `CT_P_TruckWreck` | 8 x 3 | prop | steel | - | - | 60k | Abandoned flatbed truck 8 x 3 m (generic design, no brand): flat tyres, broken glass, rust, open cab door; breakable into chunks. |
| `CT_P_CarWreck` | 5 x 2 | prop | steel | - | - | 50k | Abandoned small car 4.5 x 1.9 m (generic, no brand), faded paint (tint mask), flat tyres, dust; 3 body variants by morph or UV. |

Set previews: `set_line.png`: conveyor run feeding a CNC; `set_wrecks.png`: truck and car wrecks on asphalt.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_14: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes police and emergency pieces.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_14.jpg`; notes go in `README.md` under a heading `CT_14`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_FrontDesk` | 4 x 1 | prop | timber | - | - | 30k | Public front counter 4 x 1 m: laminate top, security glass screen to 2.2 m with a speak hole, bell, forms tray (police, hospital, city offices). |
| `CT_P_EvidenceLocker` | 2 x 1 | prop | steel | `CT_P_EvidenceLocker_Doors` | 6 | 25k | Police evidence lockers: 2 x 1 m bank of 12 small lockers, doors <Piece>_Doors; EMPTY: 6 slots. |
| `CT_P_RiotRack` | 2 x 1 | prop | steel | - | 6 | 20k | Wall rack for riot shields and batons; EMPTY: 6 slots (shows stored shields and melee weapons). |
| `CT_P_PatrolCarWreck` | 5 x 2 | prop | steel | - | - | 55k | Burnt-out police patrol car (generic shape, plain stripe livery, no real-world markings), light bar smashed. |
| `CT_P_AmbulanceWreck` | 7 x 3 | prop | steel | - | - | 60k | Abandoned ambulance van (generic, plain cross, no real markings), rear doors open, stretcher half out. |

Set previews: `set_police.png`: front desk, evidence lockers, riot rack; patrol car and ambulance wrecks in a yard.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_15: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes office props.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_15.jpg`; notes go in `README.md` under a heading `CT_15`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_Cubicle` | 2 x 2 | prop | timber | - | - | 30k | Office cubicle 2 x 2 m: L-desk, fabric partition 1.4 m, dead monitor, paper stacks, chair tucked in (static); work spot like a desk. |
| `CT_P_MeetingTable` | 3 x 2 | prop | timber | - | - | 25k | Meeting table 3 x 1.4 m, laminate, cable box, 6 office chairs (separate FT_P_OfficeChair placed by the plan). |
| `CT_P_WaterCooler` | 1 x 1 | prop | steel | - | - | 10k | Water cooler with a 19 l bottle, cup dispenser. |
| `CT_P_Printer` | 1 x 1 | prop | steel | - | - | 15k | Big office copier, paper tray open, toner stain. |
| `CT_P_Vending` | 1 x 1 | prop | steel | `CT_P_Vending_Glass` | - | 20k | Snack vending machine, glass front <Piece>_Glass, generic packet shapes (no brands), coin slot, dented; lit when powered. |

Set previews: `set_office_floor.png`: 4 cubicles, meeting table, cooler, copier, vending machine.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_16: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes shop and park pieces.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_16.jpg`; notes go in `README.md` under a heading `CT_16`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_ShopCounter` | 3 x 1 | prop | timber | - | - | 25k | Shop counter 3 x 0.8 m with a till, glass display front, lottery-style rack (no brands). |
| `CT_P_Gondola` | 2 x 1 | prop | steel | - | 8 | 20k | Shop shelving gondola 2 x 0.9 x 1.8 m, 4 shelves each side, price strips; EMPTY: 8 slots (shows stored goods). |
| `CT_P_DisplayFridge` | 2 x 1 | prop | steel | `CT_P_DisplayFridge_Doors` | 6 | 30k | Glass-door drinks fridge 2 x 0.8 m, doors <Piece>_Doors, lit inside; EMPTY: 6 slots (food and drink). |
| `CT_P_Kiosk` | 3 x 2 | prop | steel | `CT_P_Kiosk_Shutter` | - | 35k | Street kiosk 3 x 2 m: steel box, serving hatch with shutter <Piece>_Shutter, awning, newspaper rack, hand-painted menu (generic). |
| `CT_P_ToiletBlock` | 4 x 3 | prop | block | - | - | 30k | Public toilet block 4 x 3 m: block walls, two doors, roof vent, tiled inside (not enterable in v1). |

Set previews: `set_shop.png`: a 12 x 10 m shop with counter, 4 gondolas and a display fridge, filled with test boxes in the slots; `set_park.png`: kiosk and toilet block.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_17: 6 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes slum props.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_17.jpg`; notes go in `README.md` under a heading `CT_17`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_CableSpan` | 1 x 8 | prop | steel | - | - | 10k | Sagging bundle of 5-8 power and phone cables 8 m long between two wall brackets, with a shoe hanging; Unreal stretches it between buildings. |
| `CT_P_Tarp` | 3 x 3 | prop | fabric | `CT_P_Tarp_Cloth` | - | 20k | Tarp awning 3 x 3 m on bamboo poles and ropes, faded blue, cloth <Piece>_Cloth sways in wind. |
| `CT_P_BurnBarrel` | 1 x 1 | prop | steel | - | - | 10k | Oil drum with holes, burning rubbish (Unreal adds the fire), scorched rim. |
| `CT_P_WashingLine` | 4 x 1 | prop | fabric | `CT_P_WashingLine_Cloth` | - | 15k | Washing line 4 m between two posts with clothes and sheets, cloth <Piece>_Cloth sways. |
| `CT_P_MarketStall` | 3 x 2 | prop | timber | `CT_P_MarketStall_Cloth` | 6 | 30k | Slum market stall: crates and planks, umbrella or tarp roof <Piece>_Cloth, scales; EMPTY: 6 slots (shows goods for sale). |
| `CT_P_Mattress` | 1 x 2 | prop | fabric | - | - | 10k | Stained mattress on pallets with a blanket; a sleeping spot. |

Set previews: `set_market_lane.png`: a 6 m wide lane of shacks with tarps, stalls, burn barrel, washing line and cable spans overhead.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_18: 4 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes building-site and park pieces.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_18.jpg`; notes go in `README.md` under a heading `CT_18`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_Hoarding` | 4 x 1 | prop | timber | - | - | 20k | Building-site hoarding panel 4 x 2.4 m, plywood painted grey with poster scraps and a 'site' notice (generic), steel feet. |
| `CT_P_SiteCabin` | 6 x 3 | prop | steel | `CT_P_SiteCabin_Door` | - | 35k | Site cabin 6 x 2.5 m, steel, barred windows, steps, door <Piece>_Door. |
| `CT_P_TowerCrane` | 4 x 4 | prop | steel | `CT_P_TowerCrane_Jib` | - | 70k | Idle tower crane 45 m on a concrete base, lattice mast, jib <Piece>_Jib turns slowly in wind, counterweights. |
| `CT_P_Playground` | 6 x 6 | prop | steel | `CT_P_Playground_Swing` | - | 45k | Park playground set on rubber matting: slide, climbing frame, two swings <Piece>_Swing, faded paint (decoration; no children in game). |

Set previews: `set_site.png`: hoardings round a site with a cabin and the tower crane; `set_playground.png`.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_19: 6 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the water edge (stilt piles, boardwalk, fishing boat), the dead Lattice relay mast, the sealed Sleeper vault gate and a cell of the old Fray-era city wall.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_19.jpg`; notes go in `README.md` under a heading `CT_19`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_K_Piling` | 1 x 1 | access | timber | - | - | 15k | Stilt pile cell: a 0.3 m hardwood pile with a concrete-filled steel sleeve at the waterline, cross brace, barnacles and weed from the seabed to 1.5 m above high water, bolted bearer on top; the game repeats it under stilt houses and boardwalks (length set by the water depth). |
| `CT_U_Boardwalk` | 1 x 1 | upper | timber | - | - | 10k | Boardwalk deck cell: weathered timber planks with gaps (water shows through), rope handrail posts on the edge cells, a lost sandal; walkable like a floor. |
| `CT_P_Boat` | 6 x 2 | prop | timber | - | - | 40k | Small fishing boat 6 x 1.8 m pulled up or moored: painted planks (tint mask), outboard motor, nets and floats, bilge water; a hull of our own design. |
| `CT_P_RelayMast` | 12 x 12 | prop | steel | `CT_P_RelayMast_Dish` | - | 80k | The dead Lattice relay mast: 40 m triangular lattice tower of pale ceramic-clad struts on a 12 x 12 m plinth, a broken relay dish <Piece>_Dish hanging at 30 m, rust and vines; Lattice-era finish (finer, cleaner panels than anything newer). |
| `CT_P_VaultGate` | 8 x 6 | prop | concrete | `CT_P_VaultGate_Door` | - | 60k | Sealed Sleeper vault entrance in the Palatine gardens: a sloping ceramic-and-concrete portal 8 x 6 m sunk into the hilltop, a round door <Piece>_Door 4 m across with a faint pulsing seam (emissive), offerings and candles left at its foot, fence round it. |
| `CT_W_FrayWall` | 1 x 1 | wall | block | - | - | 30k | The old Fray-era city wall: 4 m of mixed block, salvaged tower panels and scrap steel, a timber firing step inside at 1.5 m, broken glass along the top, patched holes; 0.6 m thick; A/B variety by UV offset. |

Set previews: `set_stilts.png`: two stilt houses (sheet walls, scrap door, lean-to roof from CT_3/CT_4/CT_7 or boxes) on piles over 1.5 m of water with a boardwalk and a boat; `set_mast.png`: the relay mast with a person for scale; `set_vault.png`: the vault gate on a garden terrace at dusk; `set_wall.png`: 10 m of Fray wall with a gate gap.

Inputs: `concepts/CT_*.png` (the city concept sheets), `layouts/CT_*.json` and `plans/CT_*.png` once the plans exist, and the city `shared_textures/` (after CT_1).

### CT_20: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the Expressway kit: the elevated highway the city is built round (Ring, Coast Highway, spokes). Pieces are 8 m deck segments the game strings along a polyline; streets and markets run under it.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_20.jpg`; notes go in `README.md` under a heading `CT_20`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_X_Pier` | 6 x 3 | access | concrete | - | - | 45k | Expressway pier: a hammerhead concrete column 10 m to the deck bearing (deck sits 10-14 m up; the game stretches the shaft), 2.4 x 1.6 m shaft with chamfers, bearing shelf, drainage pipe down one face, rust stains, posters and graffiti decal slot (`_Decal`) at 0-3 m, a fenced foot. Lattice-era: pale ceramic cladding panels on the hammerhead, half missing. |
| `CT_X_Deck` | 8 x 24 | upper | concrete | `CT_X_Deck_Lights` | - | 70k | 8 m long deck segment of a 6-lane expressway 24 m wide: box-girder underside with drip lines and hanging cable trays, concrete barriers both edges with a steel rail, lane markings worn, expansion joint at each end, drain grates; `_Lights` = 2 lamp posts (emissive heads). Not walkable in v1 (it is above the game's 4 levels; traffic later); blocks sight and shots between street and sky. A/B variety by UV offset so 100 m never repeats. |
| `CT_X_Ramp` | 8 x 12 | upper | concrete | - | - | 45k | 8 m slip-ramp segment 12 m wide, 2 lanes, sloped 6 % (the game chains segments; the last one meets the street), barriers both sides, a crash-scarred end barrier with chevrons. |
| `CT_X_Gantry` | 2 x 24 | prop | steel | `CT_X_Gantry_Sign` | - | 40k | Sign gantry spanning the deck: galvanised truss on two legs bolted to the barriers, maintenance walkway, 3 blank sign panels `_Sign` (decal slots for our own route signs, no real text), 2 cameras, bird nests. |
| `CT_X_Joint` | 8 x 24 | upper | concrete | `CT_X_Joint_Chunks` | - | 40k | Broken deck segment: the same deck with a blast hole 6 m across through one carriageway, rebar sticking out, a car wreck nose-down in the hole, debris on the street below `_Chunks`; used where the city never repaired it (Drowned Coast causeway, combat). |

Set previews: `set_expressway.png`: 48 m of deck on two piers 10 m up over a CT_5 street, with a ramp starting down, the sign gantry, lights on, from street level and from above; `set_under.png`: the underside at night with market tarps under it (CT_17 or boxes).

Inputs: `concepts/thalassa_*.png` (the Thalassa concept pictures, `city-districts.md` Concept art), `concepts/CT_*.png`, the city `shared_textures/` from CT_1 (and the Concord materials after CT_24).

### CT_21: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the maglev: piers, track, a station platform and the train set that crosses the city (decoration in v1).

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_21.jpg`; notes go in `README.md` under a heading `CT_21`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_X_MagPier` | 3 x 3 | access | concrete | - | - | 35k | Maglev pier: slender Y-shaped ceramic-clad concrete column 12 m to the guideway (game stretches the stem), cable conduit up the back, maintenance ladder in a cage, vines from the foot, Lattice-era finish (fine joints, pale ceramic, worn). |
| `CT_X_MagTrack` | 8 x 6 | upper | concrete | - | - | 35k | 8 m twin guideway: two T-shaped beams with steel reaction rails and power strips (faint emissive blue), walkway between, drip stains; not walkable for pawns except the walkway. |
| `CT_X_MagPlatform` | 8 x 6 | upper | concrete | `CT_X_MagPlatform_Gate` | - | 40k | Station platform segment 8 m, 6 m deep, beside the guideway: terrazzo deck, tactile strip, platform screen doors `_Gate` (glass, slide), bench, timetable pillar (blank display, emissive). Walkable floor at level 3 (in stations the guideway comes down to 9 m so the platform is the top game level). |
| `CT_X_MagCanopy` | 8 x 8 | roofFitting | steel | - | - | 30k | Platform canopy segment: curved white steel ribs with translucent panels (some broken), hanging lights, drainage gutter; Lattice-era elegance, patched with sheet in places. |
| `CT_P_MagTrain` | 24 x 4 | prop | steel | `CT_P_MagTrain_Doors`, `CT_P_MagTrain_Bogie` | - | 90k | One maglev car 24 x 3.6 m (the game links 3): sleek pale hull with a darker window band, scuffed and repainted, grime along the skirt, `_Doors` (2 sliding doors per side), `_Bogie` (levitation skids, faint blue glow), inside seats and handrails visible through glass. Our own design. |

Set previews: `set_maglev.png`: 32 m of track on two piers 12 m up with the train passing over a CT_5 street, day and night; `set_station.png`: a 20 m length of platform with canopy, the train stopped, people for scale.

Inputs: `concepts/thalassa_*.png` (the Thalassa concept pictures, `city-districts.md` Concept art), `concepts/CT_*.png`, the city `shared_textures/` from CT_1 (and the Concord materials after CT_24).

### CT_22: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the Lattice Spire facade set for the super towers (60-140 storeys): shell bays like CT_8 but the oldest, finest finish in the city.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_22.jpg`; notes go in `README.md` under a heading `CT_22`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_FS_Spire` | 4 x 1 | facade | concrete | `CT_FS_Spire_Glass` | - | 25k | Lattice Spire shell bay 4 m x 3 m: pale ceramic-clad precast frame with very fine joints, a deep vertical fin every 2 m, dark recessed glass `_Glass` (some panes missing, sealed with grey panels on upper floors), vines and bird mess on sills, black weather streaks down the fins. Must read as older and better made than CT_8. |
| `CT_FS_SpireCorner` | 1 x 1 | facade | concrete | - | - | 15k | Corner of the Spire bay set: a rounded ceramic corner 1 m with a vertical light slot (dead), matching CT_FS_Spire's storey line. |
| `CT_FS_SpireGutted` | 4 x 1 | facade | concrete | - | - | 25k | Gutted Spire bay: ceramic panels blown off, fins snapped, frame blackened, floor slab edge exposed with rebar; same outline as CT_FS_Spire for the swap. |
| `CT_FS_SpireCrown` | 4 x 2 | facade | concrete | `CT_FS_SpireCrown_Beacon` | - | 30k | Spire crown bay 4 m x 6 m: a tall open ceramic crown frame with an old aircraft beacon `_Beacon` (red, emissive, blinks) and a Concord broadcast antenna bolted on later, nests. |
| `CT_W_SpirePodium` | 1 x 1 | wall | concrete | `CT_W_SpirePodium_Glass` | - | 30k | Spire podium wall cell 1 x 3 m: ceramic-clad pilaster grid with tall lobby glass `_Glass` 0.3-2.8 m, bronze-tinted mullions, a polished stone stall riser, patched where panels fell (one cell in four plain concrete, by UV offset). |

Set previews: `set_spire.png`: a 44 x 44 m super tower, 30 storeys of Spire bays with corners and the crown (higher storeys can be the same bays scaled in a far mesh) on a podium of `CT_W_SpirePodium`, with a band of 4 gutted bays; day and dusk (window lights only on the lowest 6 storeys: the dead upper floors stay dark).

Inputs: `concepts/thalassa_*.png` (the Thalassa concept pictures, `city-districts.md` Concept art), `concepts/CT_*.png`, the city `shared_textures/` from CT_1 (and the Concord materials after CT_24).

### CT_23: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the megablock arcology and vertical farm facades, plus rooftop solar.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_23.jpg`; notes go in `README.md` under a heading `CT_23`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_FS_Block` | 4 x 1 | facade | concrete | `CT_FS_Block_Glass`, `CT_FS_Block_Laundry` | - | 25k | Megablock shell bay 4 m x 3 m: precast panel with two small windows `_Glass`, a balcony box with a rusted rail, laundry on lines `_Laundry` (cloth, sways; hidden at random), AC units, satellite dish, potted plants; faded pastel paint panel (tint mask). Crowded and lived in from outside even though there is no inside. |
| `CT_FS_BlockCorner` | 1 x 1 | facade | concrete | - | - | 12k | Megablock corner: plain precast corner with a downpipe and stacked AC units. |
| `CT_FS_BlockGutted` | 4 x 1 | facade | concrete | - | - | 25k | Burnt-out megablock bay: windows blown, balcony hanging, soot plume up the panel; same outline as CT_FS_Block. |
| `CT_FS_FarmBay` | 4 x 1 | facade | glass | `CT_FS_FarmBay_Glass`, `CT_FS_FarmBay_Plants` | - | 30k | Vertical farm bay 4 m x 3 m: steel frame with greenhouse glass `_Glass` (condensation, a few panes patched with plastic), inside racks of leafy crops under grow lights `_Plants` (emissive magenta-white), irrigation pipes; reads as farm, not office. |
| `CT_RF_Solar` | 4 x 4 | roofFitting | steel | - | - | 25k | Rooftop solar cluster 4 x 4 m: 6 tilted panels on scaffold frames (one cracked), cables to a junction box, dust and leaves; fits on any flat roof. |

Set previews: `set_megablock.png`: a 100 x 60 m block corner, 4 walkable storeys (boxes) then 20 storeys of Block bays with laundry, a gutted band, solar on the roof; `set_vertfarm.png`: a 30 x 30 m tower of 12 storeys of farm bays, lit inside at dusk.

Inputs: `concepts/thalassa_*.png` (the Thalassa concept pictures, `city-districts.md` Concept art), `concepts/CT_*.png`, the city `shared_textures/` from CT_1 (and the Concord materials after CT_24).

### CT_24: 6 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the Concord's building pieces: the white stone and gold that marks every Concord building (garrison, checkpoints, Tithe Court, later the palace). Clean, guarded, expensive: the one thing in the city that is kept up.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_24.jpg`; notes go in `README.md` under a heading `CT_24`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_W_Marble` | 1 x 1 | wall | concrete | - | - | 30k | Concord wall cell 1 x 3 m: white dressed stone (honed, faint veining) with a gold inlay band at 2.6 m and a plinth course of dark stone; kept clean but tropical: a thin green line of algae at the foot, faint streaks under the band. Material class concrete (hit points, holes and sounds as concrete). Adds materials `CT_Marble`, `CT_Gold`, `CT_DarkStone`. |
| `CT_W_MarbleArch` | 1 x 1 | wall | concrete | `CT_W_MarbleArch_Glass`, `CT_W_MarbleArch_Grille` | - | 35k | Marble wall cell with a tall round-arched window 0.6-2.8 m: deep reveal, gold-leaf keystone, glass `_Glass`, a decorative bronze grille `_Grille` (geometric, our own pattern). |
| `CT_D_Concord` | 1 x 1 | door | concrete | `CT_D_Concord_Leaf` | - | 35k | Concord door cell (two cells = the pair): marble frame with a gold-lined arch, heavy bronze leaf `_Leaf` with a raised orbit star emblem (`imperial-style.md`) (the Concord's mark: a sunburst inside a ring of seven stars, our design), ring handle. |
| `CT_F_Mosaic` | 1 x 1 | terrain | concrete | - | - | - | Concord floor: polished stone mosaic of geometric tiles in white, deep blue and gold (repeat every 4 m, A/B variants), 1 m test tile. |
| `CT_P_Banner` | 1 x 1 | prop | fabric | `CT_P_Banner_Cloth` | - | 15k | Tall Concord banner 1 x 6 m on a gilded pole with a crossbar: deep blue cloth `_Cloth` with the woven orbit star emblem (`imperial-style.md`), gold fringe; sways in wind. |
| `CT_P_Statue` | 2 x 2 | prop | concrete | - | - | 50k | Statue of a past count on a 1.5 m plinth: a robed noble figure 3 m tall holding a staff topped by a star (stylised, no real person), white stone with a gold-leaf circlet, inscription band blank (decal slot). |

Set previews: `set_concord.png`: a 10 m Concord facade (marble wall, arched window x 2, bronze door, marble wall) on a mosaic floor strip with two banners and a statue in front, day and night (gold catches light); `materials.png` adds the Concord materials.

Inputs: `concepts/thalassa_*.png` (the Thalassa concept pictures, `city-districts.md` Concept art), `concepts/CT_*.png`, the city `shared_textures/` from CT_1 (and the Concord materials after CT_24).

### CT_25: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes checkpoint and security pieces (Palatine Gate, Ring ramps, Landgate, Furnace Gate).

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_25.jpg`; notes go in `README.md` under a heading `CT_25`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_BoomBarrier` | 6 x 1 | prop | steel | `CT_P_BoomBarrier_Arm` | - | 20k | Boom barrier 6 m: steel post housing with a lamp, arm `_Arm` (striped, raises 90 degrees), counterweight, crash-scuffs. |
| `CT_P_ScannerArch` | 2 x 1 | prop | steel | `CT_P_ScannerArch_Light` | - | 30k | Walk-through scanner arch 2 m: white-and-gold Concord casing (CT_Marble/CT_Gold from CT_24), sensor strips, status light `_Light` (green/red emissive), tray table beside it. |
| `CT_P_GuardBooth` | 3 x 3 | prop | concrete | `CT_P_GuardBooth_Door`, `CT_P_GuardBooth_Glass` | - | 40k | Concord guard booth 3 x 3 m: marble base, armoured glass `_Glass` on three sides, bronze door `_Door`, flat roof with a floodlight and camera, a gun port; inside a stool and a desk with a screen. |
| `CT_P_BlastBlock` | 2 x 1 | prop | concrete | - | - | 15k | Concrete blast block 2 m (jersey shape), chipped, hazard stripes, a stencilled number (decal slot); stacks two high. |
| `CT_P_Floodlight` | 1 x 1 | prop | steel | `CT_P_Floodlight_Head` | - | 20k | Security floodlight mast 6 m with 2 lamp heads `_Head` (aim, emissive), cable down the pole, junction box at the foot. |

Set previews: `set_checkpoint.png`: two lanes with boom barriers, the scanner arch on the walk lane, guard booth between, blast blocks, floodlights, a Concord banner, from the street and above, night lit.

Inputs: `concepts/thalassa_*.png` (the Thalassa concept pictures, `city-districts.md` Concept art), `concepts/CT_*.png`, the city `shared_textures/` from CT_1 (and the Concord materials after CT_24).

### CT_26: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the street-level utility pieces every tile needs: substation, water tower, standpipe, hydrant and power pylon.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_26.jpg`; notes go in `README.md` under a heading `CT_26`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_Transformer` | 4 x 3 | prop | steel | - | - | 45k | Substation transformer 4 x 3 m, 4 m tall: grey tank with cooling fins, three bushings and insulators, cable trench cover, warning signs (decal slots, no text), oil stain under it; hums (CT_Loop_Transformer). |
| `CT_P_WaterTower` | 4 x 4 | roofFitting | steel | `CT_P_WaterTower_Ladder` | - | 40k | Roof water tower: a 4 m round tank (steel staves or old fibreglass, tint mask) on a steel frame 3 m high, ladder `_Ladder`, overflow pipe stain, pipes down into the roof; goes on tenement and megablock roofs. A water source for pawns on the roof. |
| `CT_P_Standpipe` | 1 x 1 | prop | steel | - | - | 12k | Slum standpipe: a riser pipe with two brass taps over a cracked concrete trough, buckets and jerrycans, a puddle; a water source. |
| `CT_P_Hydrant` | 1 x 1 | prop | steel | - | - | 8k | Street fire hydrant: squat cast iron, faded red (tint mask), two outlets with chained caps, a dented bollard beside it. |
| `CT_P_Pylon` | 6 x 6 | prop | steel | - | - | 60k | Power pylon 30 m: lattice steel tower with three cross-arms, insulator strings, a few vines climbing the legs, anti-climb barbs, warning plate; the game strings sagging cables between pylons. |

Set previews: `set_utilities.png`: a 24 x 16 m substation yard (transformers x 4 in a grille fence from CT_3) beside a pylon, a roof with the water tower, a slum corner with a standpipe and a hydrant, a person for scale.

Inputs: `concepts/thalassa_*.png` (the Thalassa concept pictures, `city-districts.md` Concept art), `concepts/CT_*.png`, the city `shared_textures/` from CT_1 (and the Concord materials after CT_24).

### CT_27: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the furniture for the Concord's garrison and the Tithe Court.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_27.jpg`; notes go in `README.md` under a heading `CT_27`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_TroopBunk` | 2 x 1 | prop | steel | - | - | 25k | Concord barrack bunk (two beds, one above the other): white-enamelled steel frame, tight grey blankets, a foot locker with the emblem; counts as 2 beds (RimWorld bunk bed numbers per bed). |
| `CT_P_ArmsRack` | 2 x 1 | prop | steel | - | 6 | 30k | Wall arms rack 2 m: lockable steel cage with a bronze trim, 6 weapon slots (EMPTY: 6 slots, shows the real guns stored), a padlock plate. |
| `CT_P_CommandTable` | 3 x 2 | prop | steel | `CT_P_CommandTable_Holo` | - | 35k | Command table 3 x 2 m: dark stone top with a map screen inset, a faint holo projection `_Holo` (blue emissive map of the city, generic), brass rail, 4 stools. |
| `CT_P_JudgeBench` | 4 x 2 | prop | concrete | - | - | 40k | Magistrate's bench 4 m: raised marble desk on a 0.5 m dais, gold emblem on the front, high-backed chair, scales of the tithe on the desk; counts as a table plus chair. |
| `CT_P_Dock` | 2 x 2 | prop | steel | `CT_P_Dock_Gate` | - | 25k | Prisoner dock 2 x 2 m: a bronze-railed box with a small gate `_Gate`, a bench inside, shackle ring. |

Set previews: `set_court.png`: a 14 x 10 m court room on CT_F_Mosaic with marble walls: judge's bench, prisoner dock, tithe table, banners; `set_garrison.png`: a barrack room with 4 bunks, the arms rack loaded, a command table.

Inputs: `concepts/thalassa_*.png` (the Thalassa concept pictures, `city-districts.md` Concept art), `concepts/CT_*.png`, the city `shared_textures/` from CT_1 (and the Concord materials after CT_24).

### CT_28: 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This job makes the Night Market and street food pieces for Harbourside.

Make ONLY the pieces in this table. Other jobs run one after another in the same folder: never delete or change their files; in `pieces.json` add or replace only your own entries. Your contact sheet is `contact_sheet_CT_28.jpg`; notes go in `README.md` under a heading `CT_28`. Rules: the shared rules block for this kit (below this list of jobs), then FINAL QUALITY (`tools/astra_final_quality.md`), both appended by the runner; where this job says more, it wins.

| Piece | Cells x,y | Kind | Material | Separate parts | Storage slots | Tris | What to model |
|---|---|---|---|---|---|---|---|
| `CT_P_LanternString` | 1 x 8 | prop | fabric | `CT_P_LanternString_Lamps` | - | 15k | String of 10 paper and plastic lanterns on a sagging wire 8 m long (Unreal stretches it), mixed colours (tint mask), `_Lamps` emissive and swaying, a few torn. |
| `CT_P_FoodCart` | 3 x 2 | prop | steel | `CT_P_FoodCart_Awning` | 4 | 40k | Street food cart 3 x 1.6 m on bicycle wheels: steel counter with a griddle and a steaming pot, gas bottle, awning `_Awning` (cloth, sways), menu board blank (decal); EMPTY: 4 slots (shows meals for sale). |
| `CT_P_NoodleBar` | 4 x 2 | prop | timber | `CT_P_NoodleBar_Curtain` | 4 | 45k | Night market noodle bar 4 x 2 m: timber counter with 4 stools, shelf of bowls, a short fabric curtain `_Curtain` hung from the eave, a big stock pot, hanging bulb lights; counts as a table with 4 seats; EMPTY: 4 slots (meals). |
| `CT_P_BladeSign` | 1 x 1 | prop | steel | `CT_P_BladeSign_Face` | - | 15k | Vertical blade sign 0.8 x 3 m on a wall bracket: steel box with a light strip edge, sign face `_Face` (decal slot for our own generic signs, emissive at night, a few dead letters). |
| `CT_P_FishCrates` | 2 x 2 | prop | timber | - | 4 | 20k | Stack of fish crates on ice with a scale and a hose: plastic and timber crates, melting ice, a cleaver; EMPTY: 4 slots (shows the fish stored). |

Set previews: `set_night_market.png`: an 8 m wide lane at night: food carts, two noodle bars with stools, lantern strings overhead between buildings, blade signs, fish crates, cable spans (CT_17) and tarps; steam and light.

Inputs: `concepts/thalassa_*.png` (the Thalassa concept pictures, `city-districts.md` Concept art), `concepts/CT_*.png`, the city `shared_textures/` from CT_1 (and the Concord materials after CT_24).
