# Smooth ground

The ground has one height per metre corner. Joined by straight lines, those corners show as points and hard edges on slopes. This is the
one rule that turns them into natural land, everywhere: hills, banks, craters, cave floors, floating rocks.

## The rule (sim, `GroundCurve.h`, used by `Map::landHeight` / `heightAt`)

- **Open ground is a curve.** The height at any point is a uniform cubic B-spline over the 16 corners round it. It has no creases, never
  rises above or falls below the corners it is made of, and flat ground stays exactly flat.
- **Firm ground is straight.** Built, levelled or planned cells, laid floors, railway beds and lair mouths keep their flat faces and
  sharp edges (`Map::Firm`). Packed dirt, flagstones, broken asphalt and ballast follow the land (`visual.noTile`).
- **Cliffs stay cliffs.** A corner that falls more than 3 m to a neighbour starts to lose its curve, and from 5 m on it has none
  (`groundSlopeShare`). Otherwise the ground would creep metres up a cliff's foot and round off its lip.
- **Between them it blends** over one cell (`groundOpenness`), so a wall never stands in a gap. The map's outermost corners stay where
  they are, because the land beyond the map joins there.
- The corner heights, and so paths, water levels, saves and map making, are untouched. A corner on a bump lies a little under its old
  point, and one in a dip a little over it.

Everything that stands on the ground asks the sim: feet, plants, stones, dropped things, snow, ash, roads, water edges, oil, shots, falls.
Nothing may work out a height from the corners by itself: use `heightAt` (what you stand on, bridges included) or `landHeight` (the
land under a bridge). Rock tops: `TerrainDress::rockTop`.

## Drawing it (Unreal, `UTerrainSubsystem::UpdateGroundDetail`)

| Distance | Steps | |
| --- | --- | --- |
| within 45 m | 25 cm | Low: 22 m |
| within 110 m | 50 cm | Low: 55 m |
| beyond | 1 m, as before | |

- Works per 32 m chunk. A chunk is only split where its curve lies over 8 mm off the straight ground, so level land costs nothing.
- At most one chunk is rebuilt per frame, the nearest first; it goes back to coarse a quarter further out than it was split. A scope
  counts as being nearer.
- A chunk's border hangs down 25 cm, which hides the hair's gap to a coarser neighbour. Snow uses the chunk's own steps.
- `Gfx.SmoothGround` 0 Off, 1 Low, 2 High ("Smooth ground" in the graphics options). Off draws 1 m steps; the sim's shape is the same,
  so on Off feet may be a few centimetres off the drawn ground on sharp bumps.

## What it costs in the cloud

- One height question: about 60 ns instead of 9 ns (random spots on the map). Making a 1 km map: 2.0 s for its stones and cliffs instead of
  1.7 s, once. Making the start world takes 10 s in all (not timed before the change).
- On a hilly 512 m test map 41 of 256 chunks want the finest steps, 19 the middle ones, 196 none.
- Heights for one finest chunk: 0.6 ms, its check for need: 0.6 ms once.
- Triangles by counting, at worst (hills all round): about 0.5 million within 45 m and 0.3 million to 110 m, against 0.1 million before.

## What the PC must check (never compiled in Unreal yet)

Frame rate, same spot, `Gfx.SmoothGround` 0, 1 and 2, 30 s each after the ground has settled. Write down fps, the slowest 1% and the game
thread's and graphics card's milliseconds:

1. Eye level in the insect crater and on a steep hillside (worst case for the number of triangles).
2. Sprinting, then driving fast over hills for 30 s. This is the one to watch: every chunk that comes near is rebuilt, so look for hitches
   (`SlowestChunkMs`), not at the average.
3. Overseer view over the whole 1 km map (should be equal in all three).
4. Ray-traced light on, because every rebuilt chunk is also rebuilt for the rays.

It passes when High costs at most 1 ms a frame over Off in 1 and 3, and no chunk rebuild takes over 8 ms in 2. If 2 fails, first move
the rebuild off the game thread, then lower the default to Low.

To look at: no cracks between near and far chunks, no pop when a chunk changes, feet on the ground on a slope, foundations without
gaps, snow and burnt ground lying on the land, water edges. Smokes: world, sky, fire, water, roads, levels, horizon.

Pictures from the game's own map without Unreal: `tools/terrain_preview/smooth_ground.py`.
