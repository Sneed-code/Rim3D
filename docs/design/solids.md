# Solid things and knock-overs

sneed 2026-12-10: "all structures must have collision ... realistic on the shape of the object itself ... one time
universal system", "a 3d object that can get knocked over if you run into it ... press a button to put it upright or
reinstall it", "realism, no weird stuff moving", "for everyone so new objects adhere to it too ... stuff needs weight
too so be logical about it".

## One rule for every object

Every building has a solid shape taken from its own model. Nothing is set per object by hand.

- **Where the shape comes from**, in order: the def's entry in `data/defs/Solids/Solids.json` (the model split into up
  to 16 tight convex pieces by the `SolidShapes` commandlet, in metres in the def's frame), else its `visual.parts`
  (boxes, cylinders, cones as 12-sided prisms, kept inside its footprint), else a box of its footprint as tall as its
  `fillPercent` (all of it = 2 m), else nothing.
- **No shape** (the sim's `solidShapeOf`): doors, `Impassable` works (walls, big machines: they block whole cells
  already), bridges, climbs, fences, traps, floor plans, anything `visual.drawnBy` another system, `building.solid: false`,
  or a Solids entry with `"source": "none"`.
- **Vault cover**: a low `PassThroughOnly` thing parkour vaults (sandbags, barricades, tables: fill in the vault range) has
  no shape for walkers while its real shape is at most 1.2 m tall; a body vaults it as before. Anything taller (a standing
  lamp, the ideogram's pillar) is solid, and parkour doesn't vault it.
- **Walkers**: each piece becomes a plate (its plan outline, at most 24 corners, plus its bottom and top). A plate stops a
  body when its top is above 0.3 m (a step) and its bottom below 1.9 m (headroom). A body counts as 75% of its radius
  against plates (clothes and limbs give a little). Plates live in `Map::solids()` (`SolidLayer`), not in the cell
  passage: gas, heat, rooms and ceilings don't see furniture.
- **Paths**: a cell a body can't stand in anywhere costs 12 m extra, a cell partly taken 0.4 m (cost, not a wall, so
  regions stay as they are). A walker heading for a building's cell (a bed, a chair, a bench) may touch that building, and
  a body already overlapping a plate may always walk out of it.
- **The player's body** (Unreal `AProtagonistPawn` and the sim's DirectMove) uses the same test (`solidsClearFrom`).
- **Unreal physics**: the same pieces become the model's collision (`FKConvexElem`s), so ragdolls, wrecks and thrown or
  dropped things land on furniture instead of through it. Only physics bodies, destructibles and vehicles hit it;
  picking traces, the camera and the bodies the sim moves don't.

### New objects

- The `solid-shapes` art step (`tools/art_steps.json`) runs on every PC update when any Things or Solids def changes. It
  gives collision to every building model not measured before (or reimported since; `game/Saved/SolidShapes/Measured.txt`).
- `tools/check_defs.py` fails when a building with its own model (`visual.mesh`) has no Solids entry, so CI tells a
  thread adding a model to measure it: `-run=SolidShapes -Only=<DefName> -Out=<repo>/data/defs/Solids/Solids.json`
  (merges into the file) on the PC, then commit the file. Until then the sim uses the parts or footprint box.

In the cloud, `python3 tools/solids_cloud.py PIECES_DIR` measures new building models from their GLB files, without Unreal, and adds
them to `Solids.json`. The PC's art step measures them again for Unreal's own collision.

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

- Knock-overs from flung bodies and heavy melee blows (the hooks are `ToppleSystem::push` and `bump`).
- Sliding: a push too low to tip something leaves it where it is.
