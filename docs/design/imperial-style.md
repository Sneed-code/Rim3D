# Imperial style (ship, janissaries, city robots)

One page so that everything the empire owns looks like one maker built it. Taken from sneed's ship picture (2026-12-22)
and measured from the finished kit in `tools/imperial/`. Names: `naming.md`.

**In one line:** heavy naval plate in worn off-white and dark steel, held together by gold that somebody polishes.

## Shapes
- Long, stacked, stepped. Big masses first, then ledges, then fittings. Nothing is a bare box.
- Corners are cut at about 45 degrees, never round. Round is kept for things that work: barrels, domes, tanks, nozzles.
- Armour is plates over a dark core. Plates differ in size, lie at slightly different heights and show the core in the gaps.
- Ribs repeat at even spacing (cathedral feel): 2 m in a corridor, 4 to 7 m on a hull.
- Pointed arches and tall narrow windows on important places only: tower and bridge.
- On armour: cut corners on every plate, a raised rim, a dark layer under it. Shoulders and chest carry the gold.

## Colours (colour of the clean sheet, 0 to 1; about how much of the surface)
| Slot | Colour | Share | Where |
|---|---|---|---|
| `IS_White` | .80 .78 .735 | 45 % | outer plates, warm off-white, never pure white |
| `IS_Grey` | .40 .405 .41 | 20 % | second plates, broken up at random |
| `IS_Dark` | .285 .285 .285 | 20 % | core, gun houses, lower hull |
| `IS_Gold` | .84 .72 .47 | under 8 % | edges, emblems, caps of ribs |
| `IS_Bronze` | .54 .43 .27 | 4 % | feet, rails, frames, older gold |
| `IS_Steel` | .43 .42 .405 | rest | barrels, pipes, anything that moves |
| `IS_Cloth` | .34 .035 .04 | accent | crimson cloth: stretched panels in rooms, tabards, sashes; second armour paint for some ranks |
| navy | about .05 .07 .14 | accent | under-suits and cloth beneath the armour only |

- Lamps are warm (1.0 .62 .25). Screens and engine throats are blue (.25 .75 1.0). No third light colour.
- Yellow and black stripes only where machines move (hangar floor, cranes). Never on the hull or on people.
- Indoors use less gold than you think: under warm lamps bronze already reads as gold.

- Crimson never goes on the ship's outside (sneed's ship picture has none). Cloth on people is always worn: folds, torn hem, gold edge, soot.
- Crimson and navy come from sneed's armour pictures (2026-12-22).

## No crowns, no kings (sneed, 2026-12-22)
This is a spacer empire, not a medieval monarchy. No crowns, king's chairs, sceptres, orbs, crosses, heraldic shields or fringed
flags, on anything. Rank shows in machines: better plate, more light, a mind link, more room. Take the shape from what a thing
does in space, then make it look expensive.

## Emblems, in order of rank
1. **Orbit star** (`ornaments.orbit_star`): a long four-pointed star standing in an open ring, with one small world on the ring.
   One per ship front, tower and command seat; on armour the chest, belt, shoulder or brow. Drawn flat, facing you, with the ring's
   outer radius as 1, x right, y up:
   - star tips: up 1.30, down -1.55, left and right 0.66; the four inner corners at (+-0.15, +-0.15). The middle is raised, so each
     arm has a ridge and two facets.
   - ring: from radius 0.84 to 1.00, open at the bottom for 64 degrees (32 each side of straight down); the ends are cut square.
   - world: a ball of radius 0.15 on the ring's middle line (0.92), 40 degrees above the right.
   - below 2 cm wide leave out the world. One gold; on cloth it is woven gold.
2. **Sun disc**, domed boss with 24 rays (`medallion`): second to the star, on hulls and big walls.
3. **Leaf scrolls** (`scroll_run`, `dress_corner`): outside only, growing out of the corners of gold frames. Not in rooms.
4. **Name board**, short raised strokes that only look like writing (`nameplate`): over doors, on gun houses, on a shoulder.
5. **Cloth panel**: crimson, straight and stretched tight between two metal rails, the star woven in. No fringe, no pointed foot.

## Wear
The empire is old and looks after itself. Streaks run down from every edge and bolt; rust sits low and in joints; white paint
is chipped to dark steel on corners; gold is bright where it sticks out and brown in the corners. No surface is one flat
colour, and no two neighbouring plates have the same tone.

## Sizes that must stay the same
Door 1.7 x 2.35 m. Corridor 3 m wide, 3.1 m high. Rail 1.05 m. Desk 1.1 m. Rivets every 25 to 40 cm on a hull, 3 to 5 cm
on armour.

## Reuse
Take the shapes from `tools/imperial/ornaments.py` and `islib.py`, the sheets from `make_sheets.py`, `make_detail.py`.
