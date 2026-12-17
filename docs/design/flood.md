# Flood: moving water

sneed (2026-12-14): "fully sort out water": rivers and lakes as they are, plus any flooding: a river bank broken, a dug
tunnel or cave, a pool or tank that bursts. Later: flash floods and burst pipes (incidents), which plug into the
water sources below. Water spreads, pools in low spots and drains; walls, doors and pumps hold it back or move it;
pawns wade or swim, slowed by depth; light things float away.

Code: `ColonySim/Flood.h`, `Private/Flood.cpp`; the map's hooks in `Map.cpp` (`Map::setFlood`, `noteFlood`,
`waterDepthAt`); `Water.cpp` (currents); `Movement.cpp`/`MovementSystem.cpp` (upper storeys); the "flood" save section;
data `data/defs/Rules/FloodRules.json`, `data/defs/Things/Water.json`, `water.barrierM` on Sandbags. Tests
`Tests/FloodTests.cpp`. Unreal: `SimWaterSubsystem` (flood chunks, ripple mask, fall rings), smoke test `flood`
(`SmokeTestFlood.cpp`). Everything here is ours: RimWorld has no flowing water.

## The model

**Two kinds of water.** Rivers and lakes stay the map's fixed water (water.md: one water table, river currents from the
seed). Everything else is the flood layer: a depth of water in each 1 m cell of each storey.

