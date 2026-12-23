# Oil, pipes, plastic and gas (sneed 2026-12-23)

Crude oil comes out of tar patches, runs through pipes with water to a refinery, and becomes plastic, chemfuel and gas. Nearly
everything modern needs plastic, so oil is mandatory.

## The rules

- **Field**: 3 small tar patches close together, away from water. The start tile and Thalassa have one each, other tiles one in
  seven or so (`OilRules.field.otherTileChance`). A field never runs dry.
- **Pump jack** (3 x 7, its front over a patch): 10 crude a day, so 30 a field. With no pipe it fills drums at its foot, for a
  caravan to bring home.
- **Refinery** (9 x 7): up to 120 crude a day = 12 jacks = 4 fields, and 1.5 water for each crude. One crude gives 2 chemfuel,
  1 plastic and 1 gas. Gas with nowhere to go burns off at its flare.
- **Gas power plant** (4 x 7) burns the gas for electricity. No liquefying step (sneed: "just gas").
- **Depot**: crude tank, chemfuel tanks (large, small), gas sphere, drums on the ground, and a fuel pump that fills vehicles.
- **Vehicles burn chemfuel**. It is also in every explosive.
- **Tanks, drums and pipes explode**, the fuller the worse; spilt oil and fuel lie on the ground and burn.
- **Research**: Pumping (pipes, valves, water pump; early), Oil refining (jacks, refinery, tanks), Gas power.
- **Plastic** is added by one rule (`Rules/PlasticRules.json`) to industrial and later buildings and recipes when the data loads.
  Whatever leads up to the first refinery needs none. Towns keep a stock and buy more.

## Pipes

One strong steel kit for everything: water, crude, gas, chemfuel. A joined line carries one at a time; change the source and it
carries the new one at once. Nothing is simulated inside a pipe: a line is a net with a flow, as in a factory game.

- On the ground (walked over), **underground** (dives and comes up at most 12 m on: under walls, rock, roads, water, other pipes)
  or **raised** on steel supports 4 m up (at most 6 m apart, not under a roof). Raised and ground pipes join by themselves.
- **Valves**: one at each end of every run drawn, more by choosing a valve and clicking a pipe (a pawn builds it in). A valve is on
  automatic, open or shut. Open with nothing beyond it, it pours out there: a pump fills a pool, a moat or a room.
- **Broken**: it spews what it carries, the nearest valves shut by themselves (an option on each valve, on by default) and open
  again once it is mended. A spark sets oil, chemfuel and gas alight. Water goes into the flood, oil and fuel onto the ground.
- Machines join at their ports (`oil.ports`: cell and side, as placed facing north).
- A pipe on the map's edge is noted (`OilNet::atEdge`), ready for lines to other tiles when the world is joined.

## Code

- Sim: `Oil.h`, `Oil.cpp` (nets, machines, leaks, blasts), `SimOil.cpp` (wiring), numbers in `Rules/OilRules.json` and each def's
  `oil` field in `Things/Oil.json`. Runs once a second. Tests: `Tests/OilTests.cpp`.
- `BuildPlanner::pipeRun` turns a drag into pipes, valves, supports or a pair of dives.
- Unreal: `UOilSubsystem` draws built pipes from what joins them, valve wheels, tar pools (the sim's outline, `tarEdge`), jets of
  oil, water and gas, vapour, and hands flames to `UFireSubsystem`. `UBuildingSubsystem` draws machines, plans and frames
  (`visual.builtBy`), and moves the pump jacks at the speed they work (`visual.moving` with `"when": "flow"`).
- `visual.turnEastWest`: a model's front is where the sim's facing says, east and west too. Every machine with ports needs it.
- Smoke test `oil`: a whole works, a broken pipe, a fire. The same layout is `tools/oil/works.py` and the last oil unit test.

## Models

Made by Claude in Blender, on the robotics kit's tools (`tools/robotics/rflib.py`), surfaces from CC0 scans.

    python3 -I tools/oil/make_textures.py <sources> <tex>       own surfaces: tar, crust, pipe, tank paint, scorched steel, oxide red
    python3 -I tools/oil/look.py <tex> <sources> sheet ...      one piece from any side
    python3 -I tools/oil/works.py <tex> <sources> <out> ...     the whole works; the pipes laid by the game's own rules
    python3 -I tools/oil/export_oil.py <tex> <Rim3D_Codex>      GLBs, OI_Textures, facts, the pump jack's stroke
    python3 tools/oil/wire.py <Rim3D_Codex>                     visuals in Things/Oil.json, entries in assets/codex_art.json

A pipe's middle is 0.30 m over the ground, 4.30 m on a support; pieces are 1 m, made along x, and meet at the cell's edge.

## Known limits

- A valve is set at once, like the game's other switches: no pawn walks to it.
- Pipes lean with the ground; machines need it level, so a port can sit a few centimetres off beside a steep slope.
- Offshore pirate rig: later, a quest (sneed).
