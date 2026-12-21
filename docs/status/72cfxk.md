# Signs, shop fronts and graffiti for city streets (2026-12-21)

sneed 2026-12-21: "Signs, shop fronts and graffiti, so city streets don't repeat (free assets etc, you code it)" and
"when i want to see procedural gen work i dont want blank tiles ... show me how it looks with the textures". Built on
the Thalassa city branch (`claude/project-thread-gklgn0`); cloud only, **no PR until the coordinator says the PC test
line is clear** (it then goes in with the city PR or right after it).

- Sim (plain C++): `ColonySim/ShopFronts.h/.cpp` dresses a street's ground-floor frontages with a trade, name,
  tagline, hours, front, shutter height, awning, colour scheme, signs (text, font, size, mount, light, lit, flicker,
  dead letters, wear) and paint (tags, throw-ups, pieces, stencils, slogans, crew marks, scratches, layered posters,
  Concord notices, stickers, paint-overs). No-repeat rules, headroom, district contrast and crew turf in
  `docs/design/shop-fronts.md`. Tests `Tests/ShopFrontsTests.cpp` (10 cases). `simrun --shopfronts`.
- Data: new def folders `ShopTrades` (35 trades), `SignStyles` (17 sign kinds), `ShopFronts` (10 fronts, 8 awnings,
  16 colour schemes, 9 district rule sets), `Graffiti` (11 paint kinds), `SignWords` (word banks and colours).
- Tools: `tools/signs/` fonts list (60 free OFL/Apache fonts) + `get_fonts.py`, texture baker `bake.py`, textured
  Cycles street previews `street_preview.py` + `blender_street.py` (free Poly Haven scans).
- **Not done (needs the PC, later task):** Unreal `UShopFrontSubsystem` (sign kit meshes, baked sign face array,
  paint decals, lit by the hour), feeding citygen's real frontages into it, and the fonts/scans art step in
  `tools/art_steps.json`.
