# City venues: one big place on its own ground

A venue is a single large public place of a city (stadium, garrison; a slave market, port hall or baths would be the same thing). The
street wall in `city-district-rules.md` fills blocks with small houses; a venue takes a whole oblong and lays itself out.
Code: `ColonySim/CityVenues.h`, `Private/CityVenue*.cpp`. Tests: `Tests/CityVenueTests.cpp`.

## How it works

- The scene file (`data/city/scenes/*.json`) lists them: `"venues": [{"id", "type", "x", "y", "yaw"}]`, metres in the city's own
  coordinates, front towards local -Y. The pieces, people and lamps are never in the file.
- `clearVenues` runs first: no plot, house or stall on the ground, streets stop at its edge.
- `dressVenues` runs last: `clearApproach` empties the 9 m of street before the gate (poles with their wires, cars, plants), then the
  type's own function puts everything down through `VenueSite`.
- Every random choice comes from `site.stream("name")`: the seed, the venue's id and that name. Changing one part never reshuffles another.
- Pieces are ordinary `VN_*` rows in `data/city/district_pieces.json`, with four detail levels and measured or hand-made solid shapes, so
  the map under them (`CityGround`) is walkable and blocked without anything extra.

## Add a type

1. `CityVenue<Name>.cpp`: `void dress<Name>(VenueSite& s)`, in local metres. Declare it in `CityVenueKit.h`, add a row to the table in
   `CityVenues.cpp` (half width, half depth, half gate).
2. Pieces: `tools/citygen/district/venue_<name>.py` with a `PIECES` dict, made from `venue_shapes.py`; list it in `kit.py`. Look
   at one with `piece_view.py`. Export with `export_kit.py --only <names>`, then `--join --keep` into the catalogue.
3. A line per piece in `CityDistrictDetail.cpp`, or it vanishes at 18 m on Low.
4. Anything one walks through (gate, arcade, tunnel) needs `hull` or `oblong_hull` shapes: the automatic solid fills openings.
5. A test that walks from the square through the gate to the heart of the place, and one that its walls hold.

## Harbour Bowl (`Stadium`, 132 x 128 m)

A fighting pit, not a ball ground, read as a colosseum that spacers keep standing. Forty bays round an oblong sand pit: two straight sides
of five, two round ends of fifteen. The outer wall (`venue_arches.py`) is two arches a bay on three storeys: ground arcade with stalls and
betting windows, open gallery, an upper storey, each with half columns of its own order, and a closed attic with small square windows,
bronze discs and brackets on top. From bay 4 to bay 13 the upper storeys have fallen (`kFallFirst`, `kFallLast`) and end in ragged broken edges. The
rim sci-fi part is what holds it up: a leaning steel and enamel pylon every fourth bay, lattice spars for the patched sails, a glowing
board over the main gate, screens over the ring. On the sand: grated hatches, cover to fight behind, the governor's box over the back gate.
Four gates; the main one is ten metres wide and has turnstiles with two lanes open. In front a forecourt: curved rows of food stalls,
ticket booths with queues, palms with bulbs between them, the champion's statue to one side.
Tonight's bout stands in the ring. Spectators are the game's own bodies, cut down to about 2,200 triangles close by and far fewer from the other stand (`venue_crowd.py`).

## Harbour garrison (`Garrison`, 58 x 58 m)

A walled yard: four-metre wall panels between corner towers, a gatehouse with sliding leaves, barracks in three set-back storeys with cut
corners under a sensor mast across the back, the armoury's open counter hall on the left, three vehicle bays on the right, a drill square with the
orbit star in its floor. Smaller than `CT_Garrison` in `city-buildings.md` (60 x 40 with rooms inside): the barracks here are a shell.
In the yard: a parked six-wheeled carrier, lighting masts, slot drains, sandbags, a generator, a fitter's cart; duct work on the low roofs.

## Detail and weather by rule

- `venue_shapes.plates()` makes every plated wall. Beside plain plates it now and then leaves a hatch, vent slots, a riveted patch, a pressed
  groove, a stencilled number, or a plate taken off with the wiring open behind it. `conduits`, `downpipe` and `camera` dress a wall in one line.
- `weather.py` ages every `VN_*` piece once, when it is made: dirt where wiping never reaches, water marks under ledges, moss on level tops
  and at the foot, chipped edges down to rust. It is kept in the vertex colours, which the surfaces multiply already: no texture, no
  material, no draw, no work while playing. Set `RIM3D_WEATHER=<folder>` to keep results between runs of the preview.
- `weather.fewer()` then lets surfaces that cover under 5 % of a piece borrow a kin's, tinted, so a piece costs fewer draws.
- Windows are plain glass: `pane()` numbers the rooms behind a piece's windows, so each looks different and about one in four has a soft lamp on at
  night, none by day. Leave `lit` at 1 for venue pieces; the room decides. A light's last two numbers are colour (kelvin) and watts, in that order.
- The Concord's emblem: `emblem(m, frame, x, z, R, d, kind)`, never a star drawn by hand. Its pictures (`IS_Emblem_*`, `IS_Medal_*`, `IS_EmblemCloth_*`, project files
  `bhmdtz/emblem/`) are a `picture_mat` slot: copy them into the borrowed pieces' `textures` folder before `pack.py`; the preview reads them from `RIM3D_EMBLEM`.
- The sand's worn paths, stains and raked rings are vertex colours of `VN_ST_Pit`; ruts and prints lie on top; `VN_ST_Litter*` are the lost things.

## Look

Spacer empire: no crowns, no yellow and black stripes. Ivory and grey plates over a dark core, 45 degree corners, thin gold, crimson
cloth between rails, orbit star. Street lamps and windows are the district's own pieces, so an improvement there shows here too.

## Not done

- Never compiled into or seen in Unreal. Needs the `VN_*` models packed for the PC (`pack.py`) and art step `district-art` again.
- The stands are scenery: people sit there, nobody can climb them. No fights or games are held, no tickets, no soldiers on duty.
- Crowd and guards are placed figures; the game should fill the places near the player with living pawns.
