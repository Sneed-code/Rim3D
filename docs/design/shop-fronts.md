# Shop fronts, signs and street paint

_sneed 2026-12-21: "Signs, shop fronts and graffiti, so city streets don't repeat (free assets etc, you code it)."
Built for Thalassa's streets (city-districts.md) on the city generator branch; also fits any town later._

## What it does

The city generator hands over the ground-floor **frontages** of a tile: one per shop unit or blank wall, in order
along each street (id, street, district, position, width, storey height, storeys). `colony::shopfronts::dress()`
gives each one:

- a **trade** (35: noodle bar, fishmonger, apothecary, machine repair, pawnbroker, Concord ration depot, guild office,
  empty unit...) picked by district, with **opening hours**;
- a **name** from word banks and name forms ("Auntie Mo's Broth House", "The Crooked Lantern", "No. 14 Silks",
  "Harbourside Remedies") and sometimes a **tagline** ("Since 6631", "Cash or Silver");
- a **front** (roller shutter, glazed window, open stall, counter hatch, folding timber doors, steel grille, curtained
  doorway, garage bay, stone arcade, boarded up) with its scanned material and the **shutter height** for the hour;
- an **awning** (striped, plain, scalloped, canvas, corrugated iron, patched tarp, glass, none) with depth, drop and
  colours;
- a **colour scheme** (16 four-colour schemes, some favoured by rich or industrial districts);
- its **signs** (17 kinds): painted fascia, backlit fascia box, raised lit letters, brass plaque, tall projecting
  lightbox, projecting enamel sign, hanging board, neon script, bulb marquee, LED ticker, lettered paper lanterns,
  cloth banner, lettered awning valance, hand-lettered board, chalk menu A-frame, window lettering, painted wall
  advert, faded old fascia. Each has text, font, colours, size, mount, light kind, whether it is lit at that hour,
  flicker, dead letters and wear;
- the **paint** on its walls: tags, throw-ups, wall pieces, stencils, slogans, crew marks, scratched tags, pasted
  posters in layers, Concord notices, sticker clusters, and painted-over patches. Each has text, font, colours, size,
  place (wall, pier, shutter, door, glass, high wall), tilt, age, drips.

## Rules that stop streets repeating

| Rule | How |
|---|---|
| No trade twice in a row | market trades (fish, fruit, spices, cloth, noodles, grills) may pair, never three |
| Trade cap per street | at most 1 + n/4 of any trade on a street of n frontages |
| Names unique | every name in a dress() call is different (empty units excepted) |
| Colours | a scheme never matches either neighbour |
| Main sign kind | the same kind as either neighbour's main sign is 12x less likely |
| Fronts and awnings | the neighbour's front or awning is less likely |
| Hours | each shop's hours wobble by up to an hour, so a street does not shut at once |
| Signs do not collide | projecting signs at a frontage's right end, hanging boards in from the left, one sign per wall area |
| Headroom | nothing over the pavement hangs below 2.4 m; awning edges no lower than 2.15 m |
| Districts differ | shop share, graffiti, posters, stickers, paint-overs, Concord notices, wealth (wear) per district |
| Turf | graffiti belongs to the crew whose turf (a 120 m grid, fixed by the seed) the wall stands in; 15% rival tags |
| Crews look the same city-wide | a crew's two colours and its writers come from its name, not the seed |

The Palatine is near spotless (95% of paint is painted over, Concord notices); Harbourside, the Stacks and the
Drowned Coast are covered; shut shutters attract the most paint.

## Data (all in `data/defs/`)

| Folder | What |
|---|---|
| `ShopTrades/` | trades: words, fronts, sign kinds, district weights, hours, cluster |
| `SignStyles/` | sign kinds: mount, sizes, lines, case, light, flicker, dead letters, wear, background, fonts, district weights |
| `ShopFronts/` | fronts (`part: front`), awnings (`awning`), colour schemes (`palette`), district rules (`district`) |
| `Graffiti/` | paint kinds: sizes, reach heights, surfaces, fonts, text source, colour rule, layers |
| `SignWords/` | name forms, owners, adjectives, places, nouns, local words, taglines, menu items, slogans, writers, posters, notices, colours |

Fonts: 60 free fonts (SIL OFL 1.1 or Apache 2.0, Google Fonts repository) listed in `tools/signs/fonts.json`;
`tools/signs/get_fonts.py` downloads them (not in Git).

## Code

- `ColonySim/ShopFronts.h` / `ShopFronts.cpp`: `Rules::load(defs)`, `dress(frontages, rules, seed, hour)`,
  `frontagesFromJson`, `testStreet`, `toJson`. Plain C++20, deterministic (`colony::Rng` per frontage from its id).
- Tests: `Tests/ShopFrontsTests.cpp` (defs load, determinism, independence of other streets, no repeats, variety,
  bounds and headroom, district contrast, turf, hours).
- `simrun --shopfronts out.json [--shopfronts-in frontages.json | --shopfronts-street HA:40] [--seed N] [--hour H]`.

## Textures and previews

- `tools/signs/bake.py dressing.json OUT`: bakes every sign face (colour + glow mask; per-letter lantern textures)
  and every paint decal (RGBA) from the fonts with brush rules: spray overspray, drips, bubble outlines and shine,
  3-D block pieces, stencil haze, torn layered paper, sticker clusters, roller paint-overs, wear (dirt, sun fade,
  rust bleed, chips).
- `tools/signs/street_preview.py OUT --scans DIR --fonts DIR [--district HA --hour 21]`: two rows of frontages across a
  10 m lane, dressed, baked and rendered in Cycles at eye level (`blender_street.py`) with free Poly Haven scans:
  painted plaster, concrete, brick, real roller shutters, corrugated iron, timber, asphalt, pavements, fabric.

## Unreal side (next, needs the PC)

`UShopFrontSubsystem` places the same things from the JSON: sign meshes from a small kit (box, blade, plaque,
lantern, A-frame), sign faces baked at load into a texture array by the same rules (or a runtime canvas), decals
(DBuffer) for the paint, emissive strength from the hour, Niagara-free flicker in the material. Shop names and hours
feed the town brain (what is open, where to buy).
