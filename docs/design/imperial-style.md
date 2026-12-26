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
| `IS_Cloth` | .38 .026 .033 | accent | crimson cloth: stretched panels in rooms, tabards, sashes; second armour paint for some ranks |
| navy | about .05 .07 .14 | accent | under-suits and cloth beneath the armour only |

- Lamps are warm (1.0 .62 .25). Screens and engine throats are blue (.25 .75 1.0). No third light colour.
- Yellow and black stripes only where machines move (hangar floor, cranes). Never on the hull or on people.
- Indoors use less gold than you think: under warm lamps bronze already reads as gold.

- Crimson never goes on the ship's outside (sneed's ship picture has none). Cloth is clean by default (see Close up); a worn-out suit shows its dirt.
- Crimson and navy come from sneed's armour pictures (2026-12-22).

## No crowns, no kings (sneed, 2026-12-22)
This is a spacer empire, not a medieval monarchy. No crowns, king's chairs, sceptres, orbs, crosses, heraldic shields or fringed
flags, on anything. Rank shows in machines: better plate, more light, a mind link, more room. Take the shape from what a thing
does in space, then make it look expensive.

## Emblems, in order of rank
1. **Orbit star**, the Concord's emblem and the only one it has: an old compass-like star in an open orbit ring with one small world. It is
   drawn once, by `tools/imperial/emblem.py`; nobody draws it again by hand. Look of it (sneed, 2026-12-23: ornate, detailed, ancient):
   feathered star arms with a ridge, a short second star behind, a petal boss with a dark red stone, a numbered inner ring, vine scrolls
   between the rings, an outer ring with beads and old script, curled ends, brown and a little green in the hollows.
   One per ship front, tower and command seat; on armour the chest, belt, shoulder or brow; on every weapon.
   - sizes, with the ring's outer radius as 1: star up 1.30, down -1.55, sides .80; ring .80 to 1.0, open 64 degrees at the bottom; world at 40 degrees.
   - three kinds: `free` (cut out), `medal` (on an engraved disc 1.72 wide with a script border: floors, big walls, gates), `cloth` (woven).
   - ship, rooms and anything made with `islib.Kit`: `ornaments.orbit_star(kit, r, depth, kind, tris, on)`; sheets `IS_Emblem`, `IS_Medal`, `IS_EmblemCloth`.
   - armour, weapons, robots: `relief.insignia(...)` in the piece's script, paint as usual, then `new_emblem.py` (and `suit_emblem.py` for the
     skinned suits) puts the real one on. It lives in the piece's own paint sheet, so a piece keeps one material.
   - signs, screens, papers, icons: the see-through pictures of `flat_emblem.py` (gold emblem, gold medal, one-colour outline for neon and paint).
   - city pieces with their own kit: `emblem.mesh(kind, tris)` gives points, triangles and texture places; or take the ready GLBs from
     project files `bhmdtz/emblem/`.
2. **Sun disc**, domed boss with 24 rays (`medallion`): second to the star, on hulls and big walls.
3. **Leaf scrolls** (`scroll_run`, `dress_corner`): outside only, growing out of the corners of gold frames. Not in rooms.
4. **Name board**, short raised strokes that only look like writing (`nameplate`): over doors, on gun houses, on a shoulder.
5. **Cloth panel**: crimson, straight and stretched tight between two metal rails, the emblem woven in. No fringe, no pointed foot.

## Wear
The empire is old and looks after itself. Streaks run down from every edge and bolt; rust sits low and in joints; white paint
is chipped to dark steel on corners; gold is bright where it sticks out and brown in the corners. No surface is one flat
colour, and no two neighbouring plates have the same tone.

## Close up: every part has real material (sneed, 2026-12-23)
Rule for everything, from hulls to bolts: **grain, small bumps and a slightly different tone on every part; nothing is one plain colour.** And **clean or
dirty is chosen, not automatic**: indoor and imperial things are clean but rich; dirt has a cause you could name (weather, jungle floor, engine, wear).
- Why small parts looked grey: a bolt covers a few pixels of a sheet meant for metres. So every slot also gets a close-up sheet that repeats every
  10 to 50 cm (`make_micro.py`, table `MICRO` in `scene.py` and `Micros` in `ImperialArtCommandlet.cpp`): cast for steel and bronze, brushed for gold, paint
  for plate, weave for cloth, leather for leather. It only leans bumps, shine and tone, and fades by itself far away.
- Suits have one painted sheet each, so their material reads what a spot is made of off the paint and adds threads, cast metal or paint grain in real
  size (`SuitArtCommandlet.cpp`, "SuitCloseUp"; the same for preview pictures: `close_up.py`).
- Bolts (`Kit.bolt`) sit on a washer with grease round the foot, each turned and toned differently. Bare worn edges show grain too.
- Cloth: even deep dye, threads about 1.7 mm, folded hem with a row of stitches, gold bands of thread (`IS_ClothGold`), a soft shine at a slant. No soot
  or bleaching in the sheet. Suits: `clean_cloth.py` took the soil off the crimson and sewed the trims on; only the damaged sheets are dirty.
- Rooms are kept clean: a kit with `fine` above 1 marks its faces as indoors, and the material shows only 30 % of the runs, rust and grime there.

## Sizes that must stay the same
Door 1.7 x 2.35 m. Corridor 3 m wide, 3.1 m high. Rail 1.05 m. Desk 1.1 m. Rivets every 25 to 40 cm on a hull, 3 to 5 cm
on armour.

## Reuse
Take the shapes from `tools/imperial/ornaments.py` and `islib.py`, the sheets from `make_sheets.py`, `make_detail.py`.
