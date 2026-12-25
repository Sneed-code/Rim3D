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
board over the main gate, screens over the middle. On the sand: grated hatches, cover to fight behind, the governor's box over the back gate.
Four gates; the main one is ten metres wide and has turnstiles with two lanes open. In front a forecourt: curved rows of food stalls,
ticket booths with queues, palms with bulbs between them, the champion's statue to one side.
The floor is for any show, fights, races, plays or punishments: there is no ring. Tonight's bout stands on the open sand. Spectators are the game's own bodies, cut down to about 2,200 triangles close by and far fewer from the other stand (`venue_crowd.py`); in the game the
nearest are real pawns, the bout is real and the screens follow it: `arena.md`.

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
- The floor (`VN_ST_Pit`): `sand_height()` is the ground by rule (soft heaves and hollows of a few cm, flat along the ways in, blown up against the wall); two scans,
  sand and grit, in patches; ruts, drag marks and footprints are pressed shapes with raised lips; damp and old blood are vertex colours; stones collect at the
  wall; `VN_ST_Lift` and `VN_ST_Trap*` are the hatches, `VN_ST_Litter*` the lost things. Flat enough to fight and walk on everywhere.
- Ground above the street: push a `Slope` (a straight strip from height za to zb) to `Output::slopes` and `stampCity` raises the walking ground there, so
  everybody can use it with no new rule. Works only where the piece is solid underneath (the raised earth must stay hidden): stands, stairs, terraces, not
  galleries over rooms. Give the piece hand-made hulls that leave the strip open, at least 1.9 m wide, and test it like the way up in the stadium: `stadiumWay()`
  and `WAY` in `venue_stadium.py` hold the same numbers.
- Vehicles: `venue_vehicle.py`. `ship_plate(m, first, r)` turns white, grey, dark and steel into the imperial ship's sheets (`VN_HULL*`), 2 m a repeat on
  plates, .45 m on small parts, every part with its own spot and tone.

## Look

Spacer empire: no crowns, no yellow and black stripes. Ivory and grey plates over a dark core, 45 degree corners, thin gold, crimson
cloth between rails, orbit star. Street lamps and windows are the district's own pieces, so an improvement there shows here too.

## Not done

- Never compiled into or seen in Unreal. Needs the `VN_*` models packed for the PC (`pack.py`) and art step `district-art` again.
- Only one bay of the stands can be climbed; the rest is scenery with seated people. No fights or games are held, no tickets, no soldiers on duty.
- Crowd and guards are placed figures; the game should fill the places near the player with living pawns.

## Lamps, breaks, screens, cloth (12-23)

- **Lamps** all come from `venue_lamps.py`: `beam` (flood and headlamps), `pendant`, `bulkhead`, `tube`, `beacon`, `marker`. Each has a housing, a silver reflector
  (slot `VN_MIRROR`), a bulb or thin tube, the only thing that glows (`VN_BULB`), and glass (`VN_LENS`). Off by day it still reads as a lamp. The shared lamp kit can
  replace the insides of these six functions, or the three slots, without touching a model. In Unreal the glass is dithered, because Nanite takes nothing translucent.
- **Breaks** come from `venue_breaks.py`: `broken_top` (a shaft with its skin bitten through and a torn top), `torn_end`, `lump`, `scree`, `dust`, `bar` (ribbed, bent, of
  different lengths), `hoop`, `crack`, `spall`. The raw inside is `VN_BREAK`. Never end a broken thing in flat faces.
- **Screens**: `venue_shapes.feed()` builds the frame; `venue_broadcast.py` draws the picture from `data/city/arena_bouts.json` (who fights, for whom, odds, score). It
  photographs the two figures that stand on the sand, draws at the screen's own coarse lamps and ages it module by module. Slot `VN_SCREEN`; its emissive
  picture is one texture parameter (`Emit`), so a video texture can take its place. After a change: `--faces`, then `--sheet`, and put the four `VN_Screen_*.jpg` in the borrowed `textures`.
- **Cloth** hangs on slots of its own (`VN_CRIMSON`, `VN_SAIL`, `VN_FLAG`, `CLOTH`), ready for the shared wind rule. Nothing here moves it yet.
  How it hangs comes from `venue_cloth.py`: three sheets from Blender's cloth simulation (`laced`, `loose`, `sill`) in `data/city/cloth_folds.json`. `fold()` bends any
  grid, seam or emblem laid on it by the same folds, `soil()` bleaches the ridges and dirties the lower hem. Use them for every new banner; `--make` draws them again.
- **Look of the people on the sand**: actions `fight` and `second` wear padded hide (`P_PAD`), never market clothes.

The railway station (`CityVenueStation.cpp`, `venue_station.py`) is a venue too: [railway.md](railway.md).
