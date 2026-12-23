# Realistic breaking

sneed 2026-12-11: blown-up furniture broke into grey colourless blocks. Every structure and prop should break like the
real thing (Kingdom Come level): along its own parts, each part cracking the way its material cracks, with real
materials inside the cracks, dust in its own colour, sparks off metal. One system for all buildings, so the 1000+
models still to come break by themselves. Cosmetic only (the sim's `BuildingWrecked` event decides that it breaks,
[destruction.md](destruction.md)).

## The pieces: made offline, once a model

Art step `breakables` (`tools/art_steps.json`), on sneed's PC:

1. `tools/breakage/list_models.py` lists every building drawn with its own model (`visual.mesh`, each `visual.stuffMesh`),
   with the def's first guess at what it is made of (`breakcore.prior_for`: its stuff categories, the first weighing most;
   what it costs; words in its name, e.g. Bed is soft, Toilet ceramic; `assets/breakage.json` `nameHints`). A def can say
   it outright with `visual.breakAs` (a class below). New defs are picked up by themselves.
2. `-run=BreakArt -Materials -Export`: imports the inside textures and makes the inside materials; writes each model's
   triangles, material slots and a 64 px copy of each slot's colour, roughness and metal maps to
   `game/Saved/Breakable/src` (`.r3m` + `.json`, with the package's hash).
3. `tools/breakage/fracture.py` in Blender splits each model:
   - **Parts** are its real pieces: separate mesh islands (legs, seat, back, cushion, frame), tiny bits merged into the
     nearest part, at most 24 parts. Never random Voronoi.
   - **What each part is made of**: the part's average colour, metalness and roughness, read from its own textures,
     times the def's guess (`breakcore.classify`): a steel bed with a mattress comes out a metal frame with soft cushions.
     Frame materials (wood, stone, brick, concrete, metal, electronics, straw, card) are only picked when the def makes
     them at least 60% as likely as its likeliest one, so plain grey paint is painted metal, not stone; cushions, plastic
     trim and glass go by look. Pieces a crack leaves with no faces are dropped.
   - **Cracks**, 2 to 6 per large part (fewer for small ones, none for tiny ones), cut with displaced slabs shaped by the
     material: wood splinters in long jagged teeth along the grain, stone and ceramic in smooth curved shells, brick along
     its courses, concrete crumbly, metal and cloth in few ragged tears, electronics split at panel seams, plastic sharp,
     glass in shards from the impact point.
   - **Insides**: each crack face gets an inside material by the part's class and tone (light pine shows light grain, a
     dark part dark grain; across the grain wood shows its end grain; gold shows gold), tinted toward the part's own
     colour through its vertex colour.
   - Walls and other buildings drawn from their stuff break as **kits**: one cell of wall built of stone blocks in
     running bond, a timber frame with plank skins, or steel sheet on studs, each piece cracked like any part.
   - Budget: at most 72 pieces and 24k triangles a model (decimated past that); pieces under 9 cm fade a few seconds
     after they come off.
4. `-run=BreakArt -Build`: one Chaos geometry collection per model, `/Game/Rim3D/Generated/Breakable/<Model>/GC_<Model>`:
   pieces under one cluster per part, parts under the root; bone names carry what the game needs
   (`P03_C01|wood|8c5c33`: part 3, crack cell 1, wood, the part's colour). The model's own materials are allowed on
   geometry collections.

Only new or changed models are redone (hashes of the model package and of the rules in `game/Saved/Breakable`), so a
new building costs seconds, not the whole list. `python tools/breakage/fracture.py` outside Blender does nothing; the
self test (`blender -b -P tools/breakage/fracture.py -- --selftest <folder>`) breaks a made-up chair and the three kits
and renders them.

## Inside materials

39 of them, all CC0 from ambientCG (1K, art step `break-inside-textures`, `tools/breakage/inside_textures.py`, into
`game/Content/ThirdParty/BreakInside`): wood grain light, mid, rough; end grain light and dark; chipboard; bright, brushed,
torn, hollow, rusted and raw iron; copper, gold, silver; carbon weave; circuit board; plastics white, grey, black;
rubber; plain concrete and concrete with rebar; granite, limestone, sandstone, slate, marble; brick clay; foam, wool
stuffing, cloth weave; leather; cardboard; straw; porcelain; glass edge. Each has a tint, how much the part's own colour
shows through, roughness and metalness (`assets/breakage.json` `insides`). A wall shows its stuff's inside
(`stuffInside`: granite shows raw granite), else its stuff category's (`categoryInside`).

## Breaking in the game

`UWreckSubsystem` (`WreckSubsystem.cpp`), on `BuildingWrecked`: finds the model's geometry collection (or the kit of the
wall's stuff category, stretched to the wall and turned along its neighbours, drawn in the stuff's own surface with the
stuff's inside; a model made of a stuff, such as a wooden or steel table, breaks its frame parts as that stuff and shows
the stuff's inside in their cracks), puts it exactly where the building stood (its footprint, facing, the model's offset and scale), and:

- **Joints first**: the root lets go, so the parts come off one another (a chair's legs, back and seat).
- **Then cracks by material and distance**: each part close enough to what broke it cracks if that was enough for its
  material (`classes.strength`: soft, glass and card go easily, wood splinters, stone takes more, metal only right by a
  blast); parts nearly that hurt crack a moment later as they land. What broke it: the blast just before (sim
  `Explosion` events, within 3 s and reach), else the last bullet or blow on it, else it gives way where it stood.
- **A push** out from the blast (or the hit), stronger the bigger the blast.
- **Dust, splinters, sparks**: each break throws photo dust in the part's own colour (wood light splinter dust, stone grey
  powder); metal throws sparks, electronics sparks and arcs. At most 16 effects a wreck, 5 a frame.
- **Settling**: pieces lie still and Chaos puts them to sleep; small ones fade. The invisible floor holds up only
  falling pieces (not pawns, bullets or the camera). The wreck goes when its rubble is cleaned; `Wreck.MaxPieces` caps
  pieces lying about (oldest wreck first).

A building with no pre-broken model yet falls apart into the old stuff cubes. Console: `Wreck.Breakable` (0: always the
cubes), `Wreck.Enabled`, `Wreck.MaxPieces`.

## Checks

- `tools/tests/test_breakage.py`: the rules file, the model list and first guesses, telling parts apart by look,
  insides by tone and grain, bone names, the piece files, the kits.
- Smoke test `breakage` (`SmokeTestBreakage.cpp`): every model in the art step's list (and the wall kits), four to a
  row: a picture of the row standing, then each blown up by a blast beside it with frames at 0.15, 0.5, 1.2 and 3 s and
  once it lies still (`Saved/Smoke/breakage`). Fails if a model with a pre-broken asset or chunks of its own didn't break as it.

## Later

Collapsing roofs and upper floors onto the pieces; pieces that keep their scorch; a building partly broken (a chair
leg shot off) while it still stands.
