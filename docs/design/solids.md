# Solid things and knock-overs

sneed 2026-12-10: "all structures must have collision ... realistic on the shape of the object itself ... one time
universal system", "a 3d object that can get knocked over if you run into it ... press a button to put it upright or
reinstall it", "realism, no weird stuff moving", "for everyone so new objects adhere to it too ... stuff needs weight
too so be logical about it".

## One rule for every object

sneed 2026-12-15: "i never ever want to see clipping issues again ... universal rule, and make it auto fix". Every
building that stands in the world is solid in its real shape. Nothing is set per object by hand, and nothing can opt out
(`building.solid` is gone; `tools/check_defs.py` fails on it).

- **Where the shape comes from**, in order: the def's entry in `data/defs/Solids/Solids.json` (measured from the model by
  the `SolidShapes` commandlet, in metres in the def's frame), else its `visual.parts` (boxes, cylinders, cones as 12-sided
  prisms, kept inside its footprint), else a box of its footprint as tall as its `fillPercent` (all of it = 2 m), else
  nothing. A fence is its rails (`visual.link.thickness`), a plus through its cell.
- **No shape** (the sim's `solidShapeOf`): doors and gates (they open), a vac barrier over a wall gap, bridges, stairs and
  ladders (their own climbing), traps (walked onto), floor plans, anything `visual.drawnBy` another system (walls), and an
  `Impassable` thing with no measured model (its cells block already). An `Impassable` thing with a model has its measured
  shape too, so a model that reaches past its cells (a machine's arm, a pod's legs) is solid there.
- **Height decides the rest, from the measured shape**: a piece lower than 0.3 m is stepped over or walked on (a rug, a
  bedroll); one that starts above 1.9 m is walked under (a chandelier high enough, a hung painting's top); everything in
  between stops a body.
- **Walkers**: each piece becomes a plate (its plan outline, at most 24 corners, plus its bottom and top). A body counts as
  85% of its radius against plates (0.255 m: shoulders and hanging hands; 75% let hands into tables). Plates live in
  `Map::solids()` (`SolidLayer`), not in the cell passage: gas, heat, rooms and ceilings don't see furniture.
- **Paths**: a cell a body can't stand in anywhere is `Full` when everything filling it is low enough to vault (at most
  1.2 m) and `High` otherwise; a path pays 4 m extra through a `Full` cell (it is vaulted), 300 m through a `High` one (walked
  round unless there is no way at all), 0.4 m through one partly taken. A walker that doesn't vault (animals, mechs:
  `walkerVaults`, `Pathfinder::request`'s `vaults`) pays 300 m for a `Full` cell too. A walker heading for a building's cell
  (a bed, a chair) may touch that building; another building's shape reaching over its goal is kept off (it stops at the
  free spot nearest the middle) unless it leaves no room at all. A body already overlapping a plate may always walk out.
- **The player's body** (Unreal `AProtagonistPawn` and the sim's DirectMove) uses the same test (`solidsClearFrom`).
- **Unreal physics**: the same pieces become the model's collision (`FKConvexElem`s), so ragdolls, wrecks and thrown or
  dropped things land on furniture instead of through it.

### Crossing furniture

