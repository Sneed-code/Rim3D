# HW — Highway ramps and elevated roads (Neon pass 1)
Read `/work/neon3/_common/COMMON.md` first. Job folder: `/work/neon3/HW` (write only here).

Goal: elevated roads, flyovers, interchanges and on/off ramps for Thalassa and big towns, by rules. What exists:
Thalassa generator elevated layer (`tools/citygen/astra_design/DESIGN.md` "Street and elevated layers", ramps in its
rule book, code in `tools/citygen/astra_design/code/`), road kinds (PR 647: look for Roads.json / Roads.h in the repo,
`docs/design/roads-bridges.md`, `bridge.md`, `Private/Bridge.cpp`, `Private/MapRoads.cpp`). Extend, never replace.
- Geometry rules: design speed -> curve radius, max grade (ramps 5-6%), vertical clearance over streets (5 m+),
  superelevation, merge/diverge tapers, lane counts, shoulders, barriers (jersey), deck thickness, pier spacing
  (25-40 m) and pier types (single column, hammerhead, portal frame over streets), abutments, expansion joints.
- Interchange types: diamond, cloverleaf partial, trumpet, stacked; ramps to street level that land on the citygen
  street network; ringway around the core.
- Under-the-bridge life: piers clear of street lanes and doors, market spaces and shelters under decks (concept art
  A3 night market beneath the bridge), drainage pipes, lights, signs, noise walls, overgrowth and stains on old piers.
- Sim output: deck/ramp/pier pieces (kind + transform + length/curve params) and walkable deck cells that pawns and
  vehicles can use (heights for the pathfinder), plus cosmetic pieces. Textures: weathered concrete, asphalt,
  steel girders, rust streaks, many scans.
- Coordinate: the city street rules job owns street-level roads/props; you own everything elevated + the ramps.
- Code: `colony::highways` (or inside citygen as a separate file set), prefix `hwGen`.

## Newer city code + pieces (from the city thread, MUST read)
- Newest Thalassa generator: `/work/neon3/_common/citygen_tcr/tools/citygen/astra_tcr/` (INTERFACE.md = plot, footprint,
  structure records, edits, saves; `data/cities/rules.json` = rule numbers incl. ramps and guideways; `modules.json` =
  piece list; code/). It ALREADY places the Ring and the expressway from CT_20 pieces (CT_X_Deck, CT_X_Gantry,
  CT_X_Joint, CT_X_Pier, CT_X_Ramp; GLBs in `/mnt/project-files/thalassa-city/kits/CT_20/pieces/`) and the maglev
  from CT_21 (`/mnt/project-files/thalassa-city/kits/CT_21/`). REUSE those pieces and EXTEND those rules (interchanges,
  more ramp/curve/pier types, under-deck life, walkable deck cells); never make a second set. Write your code so it
  plugs into astra_tcr (integration.md says how).
- Ramps must touch down on citygen streets. The city thread's Neon street rules (StreetDress) keep props clear of ramp
  feet; you own decks, ramps, piers and what is under them.
