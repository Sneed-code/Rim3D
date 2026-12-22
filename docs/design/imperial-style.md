# Imperial style (ship, janissaries, city robots)

One page so that everything the empire owns looks like one maker built it. Taken from sneed's ship picture (2026-12-22)
and measured from the finished kit in `tools/imperial/`. Names: `naming.md`.

**In one line:** heavy naval plate in worn off-white and dark steel, held together by gold that somebody polishes.

## Shapes
- Long, stacked, stepped. Big masses first, then ledges, then fittings. Nothing is a bare box.
- Corners are cut at about 45 degrees, never round. Round is kept for things that work: barrels, domes, tanks, nozzles.
- Armour is plates over a dark core. Plates differ in size, lie at slightly different heights and show the core in the gaps.
- Ribs repeat at even spacing (cathedral feel): 2 m in a corridor, 4 to 7 m on a hull.
- Pointed arches and tall narrow windows on important places only: tower, bridge, throne.
- On armour: cut corners on every plate, a raised rim, a dark layer under it. Shoulders and chest carry the gold.

## Colours (colour of the clean sheet, 0 to 1; about how much of the surface)
| Slot | Colour | Share | Where |
|---|---|---|---|
| `IS_White` | .80 .78 .735 | 45 % | outer plates, warm off-white, never pure white |
| `IS_Grey` | .40 .405 .41 | 20 % | second plates, broken up at random |
| `IS_Dark` | .285 .285 .285 | 20 % | core, gun houses, lower hull |
| `IS_Gold` | .84 .72 .47 | under 8 % | edges, crowns, emblems, caps of ribs |
| `IS_Bronze` | .54 .43 .27 | 4 % | feet, rails, frames, older gold |
| `IS_Steel` | .43 .42 .405 | rest | barrels, pipes, anything that moves |
| `IS_Cloth` | .34 .035 .04 | accent | crimson cloth: banners in rooms, tabards, sashes, crests; second armour paint for some ranks |
| navy | about .05 .07 .14 | accent | under-suits and cloth beneath the armour only |

- Lamps are warm (1.0 .62 .25). Screens and engine throats are blue (.25 .75 1.0). No third light colour.
- Yellow and black stripes only where machines move (hangar floor, cranes). Never on the hull or on people.
- Indoors use less gold than you think: under warm lamps bronze already reads as gold.

- Crimson never goes on the ship's outside (sneed's ship picture has none). Cloth is always worn: folds, torn foot, gold hem, soot.
- Crimson and navy come from sneed's armour pictures (2026-12-22).

## Emblems, in order of rank
1. **Crown** with a cross on top (`ornaments.crown`): one per ship front, tower and throne. Officers only on armour.
2. **Sun shield**, domed boss with 24 rays and a rope edge (`medallion`): any important wall, a soldier's chest or belt.
3. **Leaf scrolls** (`scroll_run`, `dress_corner`): grow out of the corners of gold frames, never float alone.
4. **Name board**, short raised strokes that only look like writing (`nameplate`): over doors, on gun houses, on a shoulder.

## Wear
The empire is old and looks after itself. Streaks run down from every edge and bolt; rust sits low and in joints; white paint
is chipped to dark steel on corners; gold is bright where it sticks out and brown in the corners. No surface is one flat
colour, and no two neighbouring plates have the same tone.

## Sizes that must stay the same
Door 1.7 x 2.35 m. Corridor 3 m wide, 3.1 m high. Rail 1.05 m. Desk 1.1 m. Rivets every 25 to 40 cm on a hull, 3 to 5 cm
on armour.

## Reuse
Take the shapes from `tools/imperial/ornaments.py` and `islib.py`, the sheets from `make_sheets.py`, `make_detail.py`.
