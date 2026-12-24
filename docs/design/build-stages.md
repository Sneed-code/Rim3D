# Build stages and builder spots (sneed 2026-12-22)

"i assume all these structures have building animations etc? and pawns move to spots to make it?" ... "yea like stages".
Rules by material and shape, so every building gets them, new ones too, without a line of its own data.

## What you see

| Stage | When | What stands there |
|---|---|---|
| Marked out | materials being brought, no work done | stakes and string round the plan, the delivered material stacked on open ground beside it (it grows with each delivery and shrinks as it is used) |
| Frame | the first 35% of the work (`kFrameShare`) | wood: studs and plates; steel: posts and rails; stone: formwork. A machine: its base first, then the frame |
| Half covered | up to the end | the finished model closes over the frame from the bottom up, piece by piece; a floor or roof is laid across, board by board. Tall parts get scaffolding and a ladder, machines a coil of cable, every site a toolbox |
| Finished | done | the building, with a few offcuts and dust that shrink away in 45 seconds |

Taking a building apart runs the same looks backwards.

## The rules (`ColonySim/BuildStages.h`, plain C++, tested)

- `lookOf(materials, work)` and `takenDownLook(taken)`: how much of the frame, cover and pile there is, in 16 steps, so a
  site is redrawn at most 16 times.
- `kindOf` (timber, steel or masonry, from what it is mostly made of: `Construction::mainMaterial`), `shapeOf` (wall, slab, block, low
  thing) and `isMachine` (has power or is worked at).
- `dress(subject, look)`: which site piece stands where, the same every time for the same building. `leftovers` for the end.
  Piles, scaffolding and ladders only go on sides with open ground (`freeSides`). A building with a frame of its own (a wall
  kit's studs, `visual.frameMesh`) gets no second one, unless that is only its skids or feet
  (under 45% of its height).
- `wallkit::laidSoFar`: a kit wall is laid studs first, then boards or blocks from the bottom up (steel sheets
  rise with the work), trims last.
- Everything here is looks only: nothing blocks a path, is saved or changes the game.

## Drawing

- **The building itself** (`UBuildingSubsystem`): its bare frame, then the finished model through *twins* of its materials
  (`<material>_Build`, `BuildLookShared.h`), which cut away what is not on yet. The number is the damage look's per-instance
  one (`WetnessShared::DamageDataIndex`): 2 to 3 lays across, 100000 and more is the height reached. Only sites use the twins, so
  finished buildings cost nothing more. The commandlet `-run=BuildLook` (art step `build-look`, after `wet-look`) makes them. A
  model without twins rises squashed, as it did before. Glass and other see-through parts just stand there.
- **Kit walls** (`UWallKitSubsystem`): laid piece by piece (`FKitWall::Grown`).
- **Round it** (`UBuildSiteSubsystem`): one instanced component for each kind of piece on a level, looked at four times a
  second, changed only where a site changed, not drawn beyond 90 m. `BuildSites.Enable 0` turns it off.
- **The pieces**: `tools/buildsite/` (27 models by script: `textures.py`, `kit.py`, `export.py`, `entries.py`). Picture of all stages:
  `stages_dump.cpp` (positions from the game's rules) and `scene.py`.

## Builder spots (`Construction::buildCell`, `builderPlace` in `JobSystem.cpp`)

- One builder at a small part, more at a big one: the root of its cells, 4 at most (`maxBuilders`). A 5 x 3 bench takes 3.
- Each has a cell of its own beside the part, spread round it. With each third of the work they walk on to another side.
- The last piece of a wall is built from outside the space it closes: a builder does not wall itself into a small pocket
  (`pocketCells`), if it can get out.
- Whoever finishes it ends the others' jobs; they look for new work.
- Steel is welded, wood and stone hammered, by the main material also when a building has no stuff of its own.

## Not yet

- Never seen in Unreal. A first PC run should build a wood wall, a steel wall, a roof and a machine, and take one apart.
- Builders stand on the ground beside a tall part, not up on the scaffolding.