Nothing is walked through. A person whose path crosses something low (at most 1.2 m: sandbags, a table, a bed, a piano)
vaults it in stride (`ParkourSystem::startVault`, up to 2.6 m deep); one held at it (slower than 0.3 m/s with its next
waypoint across it) clambers over it (`startClamber`: measured on the shapes themselves, up to 4 m deep). The player running
into a bed or a chair bumps it (and knocks it over at a run) rather than leaping it. Animals and mechs go round. Only a
walker stuck for 10 s with no way at all (`MovementSystem`'s watchdog) still slips through, as before; the walk-into test
below proves no model in the game gets there.

The path planner only plans what can be done: a person's path goes into furniture only where open ground lies straight
past it (within 4 cells) and never turns inside it (a route into a table's cell and on to the bed beside it is a way round
or nothing); a diagonal step past furniture's corner, or a step between two cells beside furniture, must be clear for the
body. A clamber aims at the first waypoint past the furniture, and the waypoints it went over are done. A walker pushed off
its line by the others and held at furniture walks to a free spot of its cell or one beside it (one the way on is clear
from) before planning again; a body already touching a shape may only move out of it, sliding round corners.

### Walk-in models

A def with `walkOn` (the crash pod: its ramp and inside) is measured on a 5 cm grid over its footprint and a metre round it:
each square's floor is its highest surface low enough to step onto (0.35 m), and the square is in the way when anything of
the model (moving parts where their held clips leave them: the pod's hatch down as its ramp, its legs out) stands between a
step above that floor and 1.9 m above it. Those squares become boxes (`"source": "walk"`, `floor` holds the heights), so
people walk up the ramp and inside between the pod's real walls, at the height of its real floor (`walkLiftAt`).
`walkOn.cells` still opens the pod's cells; `walkOn.floor` is only used until the model is measured.

### Machines

Vehicles and aircraft (Things defs with an `aircraft` block) are measured too: the commandlet puts the model together as
`AircraftSubsystem` draws it (`assets/aircraft.json`: the body and every part at rest, or every mesh in its art folder,
turned by `noseYaw` and lifted by `groundLiftCm`) and stores it in the machine's own frame (metres forward, left, up). A
machine with no measured model uses its `aircraft.hitSpheres` as round pieces. Each step (`Sim::machineSolidsStep`) a
machine standing on the ground (parked, spooling, settling, a wreck, on its roof, or a vehicle stopped) has plates turned
as it stands (`AircraftSystem::bodyPoint`; one on its roof lies on the ground), under a key no thing can have
(`solidMachineKey`); they are made again only when it moves (3 cm, half a degree). On the move or in the air it has none:
walkers can't plan round a moving thing. Low ones (quad bike, motorcycle, the drone) are vaulted like furniture.

### Big bodies

Walkers keep each other's own body radius apart (`BodyMotionSystem::bodyRadius`: `race.bodyRadiusM`, or from weight;
never less than a man's), so a person walks a bastion's whole width round it. Against furniture a body counts its own
width up to 0.45 m (`kMoveSolidRadiusCap`), the widest that still fits every one-cell way between shapes the paths use.

### Kept current, by itself

- **Content, not names**: each Solids entry records the hash of the model it was measured from (FNV-1a 64 over the mesh's
  triangles, its moving parts as held, and its def's scale, offset and turn). A model replaced under the same name (the
  Neon piano) has a new hash, so its old shape is never used.
- **On sneed's PC**: the `solid-shapes` art step runs on every update where any model, prop animation or Things/Solids
  def changed (it lists `game/Content/Rim3D/Generated/Buildings`, `Art` and `PropAnims`). It hashes every model and measures
  again each one whose hash matches nothing on record: its collision, and its shape into `data/local/Solids/Solids.json`
  (not in Git), which the sim uses in place of Git's file while Git's file is unchanged (`.base` holds Git's file's stamp,
  `defsFileStamp`). So a new or changed model is solid in its real shape after the next update, without anyone measuring it.
- **In Git**: `check_defs.py` fails on an entry without a hash and on `building.solid`; a model with no Solids entry yet is
  only listed as a note (the game measures it by itself; an error there held every PR behind the one that added a model).
  To put its shape in Git: `-run=SolidShapes -Collision -Only=<DefName> -Out=<repo>/data/defs/Solids/Solids.json`, then
  commit the file. A PC test can run `-run=SolidShapes -Check` (exit 3 when
  any model's shape in Git is stale).
- **Proof**: `Tests/SolidsWalkIntoTests.cpp` sends four people across every model in the game, from all four sides, and
  fails if any body is ever inside a shape (outside a vault), any gets stuck and slips through, or any doesn't get across.
  It runs in CI on the shapes in Git, which the PC measures from the real models (the sim decides where bodies go; Unreal
  draws them there).

## Weight

`ToppleSystem::massKg`: the def's own `stats.mass` where it has one, else what it is made of: every `costList` material's
RimWorld mass times its count, plus `costStuffCount` of the stuff it was built from (`BuiltOf`; 0.5 kg a unit when the
stuff has no mass). This is RimWorld's own rule for a minified building's mass.

## Knocked over

- **Who can fall**: built, solid, at most 4 footprint cells, at most 500 kg, and not bolted down (Structure, Security
  and Ship categories, turrets, artillery, `building.anchored`, `building.minifiable: 0`).
- **What it takes**: tipping over an edge lifts the centre of mass from height h to sqrt(h^2 + d^2) (d its distance
  from that edge): m g (sqrt(h^2 + d^2) - h) joules. A push at height hp tips it only if hp x 0.5 (ground friction)
  reaches d; lower than that it would slide, and nothing slides, so it stays (a bed or a table never goes over).
  - Running into it: 15% of the body's own energy (1/2 m v^2, the body's `race.massKg`) at hip height (1 m). Below
    2.5 m/s (walking) nothing falls.
  - A blast: 40 J per point of the blast's damage, falling to half at its edge, acting at the middle of its height, away
    from the centre. A wall between them shields it.
- **How it falls**: about the footing's edge facing the push, until the first corner ahead of the edge meets the ground
  (else onto its side). A fall that would turn less than 30 degrees doesn't happen; nor does one whose resting shape
  would go through a wall, rock, a door, another building's shape or off the map. Unreal draws a 0.7 s fall, eased as a
  drop, then it lies still exactly where the sim has its shape (`ThingView::toppled*`, `colony::solidToppleTurn`).
- **While down**: it doesn't work (no power drawn, beds, chairs, tables and hoppers unused); it was switched on, it is
  switched back on when stood up. It keeps its footprint cells for building and placement.
- **Set upright (U)** on a knocked-over building (`ThingMarkCommand` `Upright`): a constructor (work type Construction,
  task `UprightBuildings`) walks beside it and stands it up where it was: 0.6 s of work per kg at construction speed 1,
  60 s to 30 min. **Move (M)** reinstalls it somewhere else, standing.
- Saved in the save's `topple` section.

All the numbers are in `data/defs/Rules/ToppleRules.json` (ours: RimWorld has no knock-overs).

## Not yet

- Paths for bodies wider than a cell: a machine over 0.45 m across (borer, breacher, juggernaut, bastion) is kept off
  furniture by 0.45 m only, so its outer part can still reach over a table edge it squeezes past.
- Knock-overs from flung bodies and heavy melee blows (the hooks are `ToppleSystem::push` and `bump`).
- Sliding: a push too low to tip something leaves it where it is.
