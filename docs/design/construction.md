# Construction

Code: `ColonySim/Construction.h`, `Private/Construction.cpp`, the three scanners at the end of
`Private/WorkGivers.cpp`, the construction steps in `Private/JobSystem.cpp`. Defs:
`data/defs/Things/Buildings.json`, `ConstructionRules` in `data/defs/Rules/Rules.json`. Tests:
`Tests/ConstructionTests.cpp`, the replay `Tests/replays/colony-build.json`. Task C4.

Building works as in RimWorld: the player plans a **blueprint**, colonists carry the materials to it
(it becomes a **frame** with the first delivery), and once every material is there a colonist works
on the frame until the **building** stands. A building can be marked and taken down again.

## The player's commands

| Command | Does | Fails when |
| --- | --- | --- |
| `PlaceBlueprintCommand{def, stuff, cell, rot}` | a blueprint of a Things building made of `stuff` ("" for a building that takes none), its footprint starting at `cell` and facing `rot` | unknown def or stuff; `def` isn't something that can be built; the stuff doesn't fit (the wall wants steel, wood or stone; the stove wants none); a cell is off the map, water or rock, under a building or under another plan |
| `CancelBuildCommand{thing}` | a blueprint or frame goes away and **everything delivered is put back** on the ground; a building marked for deconstruction is unmarked | `thing` is none of those |
| `DeconstructCommand{thing}` | marks a finished building to be taken down | not a building; marked already |

A plan is a thing: an entity with `Thing` (its `def` is the building it will become, category
`Building`), a `Position` (the middle of its footprint) and a `ConstructionSite`. It is **not on the
map's building layer**: no `Footprint`, so it blocks nothing, regions and cover don't see it, and
`Map::buildingAt` is empty. `Construction::siteAt(cell)` finds the plan on a cell. Placing a plan
never needs pawns or materials to exist; it simply waits. The snapshot shows plans as ordinary
buildings with `stage` `Blueprint` or `Frame`, `buildProgress` (0 to 1), `materialsHave` of
`materialsNeeded` and `stuff`; a finished building has `stage` `Built` and `markedForDeconstruct`.

## What a building costs

Defs use RimWorld's fields:

- `costs`: `{"Steel": 80}`, a fixed list (the stove).
- `stuffCategories` and `costStuffCount`: the building is made of one *stuff* from a category, and
  needs that many of it (wall 5, door 25, bed 45). An item is a stuff if its `stuffProps.categories`
  names one of the building's categories (steel `Metallic`, wood `Woody`; stone arrives with C3).
