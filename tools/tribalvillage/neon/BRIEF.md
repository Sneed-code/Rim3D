# Job TV: a tropical clan village: procedural textures + village generator  [Gemini 4 Neon HIGH, pass 1 of 2]

You work alone and nobody will answer questions: make every decision yourself and finish the whole job.

## Who wants what
The game's owner (sneed) does not program. He is trying **you** as the designer of a procedural **tropical tribal
village** for his game, start to finish, in two parts:
1. **Procedural textures**: code that generates the village's tiling PBR materials: palm-leaf thatch, bamboo, mud
   (wattle-and-daub / earth plaster), carved hardwood, woven mats.
2. **The village rules and generator code**: a seeded shape grammar that lays out a whole village and every
   building piece by piece, in the same style as the game's two city generators (`ref/style_example/`: the shop row
   tenement generator and the urbworld street generator, read both DESIGN docs and headers first).
His words: "proc gen textures - and making the rules for tribal too - like a village set (in the tropics)".
If it is good, the game uses it, so make it the best you can. A second pass will follow with renders of your
village and textures, compile and test results, and a critique.

## The game and the setting (read `ref/`)
- Rim3D: a single-player 3D colony game in Unreal 5 closely based on RimWorld, **photoreal**, third person, hot wet
  tropical world in the far future (year 6650, a "fray world" with older tech in the wilds). `ref/CLAUDE_rules.md`
  are the project's rules. RimWorld's tribes are our **clans** (`ref/naming_excerpt.md`): gentle clan
  (`ClanGentle`), fierce clan (`ClanFierce`), savage clan (`ClanSavage`); never use RimWorld's proper names.
  Clans live off the land with older tools, treat the attuned (people with resonance, our psychic powers) as
  shamans (`ref/lore_excerpt.md`).
