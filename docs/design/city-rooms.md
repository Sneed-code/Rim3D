# Rooms one can go into in Thalassa

Asked by sneed 2026-12-27: the important buildings, not every one. Code: `CityRooms.cpp`, `CityPresets.cpp`, `CityVenuePreset.cpp`; models `tools/citygen/district/room_kit.py`; data: "rooms" in `data/city/districts.json`.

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
- **Who works there**: the first of the town's living people get a post behind a counter and stay there, facing whoever comes in (`TradeSystem::setPosts`). They are the same people one can talk to and trade with.
- **Light**: rooms have lamps that burn by day too (light kind "indoor", `lit` 2). Signs outside burn at night.
- **Cost**: about ten rooms a district, instanced like everything else. Tables and goods are drawn to 35/50/70/100 m by quality, walls and counters farther; real lights go to the nearest lamps only.

Not in the Drowned Coast and Greenbelt: huts and glasshouses have no front that would open.

## Whole buildings: the hospital and the hangar

A pre-made building of the game (`data/blueprints/<name>.json`) can stand in the city as a real one: walls, doors, beds. In a scene:

    "venues": [{"id": "hospital", "type": "Preset", "preset": "FT_Hospital", "x": 1988, "y": 2326, "yaw": 270, "wide": 32, "deep": 23, "street": 8}]

x, y is the middle of building and forecourt together, yaw a multiple of 90, the front looks along the venue's -Y (the blueprint's +Y). The rules keep the ground free, pave and light the
forecourt; `Sim::raiseCityPresets` builds the parts storey by storey when the map is made, after that they are saved like anything built. **Without its blueprint file the city builds as if it
had never been named**, so scenes may name one that is still being made: the hospital (Crown Centre) and the aircraft hangar (the docks) wait for thread "Build a big hospital and aircraft hangar".

## Not done

- Buying at a shop's counter works through the town's trader, not per shop. Upstairs, homes, toilets: closed.
- Shutters don't close at night.

## People at work in pre-made buildings

`CityRules.json` names the pieces somebody works at: `workAt` (on the side one uses) and `workBehind` (counters). `cityPresetPosts` (CityPresets.cpp) reads the building's
plan and gives each such piece on the ground floor one post; two pieces that share a spot share the person.