- `stats.workToBuild` in game seconds at speed 1 (RimWorld's ticks x 1.44), times the stuff's
  `stuffProps.statFactors.workToBuild` (wood 0.7). `stats.maxHitPoints` times the stuff's
  `maxHitPoints` factor (a wood wall has 300 x 0.65 = 195).
- `size` `[x, z]`, `passability` (`Impassable` walls block, `Standable` things like beds and stools
  can be walked onto and store items), `fillPercent` (cover), `thingClass` `Building_Door`.
- `building`: `bed` / `sleepingSlots`, `isTable`, `isSittable`, which C6 (needs and schedules) reads;
  `stats.bedRestEffectiveness`, `stats.comfort`.

| Building | Size | Cost | Work (ticks) | Hit points |
| --- | --- | --- | --- | --- |
| `Wall` | 1x1 | 5 stuff | 135 | 300 |
| `Door` | 1x1 | 25 stuff | 850 | 160 |
| `Bed` | 1x2 | 45 stuff | 800 | 140 |
| `Stool` | 1x1 | 25 stuff | 450 | 75 |
| `Table1x2`, `Table2x2`, `Table2x4` | 1x2, 2x2, 2x4 | 28, 50, 95 stuff | 750, 1,500, 3,000 | 75, 100, 150 |
| `FueledStove` | 3x1 | 80 steel | 2,000 | 180 |

(From the RimWorld wiki; the numbers in the data are in game seconds. Fill percent of the door,
tables and stove is recalled, listed under `unverified`. The dining chair's wiki page gave
implausible numbers, so the stool stands in for it. Sandbags are not written yet.)

Stairs, a ladder and the **upper floor** (M2) are built the same way; an upper floor's frame lays a
floor instead of becoming a building, and a plan over open air is also worked from the level below.
Their numbers and rules are in [levels.md](levels.md). Delivering, building and taking down look
across levels for their target.

## The jobs

All three go to the **Construction** work type, whose tasks name the scanners
(`ConstructFinishFrames`, `ConstructDeliverResources`, `Deconstruct`). Pawns that can't do
`Constructing` work (a backstory) can't do any of this. Within a priority the nearest target wins,
whichever work type it belongs to, as for every job (jobs.md).

**Where a pawn stands.** Pawns work from a cell **beside** the footprint, sharing a side, never on it
and never on a cell that another plan covers (`Construction::workCell`). The scanner finds the one
nearest the pawn that it can reach, and the job system uses it for the reachability check
(`WorkCandidate::reach`). A plan walled in so that no side cell can be reached is left alone.

**`DeliverResources`** (steps: walk to the item, pick up, walk to the standing cell, deliver). The
scanner offers every blueprint and frame that still needs something; the job takes the first
missing material for which there is a **free, reachable stack** (the nearest, not held by another
pawn), and carries `min(missing, carrying capacity 75, stack)` of it. The pawn **holds the site for
delivery** while it goes, so two pawns never bring materials to one plan at once, and the stack by
the usual item reservation. At the end `Construction::deliver` adds to the site; the first
delivery turns a blueprint into a frame and sends `FrameStarted`. What the site didn't need stays in
the pawn's hands and is put down when the job ends. A stove (80 steel, capacity 75) takes two trips.

**`BuildFrame`** (walk to the standing cell, work). Only for a frame with all its materials. One
builder at a small frame, up to four round a big one, each with its own place ([build-stages.md](build-stages.md)). Each game second adds
`construction speed x buildWorkPerSecond (1.7)` to the frame's `workDone`; at `workTotal` the frame
is replaced by the building (`Construction::complete`) with full hit points, and the pawn's
`PawnAction::Build` was sent when it began. `workDone` stays with the frame, so another pawn carries
on where one stopped.

**`Deconstruct`** (walk, work) takes `clamp(workToBuild, 28.8, 4320)` seconds of work at speed x 1
(`deconstructWorkPerSecond`), kept in the job (`progress`; an interrupted job starts over). Then
`Construction::deconstruct` gives back **half** the costs, each rounded at random (5 steel give 2 or
3; it uses the sim's random stream), lying on the nearest free ground, and the building is gone.
A building made through `SpawnThingCommand` has no stuff (`BuiltOf`), so only the fixed part of
its costs comes back.

A job fails (and the pawn remembers the plan for 10 minutes, like any failed target) when its target
is gone, cancelled or unmarked, the material is taken, the pawn is moved off its standing cell, or
the building can no longer stand where it is (then the delivered materials are put back).

## Construction speed

`construction speed = skillSpeedBase 0.3 + skillSpeedPerLevel 0.0875 x Construction level`
(1.0 at level 8, 2.05 at 20), times the pawn's **Manipulation** capacity (a hurt hand builds
slower). A pawn with no skills (a test pawn) counts as level 8 (`defaultSkillLevel`, ours). All of
these are in `ConstructionRules`. A level 8 colonist builds a steel wall in 194.4 / 1.7 = 114 game
seconds, 1.9 game minutes, a bit under 4 real seconds at 1x.

## When a building appears

`Construction::complete` first moves out of the footprint what shouldn't be inside: **pawns** standing
in the cells of a building that blocks movement are put on the nearest free ground (their path is
cleared and `Mover::gaveUp` is set if they were walking, so the job asks for a new path from there),
and **items** lying under a building that isn't standable are moved, as the same stack (same entity, so
a pawn on its way to it, or a job holding it, still has it), to the nearest empty cell outside; with no
empty cell near they are made again by `dropNear`. A pawn walking to a stack that moved walks to where
it is now (the pick-up step repeats the walk, up to the job's repath limit). Then the frame is destroyed and the building spawned, which tells the
map layer, the regions (one rebuild for the touched blocks) and the cover. If the cells are no longer
free (a building appeared there by command) the materials are given back and the job fails.

**Plants** under the footprint are removed from the plant layer when the building appears
(`sim.plants().remove`, [plants.md](plants.md)). A blueprint or a frame leaves them alone, and
trees don't stop a plan yet (they don't block pawns either until C3).

