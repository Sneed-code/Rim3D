# How well kept things are (both games)

sneed, 2026-12-30: not everything should be worn; when it is, it is unique, rare, and most of all where it is damaged.

- **Grain and wear are two things.** Grain (bumps, fibres, pores, tiny differences of tone) is always on. Wear (chips, rust,
  runs, fading, dirt, scratches, cracks) has its own amount and starts near zero. A material's sheet holds no wear at all. The
  plain-surface check passes on grain alone, so never add wear to get through it.
- **Four conditions**: well kept, lightly used, worn, damaged. `assets/condition.json` holds how much wear each gets and how
  many of 100 buildings are in each, per kind of place: a street 60/30/8/2, a palace 94/6/0/0, docks 38/42/17/3, a ruin
  0/8/42/50. A new kind of place is a new line there.
- **Parts follow their building**; about 1 in 8 was renewed and is one step better, 1 in 30 one step worse.
- **Wear has a cause**: chips and rubbed spots on edges, dirt and splashes from the ground up, hand marks at 0.9 to 1.4 m,
  runs down walls, rust in corners, fading in patches. Cracks, dents and missing lumps only on damaged things.
- **Loss is never spread evenly.** Blobs of one size all over a door or wall read as camouflage. Paint goes at board edges and
  joints, in the lowest quarter, beside hinges and handle and in the odd sunny patch; long flakes along the grain, a line of
  primer round them, big calm areas left whole. Damaged plaster loses one or two whole pieces down to the bricks, and has a
  few cracks. The hairlines in a glaze hardly show until years of use stain them.
- **Never twice the same**: every copy has its own number that moves all its marks. Walls take theirs from their place in
  the world, so nothing breaks off at a joint.

## City (Blender)

`tools/materials/condition.py`: `give({building: [objects]}, 'dock')` writes `wear`, `wseed` and `ground` on the objects;
`surface.py` draws them. No numbers means well kept. `bite(object)` breaks lumps out of a damaged thing.
Checks: `check(rows(), 'dock')` counts the worn share against the place and finds equal marks; `street_check.py` proves the
rule on forty equal doors by looking at the picture. `four.py` draws the same pieces in all four conditions.

## CRASHLANDED (Unreal, not compiled yet)

- `PropMaterials.h`: `WearAmount`, `DirtAmount`, `OldRust` start near zero. What the player builds is new; age comes from the
  base wear (`base-wear.md`) and real damage (custom number `WetnessShared::DamageDataIndex`, `destruction.md`), which now
  also scuffs the thing itself. Nothing there was built twice.
- Old and found things get a place in `assets/micro_surfaces.json` `age` (`"place": "ruin"`). Its mix goes into the material
  as `WearShares`, and each placed copy draws its own condition from it.
- `python3 tools/check_surfaces.py` fails when the starting numbers creep up, a place's mix doesn't add up, or a rule wears
  every copy alike.

Plaster broken down to the bricks is drawn by `surface.py` only when `PLASTER_LOSS` is set (as `four.py` does): in the city
`wear.py` places real damage pieces instead, and both together patched every wall.