- Today a clan base on a world-map settlement is a simple grid of wooden rooms (`ref/settlements.md`). Your village
  is the realistic replacement for tropical biomes: it must still give the game what that needs (beds for 8 to 30
  people, a trader's spot, a campfire, cooking, storage, workshop, places for guards and villagers to wander).
- **Look**: a real lived-in tropical village, grounded and photoreal (think Southeast Asian, Pacific and Amazon
  vernacular building blended into one clan culture of this world): stilt houses of bamboo and hardwood, deep
  palm-thatch roofs (hip, gable, saddle-ridge, round cone), woven-mat and split-bamboo walls, mud-daub walls on
  some, carved and painted hardwood posts, gable boards and totems, a longhouse, a granary on posts with rat
  guards, cook shelters, drying racks, gardens (taro, banana, cassava), a central dance/fire ground, swept earth
  paths, fences of bamboo or living hedge, water jars, a canoe landing when there is water. Weathered, humid, mossy,
  sun-bleached, rain-stained. No fantasy, no cartoon, no modern materials except the odd salvaged scrap.

## Hard rules (the game needs these)
- Grid: 1 m cells, 3 m storeys (game levels), walls 0.25 m on a cell's centre line, doors fit cells. Units metres.
  Piece models face -Y, Z up, origin stated per piece. Raised stilt floors: say exactly how the game treats them
  (which cells pawns walk on, how they get up: ladder, notched log or steps, and at what height); keep it something a
  cell-grid colony sim with 3 m levels can support.
- The generator is **plain C++20**, no Unreal code, no exceptions, no RTTI, warnings clean under
  `-Wall -Wextra -Wpedantic -Wshadow -Werror` (GCC) and MSVC /W4 (no shadowed locals, explicit casts).
  Namespace `colony::tribalvillage`. Types PascalCase, functions camelCase, members trailing_, constants kName.
  All randomness through `colony::Rng` / `splitMix64` from `ref/Random.h` (include it as `"ColonySim/Random.h"`,
  mark exported classes/functions `COLONY_API` from `"ColonySim/Api.h"`). Deterministic: same seed and inputs give
  the same pieces in the same order. Separate random streams per pass (as the shop row does). Helper names in
  anonymous namespaces must be unique across the whole project (prefix them `tv...`); never name anything check,
  verify, ensure or TEXT. Include every header you use.
- Inputs at least: seed, clan kind (gentle / fierce / savage: changes size, defences, decoration, wealth, tidiness),
  population, the site rectangle, and an optional water edge (which side is a river or shore) plus a slope or
  ground-height hint if you want one. The village must fit and react to the site (stilts higher near water, canoe
  landing on the water edge, gardens on the open side, etc.).
- **Generated when the map is made, saved as seed plus damage**: every piece has its own hit points; the save keeps
  only (piece index, hit points) for damaged pieces; breaking a piece breaks what hangs on it (a post brings down its
  roof section, etc.). Use the game's numbers: the game's `Wall` is 300 hp and `Door` 160, times the stuff factor
  (wood 0.65; mud/earth: say which RimWorld-like stuff you map it to and its factor); wood flammability 1.0. Plant
  stuff like thatch, mats and bamboo slats: 60 hp (set-dressing cloth/plastic number) unless you justify a game
  number. Fire matters a lot here: thatch villages burn. Give pieces a flammability and a fire-spread neighbour list
  like UrbStreet's `fireTargets`.
- Content stays small: shared tiling materials (your textures) plus a carved-wood trim sheet, with masks
  (tint, grime, edge wear, wet) so one piece set makes many different houses; plan the texture budget and what it
  adds up to on disk in Unreal (BC7, mips).
- Piece budget: about 40 to 70 pieces (variants count), only as many as quality needs. The pieces themselves are
  modelled later in other jobs: you write their list, not the models.

## Deliver, in this folder
1. `DESIGN.md`: the village rules (site analysis, the layout grammar: plaza, paths, house plots, zones, how clan kind
   and population and water change it, building types and how each is massed from pieces, roof forms, trim,
   clutter and wear passes, variation from the seed, raised floors and how pawns use them, hit points, breaking and
   fire, what is saved), the piece list (name, size, origin, material, what it is), the texture/material plan with
   its disk budget, and what you would do next. Mention RimWorld numbers you used.
2. `textures/make_textures.py`: generates the materials. **Pure Python 3 with numpy and Pillow only** (no Blender, no
   GPU). `python make_textures.py --out DIR --size 2048 [--seed N]` writes for each material `<Mat>_BaseColor.png`
   (sRGB), `<Mat>_Normal.png` (OpenGL, +Y up), `<Mat>_ORM.png` (R ambient occlusion, G roughness, B metallic),
   `<Mat>_Height.png` (16-bit) and `<Mat>_Mask.png` (R tint, G grime, B edge wear, A wet). Every map **tiles
   seamlessly** (wrap-around noise / periodic construction, not just mirroring), deterministic from the seed.
   Materials at least: `TV_Thatch` (layered palm-leaf/grass thatch courses, as seen on a roof slope, V up the
   slope), `TV_Bamboo` (round culm surface for poles, nodes every ~30-40 cm along V), `TV_BambooSlat` (split-bamboo
   wall panel), `TV_Mud` (earth plaster with straw, cracks, finger smears), `TV_CarvedWood` (a trim sheet of carved
   hardwood strips: several horizontal bands of different relief motifs plus plain weathered boards), `TV_WovenMat`
   (pandanus / rattan weave, two weave patterns). State each material's real-world size per tile (texel density).
   Must run in under ~10 minutes at 2048 on 4 CPU cores.
3. `textures/preview_sheet.py`: Pillow-only contact sheet of every material's maps plus a simple numpy-lit shaded
   sphere-free "lit swatch" (height/normal lit from the side) so the textures can be judged without a 3D app.
4. `code/TribalVillage.h`, `code/TribalVillage.cpp`: the generator. Its API must include
   `std::string colony::tribalvillage::toJson(...)` for a whole generated village, written in this JSON schema (the
   preview renderer reads it):
   `{"buildings":[{"seed":N,"kind":"FamilyHut","originX":..,"originY":..,"width":W,"depth":D,"pieces":[{"mesh":"TV_Post_A","part":"TV_Post","material":"TV_Bamboo","shape":"cylinder","level":0,"x":..,"y":..,"z":..,"yaw":0|90|180|270,"tilt":0,"tint":[r,g,b],"hp":..,"maxHp":..,"parent":-1,"size":[sx,sy,sz]}]}]}`
   x, y, z the piece origin in site metres (z up), the box's bottom-centre unless you state otherwise per shape, yaw
   in degrees about Z (models face -Y at yaw 0), tint linear RGB 0..1, size the piece's bounding box in its own
   frame. `shape` is how a stand-in draws it before the art exists: one of `box`, `cylinder` (axis Z),
   `cylinder_x` (axis along local X), `cone` (round roof), `pyramid` (hip roof), `gable` (triangular prism, ridge
   along local X, peak at the top of size z), `disc` (flat round: fire pit, plaza), `plane` (ground patch).
   `material` names one of your textures (or `Ground`, `Plant`, `Water`, `Stone` for things without one). Put the
   site things (plaza, paths, gardens, fences, fire ground, landing) in "building" entries of their own so
   everything is in one list. Make the stand-ins describe the real shapes well: stilts, deck, walls, eaves overhang,
   ridge caps, so the layout render already reads as a village.
   `code/village_cli.cpp`: `village_cli <seed> <out.json> [gentle|fierce|savage] [population] [water: none|north|south|east|west]`.
   `code/tests.cpp`: plain asserts in a main() (no exceptions): determinism, no two cell pieces in one cell, every
   door reachable from the plaza over walkable cells, nothing in the water except the landing and stilts, every
   building inside the site, damage save/restore, breaking a post breaks what it holds, bed count fits population.
5. `REPORT.md` (max 40 lines): what you made, piece count, texture budget, what you could and couldn't test.

## This machine: keep it light (IMPORTANT)
This is sneed's own Windows PC and a game build may be running beside you. **Do not run Blender, Unreal, any
compiler or build tool, or anything that loads the CPU or RAM for more than a few seconds.** You MAY run
`python textures\make_textures.py --size 512` and `preview_sheet.py` on the 512 px output to look at your own
textures (a few seconds; if numpy or Pillow is missing, `python -m pip install --user numpy pillow` is fine) and
iterate on them until they look right. Write the C++ very carefully because it is compiled and tested elsewhere
(GCC 13 and MSVC); the results come back in pass 2. Work only inside this folder. Use web search for reference on
real tropical vernacular building if useful.