## Doors over walls

sneed, 2026-11-25: "make it so doors can replace walls (either in blueprint phase or when walls are built)". As in
RimWorld, a def with `building.canPlaceOverWall` (the door, and the autodoor through it) may be planned over a def with
`building.isPlaceOverableWall` (the wall), both RimWorld's fields (`Construction::canReplace`):

- **Over a wall's blueprint or frame**: the wall's plan is cancelled when the door's is placed (`Construction::cancel`,
  so whatever was delivered to the frame is put back on the ground), and the door's plan takes its cell.
- **Over a finished wall**: the wall stays standing and the door's blueprint shares its cell (the only time a site and a
  building do; `Construction::replacing(site)`, `replacedBy(building)`). Like RimWorld's blocking thing
  (`GenConstruct.HandleBlockingThingJob`), nothing is brought to the door while the wall stands: the Deconstruct work
  giver lists the wall (no deconstruct mark needed), a builder takes it down with the usual deconstruct refund (half,
  rounded at random), and then the door's materials come and it is built. Cancelling the door's plan leaves the wall.
  No earthworks are planned (a wall's ground is level already).
- Furniture, another plan of anything else, or a wall over a door's plan are still refused.

Nothing new is saved: a site over a building is a site like any other. Unreal draws the door's ghost over the wall a
little larger than it and turned along it (`BuildingSubsystem`, `BldOverBuilding`; the build tool's hover ghost likewise,
`OrdersSubsystem::UpdatePreview`), so the plan shows until the door is done. Tests: `ConstructionTests.cpp` "Doors over walls".

## Building into a wall

sneed, 2026-12-04 (with a RimWorld screenshot of a wall's gizmos): clicking a wall shows what can be built into it, the
same for fences and other structures. `Construction::canReplace` now also lets the **cooler and vent** be planned over a
wall (RimWorld gives both `canPlaceOverWall`; they replace the wall as a door does, above) and, ours, a **fence gate** over
a stretch of fence (`building.gate` over `building.fence`, not over another gate). A gate turns to run along the fence it
stands in (`doorFacing`, fences count as its "walls"). In Unreal the selected building gets a row of big tiles bottom left
(`BuildIntoBar`): **Build copy** (same building, same stuff), every Build-menu def that `canReplace` it, and **Window**
for a wall that takes one. Picking such a building closes any open bar window (Build menu, Work...); a tile puts that
building in hand, made of the clicked one's stuff where it can be. Research-locked tiles show greyed with the reason.
Tests: `ConstructionTests.cpp` "Building into walls".

## Doors face their wall

sneed, 2026-11-30: "when you build doors it should auto and forcibly face the correct way to the walls orientation". A door
(`thingClass` Building_Door) is turned to its wall whatever the player picked (`Construction::doorFacing`, used by
`placeBlueprint` and again when the door is finished): walls (or rock, a wall's plan, another door) only north and south of it
turn it east; only east and west, north. With walls on three or four sides, or none, the player's turn stands. The build tool's
hover ghost turns the same way. Tests: `WorkToolsTests.cpp` "doors face their wall".

## Floors

Floors (`data/defs/Terrain/Floors.json`: wood floor, stone tiles, flagstone...) are laid by colonists
as in RimWorld. `PlaceBlueprintCommand` with a **Terrain floor** defName (and a stuff for floors with
`stuffCategories`, such as stone tiles of granite blocks) makes a **floor plan** on that one cell
(`Construction::placeFloorPlan`; Unreal sends one per cell of a dragged area). It is a site like any
other, its Thing def is `FloorPlan` (Things), and `ConstructionSite::floor` names the floor it lays.
It costs the floor's `costs` and `costStuffCount`, its work is the floor's `workToBuild` (times the
stuff's work factor), and it needs the floor's research (`researchPrerequisite`). It can't go where
that floor in that stuff already lies or is planned; it levels its cell at once, as a floor lies flat
([levelling.md](levelling.md)), unless a building stands or is planned there.

**Under and over buildings (sneed 2026-12-07).** A floor plan may go under a wall, door or furniture, built
or planned: floor plans have their own cell index (`Construction::floorSiteAt`), so a floor plan and a
building's plan share a cell (`buildingSiteAt`; `siteAt` gives the building's first). A builder lays a floor
under a standing wall from the cell beside it. Buildings of every kind go on laid floors and on floor plans.
**Replacing**: another floor or another stuff over a floor *plan* replaces the plan at once (what was brought
is put down); over a *laid* floor the plan waits (`waitingForFloorRemoval`) while the RemoveFloor mark Sim
puts on the cell has the old floor taken up, then it is laid. Structure works the same way: a wall, door or
fence planned over the same building in another stuff (`replacesStuff`) replaces its plan, or stands over the
built one until a builder takes it down (as a door over a wall). Furniture is never replaced by stuff.

**Floors keep their stuff** (`Floors::stuffAt`, `FloorView::stuff`, save section `roomstats` 3 adds `stuff`), and
Unreal draws every laid floor as a thin tile in its floor's surface (`visual.floorSurface`, the `floor_*`
surfaces of `assets/stuff_textures.json`), tinted by the stuff where `visual.tintByStuff` (stone tiles take the
stone's colour, carpet the fabric's). Before this floors were not drawn at all, only roads.

The same Construction jobs deliver to it and build it. A floor plan blocks nothing, and a builder may
**stand on it** (its own cell, or any floor plan's cell next to another plan), since a big floor's
middle cells have no free side. When the work is done the plan goes and the floor is laid
(`Floors::set`); if it can't be any more the materials drop. The snapshot's `ThingView::floor` names
the floor a plan lays. `PlaceFloorCommand` still lays floors at once, as a dev command. Save section
`construction` 2 adds the plan's `floor` by `defName`.

## Repair (sneed 2026-12-03)

A damaged built building (hit points under max, over 0) is repaired by a constructor: the `Repair` task of the
Construction work type (RimWorld's WorkGiver_Repair), nearest first, worked from a cell beside it, one colonist per
building, no materials. The job (`RepairBuilding`: walk beside, then `RepairWork`) follows RimWorld's JobDriver_Repair:
80 ticks of warm-up, then a hit point every 20 ticks, the countdown going down by ConstructionSpeed x 1.7 a tick (a
tick is 1.44 game seconds). Repair is on for every building until R on the selected building switches it off
(`SetRepairCommand`, the `NoRepair` part, saved in section `workHere`); a building marked to come down or on fire is
not repaired. Unlike RimWorld it is not limited to the home area.

## Moving (sneed 2026-12-03)

RimWorld's reinstall, simplified. M on one selected built building that can be moved (anything with a build menu
category except Structure, Floors, Ship and Earthworks, and not a door or wall; a def can say `building.minifiable`
false) carries its ghost on the cursor like a plan; R turns it and a click picks the new place
(`MoveBuildingCommand`, the `MovePlan` part, saved in section `workHere`). The new cells must be free ground with no
other building or plan (its own cells count as free). The `MoveBuildings` task of Construction sends a constructor
beside it to take it up: 200 RimWorld ticks of construction work (RimWorld's default `uninstallWork`), then it walks
to a cell beside the new place and puts it down there, the same thing with its hit points, stuff and contents. Ours:
the building stays standing in its old place while the constructor walks over (no minified item yet). M again calls it
off.

## Doors take the wall's material

A door planned on a wall or wall plan (or right beside one) is made of the wall's material when that material can make
doors (`Construction::doorWallStuff`), so a granite wall gets a granite door.

## Work spots (sneed 2026-12-07)

RimWorld's interaction cell: a def with `interactionCell: true` (research benches, stoves, smithies, tailoring, machining
and fabrication benches, the butcher table, the crafting spot, drug lab, brewery-free refinery, smelter, stonecutter,
crematorium, deep drill, ground scanner) is worked from **one cell, centred on its front**: the side it faces (north of
the footprint facing North, east facing East and so on; for an even side, the cell left of the middle as you face the
bench, so a turn turns it). `Construction::workSpotOf`, `useCell` (DoBills, Research and DeepWork stand there; an old
save's bench with its spot walled in falls back to the nearest free side), `whyNotWorkSpot` (in `whyNotBlueprint`): a
bench can't be planned with its spot off the map, unwalkable or under a planned wall or bench, and nothing that blocks
standing (`passability` Impassable or PassThroughOnly, not doors) can be planned on another's spot, built or planned.
Chairs and floors may go there. Unreal draws the spot (an inset yellow square with a tick toward the bench) on the build
ghost and on a selected bench. Tests `WorkSpotTests.cpp`.

## Tall walls (sneed 2026-12-13)

"Make it so you can make walls up to 3 levels high... it starts from the bottom then keeps going up... a pawn can access a
wall from above or below... walls can always be built as long as there's one adjacent."

- **Placing.** With a wall in hand, keys **1, 2, 3** (or the Storeys buttons beside "Add ceiling") set how many storeys
  the drag plans, 3 m each; the speed keys are not changed while a wall is in hand. Each storey over the first is an
  ordinary wall plan one level up, on open air right over the wall (`Construction::stackedWall`): it may go over a wall
  that is built or only planned, never over nothing, and no higher than the third storey (`kWallStoreys`).
- **Bottom up.** A storey waits (`waitingForSupport`: no materials, no work) until the storey under it is finished.
- **When the lowest part goes.** Storeys over a wall that is destroyed or taken down come down with it
  (`Rooms::unsupportedStructures`, one storey after another). A door put in the lowest storey holds up the rest.
- **Where the builder stands.** A storey is built from on top of a finished storey one level down: one **beside** it
  (4-way, with nothing built on its top) first, else the one **under** it. The builder walks to the foot of that wall
  column (`wallTopWorkCell`) and, while it works, is drawn standing up on that wall's top (`wallTopPerch`; the snapshot
  sets `perched`, `level` and `z`). So the second storey of a room is built from the first storey's tops and the third
  from the second's, and a lone pillar from its own top: a wall can always be finished.
- Upper storeys hold roofs and ceilings like any wall. `buildingFitsCell` lets a wall stand on air over a blocking
  building. Tests: `TallWallTests.cpp`.

## Saves and hashes

Save format 10. A plan is a thing with an optional `site` (stage, stuff, origin, rotation, size,
materials with `needed` and `have` by item `defName`, `workTotal`, `workDone`); a building made of
something has `builtOf`; a marked building has `marked`; a job has its `site` and `progress`. The cell
index (`siteAt`) is rebuilt on loading and the delivery reservations follow from the jobs like the
others. All of it is in `Sim::stateHash`. Saves of formats 6 and 7 still load.

## Not yet

- Failed construction. RimWorld lets low skill ruin a build (`ConstructSuccessChance`); we have no
  failures, and builders gain Construction XP as they work ([skills.md](skills.md)).
- Repair, replacing a building with a better stuff, minifying and moving furniture. Roofs and rooms are not
  built: they follow from the walls ([rooms.md](rooms.md)).
- Floors on upper levels, and the architect's floor tool in Unreal. (Removing a floor and the shared placement rules are in [build-menu.md](build-menu.md).) Walls over water, terrain affordances; blueprint rules like "doors only between walls".
- Materials come from any free stack on the map, as RimWorld's do; forbidden items, "build from
  stockpile only" and small-volume stuffs (x10 counts) are not here.
- Frames and blueprints have no hit points and can't burn or be shot.
- A cancelled plan with a pawn mid-delivery makes that job fail once (the pawn puts the material
  down); nothing is lost.

## Unowned buildings (sneed 2026-12-05)

Buildings that aren't the colony's carry `Unowned` (saved in the "owners" section): the scenario's crash wreckage (ship
chunks), the map's ruined walls and a siege camp's works. Like RimWorld's buildings of no faction or another's, nobody
repairs them, `SetRepairCommand` refuses them and the selected-building panel offers no Repair; they can still be taken
down. Snapshot `unowned`.
