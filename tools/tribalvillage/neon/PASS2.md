# Pass 2 (the last pass): review of pass 1 and what to fix

Look at every file in `review1/` first (renders of your generator's villages with your textures, the 2048 texture
contact sheet, build and test output, the renderer used). Then fix the points below, in your files in this folder.
This is the final pass, so leave everything finished, compiling and with tests passing (same rules as BRIEF.md: GCC
`-Wall -Wextra -Wpedantic -Wshadow -Werror` and MSVC /W4 clean, keep this PC light, no Blender or compilers here).

## What is good (keep it)
- Compiled first time with zero warnings; all tests pass; the six-pass design, the stilt-floor contract, hit points,
  collapse, fire and save format are solid. It already reads as a village in the renders.
- Textures are seamless, fast (77 s for all 7 at 2048) and the woven mats and bamboo slats look right.

## Village layout and generator: fix
1. **It doesn't fill or use the site.** Huts sit in a tight ring round the plaza; the fierce and savage palisades
   enclose a big empty yard (renders 03, 05). Make the palisade hug the village (follow the built area plus a work
   yard, a few metres out), not the site edge, and put the space to use: kin groups of 2 to 4 huts sharing a small
   yard, a work yard by the cook shelter and granary (drying racks, mortar, wood stacks), gardens with visible rows
   of crops on the open side, a pen for animals, a path to the water. A real village grows along paths, so lay
   secondary paths that branch from the plaza and place houses along them, not on one circle.
2. **Less grid, more organic.** All huts face the plaza square-on at the same distance; vary setbacks, sizes and
   heights (some huts on taller stilts, a bigger headman's house, little ones), let neighbouring huts stagger, and
   use all four yaws. Keep the 1 m cells and quarter turns the game needs.
3. **Paths are a row of separate 1 m tiles** (some at z -0.028, some at 0.01) that read as stepping stones with grass
   between. Emit each straight run as one continuous `plane` strip (1 to 2 m wide, its length in size x), all at one
   small height above ground, with a slightly wider, softer margin piece; the plaza stays one disc.
4. **Plain wood uses the carved trim sheet.** Pilings, stilts, posts, beams, benches, decks and fences use
   `TV_CarvedWood`, so random motif bands appear on every pole. Add a plain **`TV_Timber`** texture (weathered
   tropical hardwood: split planks and adzed log faces, grey sun-bleached tops, darker rain-soaked lower parts) and
   use it for all plain structural wood; keep `TV_CarvedWood` for carved posts, gable boards, finials, totems and
   door frames only.
5. **Stand-ins for plants are mushrooms** (a cone on a stick). Give the preview real shapes: a palm = a slightly
   tilted trunk (`cylinder`, a few degrees of `tilt`) plus 8 to 12 fronds as thin long `box` pieces tilted down and
   fanned round by yaw (yaw may be any whole degree for foliage pieces only; say so in DESIGN.md); banana plants =
   short trunk plus a few broad leaves; shrubs and taro = low clumps. Put a ring of denser jungle (palms, clumps,
   tall trees) round the outside of the village so it sits in a clearing, and a few shade trees inside.
6. **Roofs**: thatch roofs should be steep (45 to 60 degrees) and deep, with eaves low over the walls (the pass 1
   gables look shallow on the longhouse and some huts). The longhouse wants its saddle roof with upswept gable ends
   (stand-in: gable plus two tilted end pieces). Add a ridge cap on every gable/hip.
7. **Water side**: with a water edge, put 1 to 3 family huts on stilts out over the shallows (walkway to the bank),
   canoes pulled up on the bank as well as at the landing.
8. Keep the default site and population ranges, but make sure a 56 x 56 m site with 30 people also looks full and
   natural, and test it (add that case to tests.cpp).

## Textures: fix
1. **TV_Thatch** is too regular: straight even courses like roof tiles. Real palm-leaf thatch (attap/nipa panels or
   cogon grass) has overlapping panels with ragged, frayed lower edges of varying length, individual leaf strands,
   bundles slightly out of line, sun-bleached silver-grey on top and darker brown and green-black moss in the shade
   lines. Break up the course lines (vary course height and edge length, wavy edges), add strand-level detail and
   colour variation.
2. **TV_Bamboo** puts six culms of about 33 cm side by side in a 2 m tile, so a 15 cm pole shows stripes of several
   culms. Make it one culm across U (U goes round the pole: one tile width = one circumference), real culm diameters
   (6 to 15 cm), nodes along V. State the intended UV use in DESIGN.md (e.g. tile 0.4 m x 0.4 m, U wraps once).
3. **TV_Mud** looks like dried desert mud: deep black cracks, and the crack network repeats obviously when tiled
   (see the 2x2 lit swatch). Earth daub on a wall is smeared, hand-pressed plaster with straw, small shallow
   shrinkage cracks, rain runs and patches where it fell off showing the woven wattle underneath. Fewer, finer,
   less dark cracks; break the repetition.
4. **TV_CarvedWood**: motifs read like flat clip art. Deeper relief with chisel facets, worn edges, red ochre /
   lime white / soot black pigment left in the recesses and worn off the high points.
5. **TV_WovenMat**: the big dark checker is too strong; keep the diamond twill but make the dye pattern subtler.
6. Add **TV_Timber** (above). Keep all maps seamless, deterministic and under ~10 minutes at 2048 on 4 cores.
   Write `tile_sizes.json` (material name to tile size in metres) next to the maps from make_textures.py.

## Deliver
Updated DESIGN.md (changes marked "pass 2"), make_textures.py, preview_sheet.py, the generator, CLI and tests, and
REPORT.md (add a "Pass 2" section: what changed, piece count, texture budget). Check your textures at 512 px as before.
