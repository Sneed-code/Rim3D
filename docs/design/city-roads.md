# City roads, pavements and street props (sneed 2026-12-15)

sneed, 2026-12-15: "we need pavements too and all the props and features", gritty city look in the spirit of a
lived-in future megacity (no neon everywhere, nothing copied), sounds too, small props breakable. Roads and pavements
are buildable in the base now; generated cities ("places to go") come later and reuse all of this.

## Sim (`Roads.h`, `Roads.cpp`, `SimRoads.cpp`, tests `RoadTests.cpp`)

- A road network of nodes and segments. Dragging a road lays points on the 1 m grid; the line is a Catmull-Rom curve.
  Kinds are data (`data/defs/Roads/Roads.json`): Track 4 m (gravel, no kerbs), Street 7 m, Road 10 m, Avenue 14 m
  (lanes, centre and lane markings, pavement width), Footpath 2 m. Surfaces: asphalt, concrete, cobbles, gravel;
  pavements: slabs, pavers, concrete path, cobble path.
- A point dropped on a road joins it: the junction point is the foot of the perpendicular, snapped to the grid.
  Junctions trim the arms back and fill the corner with fillets (outside corners of a T stay straight).
- Every cell gets a zone (carriageway, crossing, pavement). Cells are laid as real floors through Construction
  (`RoadAsphalt`, `RoadGravel`, `Concrete`, `PavedTile`; road-only ones hidden from the floor menu by `roadOnly`).
- Pathfinding: pavements and roads are fast ground; craters slow.
- Zebra crossings are a toggle on a segment spot; kerbs drop there.
- Blasts make craters (by power) and wear; scorch is kept per cell. Segments repair themselves when `autoRepair` is
  on; the Repair order plans the broken cells of one segment.
- `Roads::raiseAt(cell)`: kerbed pavement is 0.15 m up; pawns and buildings on it sit on top.
- Saved (`roads` section), replayed (`RoadCommand`), deterministic.

## Unreal (`URoadSubsystem`, cvars `Roads.Enable`, `Roads.Props`)

- Builds procedural meshes per segment: carriageway, gutter, kerb face, bevel and top, raised pavement with dropped
  kerbs at crossings, skirt; painted lines (dashed centre, double yellow, lane dashes, edges, zebra bars, stop lines at
  junctions) in vertex colour; junction areas ear-clipped. Holes are cut where cells are broken.
- Kit pieces placed by ISM: drain grates on the kerb face every 25 m both sides, manholes every 45 m, crater pieces in
  craters, patches on repaired cells.
- Orders: Build menu, at the end of Structure (one tile per kind, zebra crossing, repair, remove). Click to drop points, Enter or right click
  finishes, the strip shows surface and pavement choices.
- Smoke test `roads` (phases setup, junction, street, crossroads, crater, repaired).

## Art (Codex Astra 6.3 medium, briefs `tools/roads/`)

- RD_Kit (41 kerb/drain/manhole/crater/patch/paint pieces), RD_Street (24 street furniture), RD_Furniture (23 more),
  RD_Sounds (143 WAVs, 39 cues). Totals: 113 min, 328,544 tokens.
- `tools/roads/make_entries.py` writes `assets/codex_art.json` entries (art names `RD_K_`, `RD_S_`, `RD_F_`), the 47
  street prop defs `data/defs/Things/StreetProps.json` (build menu category Misc, breakable with `breakAs`, lights
  and signals need Electricity and power) and cue folders. Material maps are shared (`sharedSlots RoadKit_Textures`),
  so 88 models don't carry 88 copies of 4K textures.
- A prop's `visual.sound.hit` plays when it is shot (pole, sign plate, cast iron, sheet steel, concrete, plastic) and
  `visual.sound.wrecked` when it breaks (lamp burst, glass shelter, hydrant, signal, bench...).

## Not yet

City generation, vehicles driving lanes, traffic lights cycling, crack and scorch decals, the Astra paint atlas and
kerb kit meshes (kerbs are procedural for now), unused cues (tyres, city hum). See BACKLOG.