**Flow: virtual pipes.** The shallow-water model games use for floods (O'Brien and Hodgins; Mei et al.): each cell keeps
an outflow along each of its four edges. Every step the outflow grows by gravity times the difference of the two water
surfaces, loses `friction` (3%), is capped at a dam-break surge over that edge (`2 h sqrt(g h)` for water `h` deep over
the higher of the two floors), and all four together never take more than the cell holds. Then each cell's depth moves
by what flows in and out. It runs in real time: a step is a thirtieth of a real second (as water.md's currents), so a
metre-deep surge moves at about 3 m/s, as in life, and the model is stable far past any depth a map has.

**Sources and sinks.**
- A **river or lake cell** (Water or ShallowWater with a surface) keeps its surface whatever flows in or out. Nothing
  flows while the land round it stands above the table (map generation sees to that); dig a bank or a trench below it and
  the river runs in until the land is full to its level.
- **Off the map's edge** water runs away (counted as lost).
- **Soaking**: soil takes 10 mm a game hour, sand 30, rough stone 3; water under the open sky dries 5 mm a game day; floors,
  rock, marsh and mud take none. Applied every 60 steps. Water thinner than 1 mm is gone.
- **Water sources** (`Flood::addSource(cell, litresPerStep, steps)`, saved): water that keeps coming. Nothing makes them
  yet; flash floods and burst pipes will. `pour(cell, litres)` adds water at once.
- A **sump pump** (powered, 150 W) takes 5 litres a game second from its cell and the eight round it, deepest first.

**What holds water.**
- **Walls**, rock, and every building that blocks movement: no water passes.
- A **closed door** passes 2% of an open edge (its gaps); an open door lets it all through.
- **Sandbags** (`water.barrierM` 0.55): the cell's floor counts 0.55 m higher, so they hold water that high and the rest
  runs over the top.
- A **water-holding building** (`water.holdsM`, `water.fillM`, `water.open`): its footprint holds water inside and its
  sides keep it in while it stands. It comes full when built (a ThingSpawned this step). Destroyed, broken or taken
  down, the sides are gone and the water floods out. Defs: **water tank** (2 x 2 steel, 9.6 m3, closed: its water isn't
  drawn and nobody stands in it), **cistern** (3 x 3 stone, open, 14.4 m3), **pool** (4 x 6 above-ground, steel walls,
  1.4 m of water, 33.6 m3: chest deep on a man, colonists climb in over the side).

**Storeys.** Each storey of the map has its own water. A cell of an upper storey with no floor (Air) holds none: water
that runs into it falls to the storey below at once (a `Fall`, which Unreal shows as rings on the water it lands in).
So water on a floor runs off its edges and down stairwells. **Levels below the ground plug in the same way**: when the
map has them, a ground cell over an open cave is Air to the ground storey and the water falls into the cave. The flood
knows nothing of what a level is beyond `Map::terrain` and `Map::heightAt`.

**Bodies.** `Map::waterDepthAt` counts flood water (the higher of the fixed and the moving water, on any storey), so
everything water.md does by depth works in a flood: wading bands and their speeds, swimming, fire put out, the drawn
floating body. The current of a flood (its flow through the cell over its depth) carries waders and swimmers like a
river's (`waterContactAt`, on any storey). A closed tank's water counts for nobody.

**Floating things.** Items whose def says `water.floats`, or by default burnable (flammability 0.5 or more), 5 kg or
lighter, not metal or stone (wood, cloth, food, plants, medicine), float in water 15 cm deep or more and move one cell
along the current about as fast as it flows (0.15 m/s or more). Carried into a river's deep water or off the map, they
are lost (destroyed). Steel, stone and weapons stay put.

**Cost.** Only 16 m chunks with moving water cost anything. A chunk whose cells all changed less than 0.3 mm in a step
for 60 steps (2 real seconds) sleeps: its water stays, still, and costs nothing until a change near it (a wall knocked
out, ground dug, a door opened, water arriving) wakes it. A dry sleeping chunk is dropped. A burst tank wakes 4 to 9
chunks for some seconds; a river let into a 50 x 50 m field about 16. Measured (cloud, one core): a flood still spreading
over 13,000 cells (52 awake chunks) costs 0.6 ms a step, 18 ms a real second at 1x; a map with no moving water nothing.

**Save and replay.** Section `flood`: every chunk (awake, quiet count), every cell with water or outflow, the cells
changed since the last step, the sources. Saved and loaded mid-surge, the game carries on identically (test).

## River currents (RiverKit, sneed 2026-12-17)

The rivers' current used to be painted on by the map generator alone (along the course, fastest mid-channel) and ignored
anything built in the water. Now the Flood keeps a **river model** (`RiverModel`, `Flood::river()`), made with
**RiverKit** (`Source/ColonySim/Public/RiverKit/`, a self-contained library with its own README and MIT licence so it can
go into other games; ideas and numbers from Rehan's MIT "Sierra Water" river solver):

- **Currents.** Over the box round every cell with a generator current (plus 2 cells), the rivers' and lakes' fixed water
  cells are wet, walls, rock, solid buildings, tanks and sandbags are solid. The generator's current is corrected by the
  least conveyance-weighted change (Chezy h^1.5) that carries no water through banks or obstacles: water squeezes
  through a gap between piers faster, stands slack in front of and behind them, turns round islands, and none is lost.
  `Map::flowAt` returns this current (`Map::baseFlowAt` the generator's), so swimmers and waders are carried by it.
- **Deterministic and not saved.** Fixed 200 SOR sweeps, sqrt only, kept to the centimetre a second: a pure function of
  the map. It is remade (on the next question) when a water cell of the box, or a cell it blocked, changes; building on
  dry land leaves it alone. A loaded game makes the same one. Cost: about 200 sweeps over the river's water cells, only
  when the river changes.
- **Standing waves and churn** (`RiverModel::relief`, for drawing only): the bow pile-up in front of anything in the
  current (its stagnation head U^2/2g, at most 32 cm), the dip behind it (at most 21 cm), standing waves over fast
  shallow water (Sierra's min(.245, .18 Fr^2, .35 h)) and a churn value from the Froude number and wakes.

Unreal: the river surface's vertices rise and fall by the relief (`Water.Relief`, 1) and carry the churn in UV 2.y,
which `M_Water` turns into white water (`ChurnFoam`, 1.2). The ripple simulation's mask now holds the current (green and
blue), and the wave step carries the ripples downstream with it (`Water.RippleDrift`, 1). Piers, walls and rocks in a
current shed a vortex street (RiverKit `Shedding`, Strouhal 0.21): swirls leave alternate sides and press small moving
dips into the ripples (`Water.Swirls`, 1). Up to 24 pushes a frame (bodies and falls first). Smoke test `flood`, phase
`river_piers`: sandbags set in the river's shallows must remake the model; the shot shows the bow wave and swirls.

Not yet from RiverKit: floating things riding the surface with `HullRide` (items float in place in the sim; boats do not
exist yet), wind chop on probes, the CPU `Ripples` field (the GPU one does the drawing).

## Unreal

The flood's water is drawn by `USimWaterSubsystem` with the same `M_Water` material as rivers and lakes (Single Layer
Water: absorption and scattering by depth, refraction, Lumen reflections, flowing ripples, shore foam, foam in fast
water, the bodies' wave field): one procedural mesh per flood chunk, remade when the sim's chunk version changes (the
water moved 1 cm or a cell turned wet or dry), up to `Water.FloodChunksPerFrame` (6) a frame, nearest the camera first.
A vertex stands at the highest water surface of the cells round it and carries the current (UV 1) and true depth (UV
2). The surface runs one cell past the last wet cell into cells the water could reach and dives under the ground
there, so the ground cuts the shoreline; against a wall or a pool's side it stays level and the wall hides the edge.
Water in a closed tank is not drawn. The ripple mask takes in the ground's flood water (4 times a second at most), so
wading pawns leave wakes in a flood, and falling water pushes rings into it. `Water.Flood 0` hides flood water.

Smoke test `flood` (seed 42, 512 m rainforest, beside a river): a pool and a tank built, the tank burst, the flood
spreading, a trench dug from the river and filled, and the cost with `Water.Flood 0`.

## Not yet

- Niagara spray and droplets where water falls or a surge hits a wall; the sound of rushing water.
- A pool dug into the ground (the pool is above-ground; earthworks could dig a basin later).
- Rain filling low ground; a river rising after rain (the table is fixed).
- Water over the top of a wall (walls hold any depth); water that seeps through soil into a cave below.
- Drowning, pawns swept off their feet by a strong current, the pathfinder avoiding deep floods.
- Water damaging things (rot, short circuits) and putting out fires on the ground (it puts out burning bodies).
- Flash floods and burst pipes as incidents (they add sources).
