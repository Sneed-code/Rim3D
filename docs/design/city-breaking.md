# The big city breaks by rule

Every part of Thalassa can be broken: panes, walls, balconies, trees, lamps, floors, whole houses. No house and no model has a rule of its own. What a
piece is made of and how much it bears goes by its **kind**, and the kind goes by the beginning of its name, so a new look for the city breaks from the first day.

## Files

| | |
|---|---|
| `data/city/breaking.json` | numbers, what things are "made" of (bits, dust, pressure they bear, sound), and the kinds with the names that belong to them |
| `ColonySim/CityBreak.h` | `district::Breaking`: the rules. Takes a finished district and hits; gives what goes and comes, and what changes on the ground |
| `ColonySim/CityDamage.h` | the same on the city's own map: weapons, blocked cells, heaps, people hurt and warned, save, mending |
| `Rim3D/CityBreakView.*` | plays it on what `DistrictSubsystem` drew; bits and dust are for show only |
| `tools/citygen/district/break_kit.py` | the `BR_*` models: bits, rims, torn edges, rooms behind walls, floors, heaps |
| `tools/citygen/district/breaking_check.py` | fails when a piece of the city, or one named in the lists, has no kind (also a unit test in `tools/tests`) |
| `tools/citygen/district/break_film.py` | a clip without Unreal: `district --break hits.json` then this |

## The rules

- **Kinds** say what a hit does: `wall` (bays of a front: holes, then the whole bay), `part` (has hit points and goes), `topple` (trees, poles, lamps: fall away from
  the blow until they lie or lean on a house), `core` (the closed inside of a house, cut as needed), `whole` (a far house that is one model), `holes`
  (landmarks: take holes, stay up), `none` (ground, light, the highway and railway, which carry traffic the world counts on). A `none` needs a `why`.
- **Glass** breaks at one bullet and is no wall: the same shot goes on. A wall bay is glazed when one of its slots is a pane (`districts.json` "glass").
- **Walls**: under `wallHole` a hit only marks; above it a hole grows with the damage. Two holes that meet become one. Past `wallGone` the bay is out: a ragged
  hole from floor to ceiling with loose brick round it and pieces that hold on in its corners, the walls round it cracked (their wear goes to
  damaged), a heap of brick under it. Struck again, the corners go too.
- **Behind a hole is a room**: one of the city's real rooms where there is one, else a `BR_Room`, cut into the closed core. Its
  bulb still burns (`UDistrictSubsystem::Light`), or it would be a black hole by day. Only made where broken.
- **Floors**: a house is a stack of cells, a bay wide and a storey high. A cell goes when its frame is broken; what hangs over nothing further than
  `overhangStoreys` comes down, and a storey with less than `standShare` of its cells takes everything over it along. It groans for `creakSeconds` first.
- **Heaps** lie where it fell, inside (nobody climbs over them) and as a foot in the street (walked round). Whoever is under it is crushed as under any roof.
- **Staying up**: `numbers.standing` is a list of lot ids and building names that lose pieces and cells but never come down of themselves. For giant towers.
- **Nobody repairs it.** Broken things carry the day; when the player has been away long enough (`mendSmallDays`, `mendWallDays`, `mendHouseDays`) they stand again.

## How it joins the game

`CombatSystem::setCityHits` is the one door: shots and thrown things trace the pieces' real boxes in place of the blocked cells, `impact`, `damageStruck`
(melee, telekinesis) and `explode` pass their damage on with the same building factors as for a wall. Storms press on it (`CycloneSystem::structures`). **A new weapon or
spell needs nothing** as long as it uses one of these. One that wrecks buildings by itself calls `sim.cityDamage()`: `hit`, `blast` or `press`.

The spells that wreck buildings by themselves (crushing wave, shockwave and blast wave, singularity: `press`; meteor: `hit` on its way down, `blast` where it strikes) do so through the same door. Whoever spares buildings spares the city too.

People run from a house that is about to fall by the grenade rule (`CityDamage::dangers`). The save has the section `cityDamage`, a short list of marks by place, so
it outlives a change of the city's looks: a mark that fits nothing is dropped. `CityBroke` events carry the sounds.

**Cost**: nothing per frame or step for whole houses. The rules hold the pieces' places (a few MB); health exists only for what was hit.

## Drawing

A piece that goes is scaled to nothing in its instanced mesh. One with bites is drawn with the `_BR` twin of its material (made by `DistrictArt`: masked, seen from
both sides, bites as numbers of the instance), so whole pieces stay opaque and cheap. A smashed pane has light -1: dark room, shards in the frame. After a load, a mend or
a new graphics setting everything is set at once, without a show.

## Traps

- A piece's hit points and boxes come from `district_pieces.json`: a new `BR_` model must be exported (`export_kit.py`) or its box is a metre cube.
- One cell is under 2 % of a big house's core: never skip small shares of a piece that is cut, or slabs hang in the air (the test looks for it).
- Hits deep inside (an open room) go to the frame, not to the wall on the other side.
