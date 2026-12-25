# The Thalassa district's first PC test

What to do when the PC line is clear, and what to look at. Nothing of the district's Unreal side has ever been compiled or run.

## Order

1. Plant library first (branch zpm2gg, art step `plant-art`): the district uses 45 of its models. Without them the smoke
   `district` fails and names them.
2. Developer travel (branch dugvkj, contained in this one) can go in before or together with it.
3. Copy the pack: `tools/citygen/district/pack.py --unpack PACK --into Rim3D_Codex/CityDistrict`. Files, sizes and checksums are in
   `data/city/district_files.json` (2,035 files, 1,292 MB, packed 614 MB in 36 parts of at most 24 MB; in project files
   `dhl24z/city-district-pack-2/`; the PC still holds the older first pack); `--check` says whether everything is there. The art step runs that check itself and
   stops with the names of what is missing. The add-on packs go in with the same command, after the first: `--unpack PACK RAILPACK ADDPACK` with
   `7wu4mf/railway-pack/` and `le650g/city-district-add/` (the other eight districts, 131 MB).
4. Merge main, cloud tests, read every Unreal function both sides changed, then the PR with the smokes `district devtravel`.

The pack holds only what the art step reads: 312 own pieces (117 of them the stadium's and garrison's) and about 100 ready-made ones at four detail levels, their pictures, 38 scans.
Scans and models from Megascans stay out of Git.

## Cost, worked out in the cloud

`tools/citygen/district/cost.py`, everything round the square's way in, nothing hidden behind walls or the camera taken off, plants of
the library not counted (upper limits; Nanite draws less). Pieces include the plants:

| Setting | Pieces round you | Triangles, all round | Draws | Real lamps |
|---|---|---|---|---|
| Low | 92,100 | 15.5 M | 2,290 | 16 |
| Medium | 96,800 | 18.5 M | 2,460 | 48 |
| High | 114,100 | 28.3 M | 2,480 | 128 |
| Ultra | 124,900 | 34.6 M | 2,540 | 320 |

(12-23, with stadium, garrison, the far city out to 1.5 km and the street plants.) Whole far houses replaced a box, a roof and a dozen roof pieces on each of
6,000 lots: Ultra nearly halved, although there are 9,300 of them now. The stadium and garrison brought about 650 of the draws, the far city 55.

The dearest things far off were roof tanks and roof huts, not the towers. Now no far version has more than 800 triangles
(4,800 for what is over 60 m), and pieces nobody on the map can get near enough to see are left out.
If a setting is too slow, first look at: the 2,290 to 2,540 draws (kinds times materials; the stadium and garrison added about 650), then shadows, then `UR_Tank` and the palms.

**The pack on the PC (12-23) is older than this:** it lacks the finer windows, the slave market, the stadium and garrison, the far city's houses and wall
pictures, and the ground plants. Unpack the pack above before the PC test, or the art step stops at the first missing model.

## What only Unreal can prove

| What | Why it is in doubt | Where to look |
|---|---|---|
| It compiles | uecheck reads names, not types | the build |
| The shader code compiles in Unreal | five masters are HLSL text; `check_shaders.py` compiles them in the cloud without errors, but Unreal's own compiler and node pins are not proven | log of art step `district-art`, then grey checker surfaces in the pictures |
| The import | 832 model files; time and memory unknown | the art step's time; its output is kept in the art cache, so a retest does not repeat it |
| Slots and materials | names are checked in the files and again on import | warnings "no material for slot" |
| Brightness of lamps, windows, light panels | the numbers are a first guess from the preview | `district_ultra` beside the concept picture |
| Wet stones | golden streaks depend on Lumen reflections; Low and Medium may show none | the four pictures |
| Tarpaulins from below, washing, awnings | cloth is made two-sided per material; lit from behind it may look dark | stalls in the foreground |
| Left and right | previews mirror the game's world | the hall is ahead, the highway on the left, the towers behind the hall |
| Frame rate and video memory | never measured; about 180,000 to 260,000 instances | `district` prints frame times for all four settings |
| Time to show the district | the rules take about 0.1 s here, adding the instances is unknown | `drawMs` in the smoke's numbers |
| Palms' trunk lamps | they follow the cloud copy of the palms | the palm mid-square |
| Walking | the solids are tested in the sim; whether the drawing stands exactly on them is not | smoke `devtravel`, phase `devtravel_city` |

Not in the Unreal view yet: shop signs, water, people sitting or serving; the Concord guards (armour on branch v4wpke, worn by living pawns).
