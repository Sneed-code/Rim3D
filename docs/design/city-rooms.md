# Rooms one can go into in Thalassa

Asked by sneed 2026-12-27 (the important buildings), and 2026-12-29: many more, homes, offices and workshops too. 223 rooms in nine districts now. Code: `CityRooms.cpp`, `CityPresets.cpp`, `CityVenuePreset.cpp`; models `tools/citygen/district/room_kit.py`, `home_kit.py`, `hang_kit.py`; who is in them: `CityLife.cpp`; data: "rooms" in `data/city/districts.json`.

## Shops, bars, cookshops, clinics, tailors

Nobody places a room. Every closed shopfront has an open twin, a trade says what stands inside, a district says how many of which it has.

1. `fronts`: which closed bays (`of`) an open one (`open`) replaces, how thick it is (`back`), where its door is, how high the room may be, its `style` (old, fine).
2. `trades`: the least width and depth, what stands along the back and side walls, the counter, the middle, who comes (`guests`), the sign.
3. `districts`: how many of each trade. The bays nearest the square go first; two doors are never nearer than `apart`.

`openRooms` runs last in `build`, on the finished district. It joins neighbouring bays until the trade fits, checks that the house is deep enough, swaps the fronts, cuts the blank cores of the
house open, clears the way in and furnishes. A trade that finds no bay is left out. No house rule knows about rooms.

**A new trade** is a line in `trades` and `districts`. **A new front**: model it with nothing behind and hulls that leave the door free, then a line in `fronts`. **A new piece** starts with `RM_`: what
stands along a wall has its back at y = 0, is 3 m wide and at most 0.5 m deep; counters stand round y = 0, tables round the origin with seats at x = +-1.15.

- **In the sim** the house stays solid round the room, the room has a roof (`Map::setCovered`: rain and sun stay out), counters and tables are solid as measured.
- **Who works and lives there**: `uses` says at which piece somebody has something to do, where, what it looks like (`act`) and at which hours; `who` is `work` or `home`. Shops, offices and
  workshops have their `from` and `to`. `CityLife` gives 44 of the town's living people (`CityLifeRules.json`) such a place each; they work by day, eat, sit and sleep at home, and can be talked to like
  anybody. There are more places than people: whoever is far from the player and out of sight takes a place in a room nearer by.
- **Light**: rooms have lamps that burn by day too (light kind "indoor", `lit` 2). Signs outside burn at night.
- **Cost**: 12 to 44 rooms a district, instanced like everything else. Tables, goods and what hangs are drawn to 35/50/70/100 m by quality, walls and counters farther; real lights go to the nearest lamps only.

## Rooms of the story

Trades that belong to the main quest ([story.md](story.md) "In the city"): `petition` (the hall with the benches and the registrar's counter) and `audience` (the Count's anteroom, her study `behind`)
in the Palatine, `morgue` at the docks. What they add to a trade:

- `cast`: places kept for named people (`who`): `from` the left or right wall or the way in, where, seated or standing, which way they look. `CityGround::cast` has them, apart from the posts and
  homes `CityLife` gives out. A `who` that begins with "~" is an ordinary person of the town (somebody who waits).
- `place`: single pieces set by hand in the room's own measures, with their `uses`.
- `late`: takes its bay after all other trades, so that the rooms there were before stay where they are.
- `lot`: the kinds of house it may be in.

## Homes, villas, huts, offices, workshops, barns

The same rule. What they add:

- `spread`: all over the district, no two near one another, not the nearest to the square first.
- `behind`: a second room behind a wall with a doorway (bedrooms). `part` is that wall, if not the house's plain one.
- `floor`, `walls` (one kind picked for all of a room), `watts`: a trade's own shell. Homes: boards and washed plaster. Villas: parquet, cloth between pilasters with lamps. Workshops: concrete, painted block.
- `hang`: on every stretch of side wall where nothing stands, and on the wall between two rooms where nothing stands along it; `high`: a second row where the room is at least 3.6 m high.
- A front with `whole` is a house of its own that is one room (hut, barn, house on stilts): it has its walls and floor, `RM_LampHung` hangs from its roof. `gang` lays a gangway from its door to the next walk.
- **Pictures** are eight old paintings and prints, all in the public domain, on one sheet (`art_sheet.py`, slot `RM_ART`). `hang_kit.art()` frames one; it is cut to its frame's shape, never pulled.
- Indoor cloth is `RM_CLOTH` (neutral, clean; it takes any dye), not `VN_SACK`.

## Whole buildings: the hospital and the hangar

A pre-made building of the game (`data/blueprints/<name>.json`) can stand in the city as a real one: walls, doors, beds. In a scene:

    "venues": [{"id": "hospital", "type": "Preset", "preset": "FT_Hospital", "x": 1988, "y": 2326, "yaw": 270, "wide": 32, "deep": 23, "street": 8}]

x, y is the middle of building and forecourt together, yaw a multiple of 90, the front looks along the venue's -Y (the blueprint's +Y). The rules keep the ground free, pave and light the
forecourt; `Sim::raiseCityPresets` builds the parts storey by storey when the map is made, after that they are saved like anything built. **Without its blueprint file the city builds as if it
had never been named**, so scenes may name one that is still being made: the hospital (Crown Centre) and the aircraft hangar (the docks) wait for thread "Build a big hospital and aircraft hangar".

- `over` at such a venue: what rises above its roof, drawn only (`rule` of `districts.json` `buildings`, `storeys`, its box and how high it begins). Regency House in the Lanterns has it.

## Not done

- Buying at a shop's counter works through the town's trader, not per shop. Upstairs and toilets: closed. Taking things from a home isn't theft yet: what stands there is scenery.
- Shutters don't close at night.

## People at work in pre-made buildings

`CityRules.json` names the pieces somebody works at: `workAt` (on the side one uses) and `workBehind` (counters). `cityPresetPosts` (CityPresets.cpp) reads the building's
plan and gives each such piece on the ground floor one post; two pieces that share a spot share the person.
