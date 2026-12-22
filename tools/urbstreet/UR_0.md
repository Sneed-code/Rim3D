# Job UR_0: design an urbworld street, write its generator, plan its pieces  [Codex Astra 6.3 HIGH]

You work alone and nobody will answer questions: make every decision yourself and finish the whole job.

## Who wants what
The game's owner (sneed) does not program. He wants to see what **you** can do as the designer of a procedural city
street for his game, start to finish: you set the rules, you write the generator code, you plan the art pieces and
write the briefs that later Astra jobs (you again, one job per brief) will model. He will judge your street against
another version made a different way, so it is your own design. Make it the best street you can.

His words: "an urbworld street ... more detail like pavements, roads etc ... with a big skyrise ... I'm fine if it
has to use 100 pieces (do what's necessary for quality) ... the aesthetic is key: urbworld, RimWorld-realistic."

## The game and the setting (read `reference/`)
- Rim3D: a single-player 3D colony game in Unreal 5 closely based on RimWorld, photoreal, third person, hot wet
  tropical world in the far future. `reference/repo/CLAUDE_rules.md` (the project's rules), `lore.md`, `naming.md`
  (our names: an "urbworld" is a **sprawl world**; never use RimWorld's proper names).
- The city is **Thalassa** (`city-districts.md`, `city-buildings.md`): a sprawl-world megacity on a tropical coast,
  750 years of layers: pale ceramic-clad Lattice-era super towers (old, tall, dead and stripped above, patched and lived
  in below), Fray-era rendered block and scrap, Reach-era steel and glass, and the Concord's clean white stone and gold.
  Crowded, worn, humid, rain-streaked, mould, cables everywhere, real lived-in streets. NOT neon cyberpunk, no
  brands, no readable words except small generic stencils and numbers. Concept art in `reference/concepts/A*.png`
  (mood and era mix: follow it). `concepts/claude_shoprow_SR6_quality_bar.jpg` shows the asset quality expected of
  every piece.
- **Your street:** one city block's street of Harbourside or the Concord Core edge (your pick, say why): a road with
  its lanes, kerbs, gutters, drains, manholes, crossings and markings; pavements with their paving, street lights,
  power and telecom poles or ducts, signs, bins, trees in pits or planters, bollards, stalls; the buildings along both
  sides of the street, including **one big skyrise / mega tower** (Thalassa's super towers are 12-60 storeys; your
  tower is a landmark of the block), plus the mid-rise buildings around it. It must work as a game map: walkable at
  street level, every building's ground floor and the tower's lower floors (game levels 0-3) are real buildable,
  walkable, destructible cells; above level 3 the tower is a **shell** (read "Shell storeys" in city-buildings.md:
  outer bays you can damage and burn, no inside). Decide yourself how the tower's lower and upper parts are built.

## Hard rules (the game needs these)
- Grid: 1 m cells, 3 m storeys, game levels 0-3 walkable; walls 0.25 m thick on a cell's centre line; doors and
  windows fit cells. Units metres. Piece models face -Y, Z up, origins stated per piece.
- The generator is **plain C++20**, no Unreal code, no exceptions, no RTTI, warnings clean under
  `-Wall -Wextra -Wpedantic -Wshadow -Werror` (GCC) and MSVC /W4 (no shadowed locals, explicit casts).
  Namespace `colony::urbstreet`. Types PascalCase, functions camelCase, members trailing_, constants kName. All
  randomness through `colony::Rng` / `splitMix64` from `reference/repo/Random.h` (include it as
  `"ColonySim/Random.h"`, mark exported classes/functions `COLONY_API` from `"ColonySim/Api.h"`). Deterministic: the
  same seed and inputs always give the same pieces in the same order. Helper names in anonymous namespaces must be
  unique across the whole project (prefix them `us...`); never name anything check, verify, ensure or TEXT.
- **Generated when the map is made, saved as seed plus damage**: every piece has its own hit points; the save keeps
  only (piece index, hit points) for damaged pieces; breaking a piece breaks what hangs on it. Use the game's numbers:
  walls of block are the game's Wall (300 hp) x stuff factor 0.8; doors the game's Door (160); set dressing steel 150,
  timber 100, glass/plastic/cloth 60; invent no number the game already has. Shell bays per city-buildings.md.
- Content stays small: shared tiling materials and trim sheets with masks (tint, grime, edge wear, wet) so one piece
  set makes many different buildings; plan the texture budget and say what it adds up to on disk in Unreal
  (BC7, mips).
- Piece budget: **up to about 100 pieces** (variants count as pieces), only as many as quality needs. Every piece gets
  pre-fractured chunks (see `astra_shared_rules.md`).

## Deliver, in this folder
1. `DESIGN.md`: your street's rules (the shape grammar: street cross-section, block and plot rules, building types and
   how they are massed, facade, trim, clutter and wear passes, the tower's construction and shell, how variation
   comes from the seed, hit points and breaking, what is saved), the piece list (name, size, origin, material,
   what it is, which job), the material/texture plan with its disk budget, and what you would do next.
2. `code/UrbStreet.h`, `code/UrbStreet.cpp`: the generator. Its API must include
   `std::string colony::urbstreet::toJson(...)` for a whole generated street from a seed, written in **this JSON
   schema** (the preview renderer reads it):
   `{"buildings":[{"seed":N,"originX":0,"width":W,"depth":D,"storeys":S,"setback":0,"grime":G,"pieces":[{"mesh":"UR_Wall_A","part":"UR_Wall","level":0,"x":..,"y":..,"z":..,"yaw":0|90|180|270,"tint":[r,g,b],"hp":..,"maxHp":..,"parent":-1,"size":[sx,sy,sz]}]}]}`
   with x, y, z the piece origin in street metres (x along the street, street centreline at y = 0 or your choice
   stated in DESIGN.md, z up), yaw in degrees about Z (models face -Y at yaw 0), tint linear RGB 0..1, size the
   piece's bounding box in its own frame. Put the road and pavement pieces in a "building" entry of their own
   (or several) so everything is in one list. `code/street_cli.cpp`: `street_cli <seed> <out.json>`.
   `code/tests.cpp`: doctest-style or plain asserts in a main() (no exceptions): determinism, no two cell pieces in one
   cell, every wall ring closed, damage save/restore. Build and run them here (`g++ -std=c++20 ...`, put
   `ColonySim/Random.h` and `ColonySim/Api.h` on the include path from `reference/repo`).
3. `jobs/UR_<n>.md`: one brief per piece job (8 to 10 pieces each, about 10 jobs), each complete on its own for an
   Astra run (the shared rules `astra_shared_rules.md` and the final-quality rules are appended to each by the runner;
   say only what is specific). The first job makes the shared material library (`UR_Library.blend` + `textures/`) that
   later jobs load; say in `jobs/jobs.json` the order: `[{"job":"UR_1","needsLibrary":false}, ...]`.
4. `preview/`: render your generator's street for 3 seeds in Blender with simple stand-in boxes sized from "size",
   coloured by tint (Cycles CPU, 1280x720, a street-level view and an aerial view each), so the layout can be judged
   before the art exists. A `contact_sheet.jpg` of those.
5. `REPORT.md` (max 40 lines): what you designed, piece count, texture budget, test results.

## This machine
A Linux cloud container: 4 CPU cores, no GPU, 15 GB RAM. `blender` on PATH runs Blender 5.3 headless
(`blender -b -P script.py -- args`); ignore the shared rules' Windows no-window notes. Cycles on CPU: about 40 s per
1024 px image at 128 samples; use OIDN. g++ 13 and cmake are installed.
