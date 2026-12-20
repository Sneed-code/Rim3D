# Shop row tenements: a small-piece kit and a seeded generator (sneed 2026-12-20)

sneed, 2026-12-20: use the spare Astra quota on a modular sprawl-world building kit for Thalassa
(`city-districts.md`), as the first trial of procedural buildings: one building type first, small snap-together
pieces on the 1 m grid, 3 to 5 looks of the common pieces, shared textures with colour and grime masks so the game
stays small, and a seeded generator that builds them when the map is made and saves only the seed and the damage.

The type is the **shop row tenement**, the commonest building of Harbourside and the Stacks (district weights
"tenement" and "shop row" in `city-districts.md`): 2 to 5 storeys, 6 to 16 m wide, 8 to 14 m deep, shops with
roller shutters on the ground floor and a stair door to the flats above, rendered block in faded pastels, flat
roofs with tanks, aerials and a stair hut, AC units, cables, pipes and signs. It is finer-grained than the 4 m
shell bays (`CT_FS_Tenement`, `city-buildings.md`): every piece is a 1 m cell or a fitting, so it is walkable and
breaks piece by piece like the wall kits.

## The kit (prefix `SR_`, 57 pieces, Astra jobs SR_1 to SR_6)

Briefs: `tools/shoprow/briefs/` (`_shoprow.md` the kit rules; one file per job). Grid: 1 m cells, 3 m storeys, walls
0.25 m on the cell centre line, outside faces -Y; attachments have their origin on the wall face.

| Job | Pieces |
|---|---|
| SR_1 | material library (`SR_Render`, `SR_Block`, `SR_Concrete`, `SR_Trim` trim sheet, `SR_Glass`, `SR_Decal`); `SR_Wall_A/B/C`, `SR_Window_A/B/C` (sash, louvre, bricked up), `SR_Pier`, `SR_PartyWall` |
| SR_2 | `SR_Shop_A/B/C` (shutter up, down, open stall), `SR_SignBand_A/B`, `SR_Door_Stair`, `SR_Door_Back`, `SR_Plinth_A/B` |
| SR_3 | `SR_Corner_A/B` (corner cell: pier plus wall stubs), `SR_Slab`, `SR_SlabEdge_A/B`, `SR_Roof_A/B`, `SR_Parapet_A/B`, `SR_ParapetCorner`, `SR_RoofHut`, `SR_WaterTank`, `SR_Aerial` |
| SR_4 | `SR_Gutter`, `SR_GutterOutlet`, `SR_Downpipe`, `SR_DownpipeShoe`, `SR_Sill_A/B`, `SR_Grille_A/B`, `SR_Balcony_A/B` (open, caged) |
| SR_5 | `SR_AC_A/B`, `SR_AC_Window`, `SR_Blade_A/B`, `SR_CableRun`, `SR_CableDrop`, `SR_PipeRun`, `SR_MeterBank` |
| SR_6 | street props: `SR_Bin_A/B`, `SR_BagPile`, `SR_Crates`, `SR_GasCage`, `SR_Bollard`, `SR_PotGroup`, `SR_Scooter` |

**Size.** The textures are nearly all of it: 16 maps at 4K (the six library materials) and 45 at 2K or 1K (each job's
own extra materials), about 590 MB once compressed in Unreal, plus about 100-200 MB of Nanite geometry: roughly
0.7 GB for the whole kit, the same for one building or a thousand. Importing the jobs' extra 2K materials at 1K and
the library's normal/ORM maps at 2K would roughly halve it (an import setting, no remake). Every material has a mask texture
(R tint, G grime, B edge wear, A wet): the game multiplies the building's colour into the tint mask and scales the
grime by the building's dirt, so the same pieces make many different-looking buildings.

**Running the jobs.** `python3 -I tools/shoprow/cloud_jobs.py <folder>` on a cloud container (setup in project
memory `cloud-astra`): two at a time, SR_1 and SR_6 first, the other four once SR_1's `SR_Library.blend` exists
(each gets a copy). Codex `gpt-6.3-astra` HIGH with the final-quality rules, through `tools/shoprow/run_astra_cloud.py`.

## The generator (`ColonySim/ShopRow.h`, sim side, tested in `ShopRowTests.cpp`)

A shape grammar in five passes, each on its own random stream (a change to one pass never reshuffles the others):

1. **Mass**: the lot (width, depth, storeys from the row or the city's plot), a top-floor setback (2 to 3 m terrace,
   35 % of buildings of 3+ storeys), which sides are open (street or yard) and which are party walls.
2. **Facade**: ground floor: the stair door at one end, the rest split into shops of 2 to 4 cells, each shop one
   look (shutter up, down, open stall; dirtier buildings more often shut). Upper floors: one symmetric window rhythm
   per building (alternate, pairs, band, sparse) so window columns line up storey on storey; sparse windows on backs
   and open sides; party walls blank. Corners are corner cells. Floor slabs over every inner cell.
3. **Trim**: sills (concrete, flower box or none per building), grilles (more on dirty buildings and the first
   floor), balconies on one symmetric pair of window columns (open or caged), parapets and corner caps round the
   roof (or eaves with a gutter at the back), the terrace's parapets, downpipes front and back.
4. **Clutter**: sign bands over shops, blade signs, AC units on plain wall cells (more at the back), a few window
   ACs, a cable bundle along the first-floor line dropping by the stair door, a meter bank and water pipes at the
   back, a stair hut, 1 to 3 water tanks and up to 3 aerials on free roof cells, bins, bag piles, crates, scooters,
   pots and bollards on the pavement, a big bin and gas cage in the yard.
5. **Wear**: the building's grime (district average plus or minus 0.25), its colour and trim colour from a
   12-colour faded palette, a different colour on some storeys (owners repaint their own floor), worse wall looks
   and more bricked-up windows on dirtier buildings and on the top floor.

`generateRow` picks the lots of a row (widths, depths, storeys) from one seed; each building gets a seed derived from
it. The row's ends are open, its inner sides party walls.

**Made when the map is made, saved as seed plus damage.** The city generator calls it per plot as it makes a tile
(measured: 300 buildings, about 180,000 pieces, in 4 ms; spawning that many instances in Unreal is the real cost). The save keeps the row's
seed and lots and, per building, only the damaged pieces (`damageList`: piece index and hit points). Loading lays the
row again from the seed and puts the damage back (`restoreDamage`). Piece order is fixed by the passes, so indices
stay valid. **Any change to the generator's passes changes old saves' buildings**: bump a generator version in the
save and keep the old pass code if that ever matters (not needed while the city is unreleased).

## Hit points and breaking

Every piece has its own hit points (`partHitPoints`): block and concrete pieces are the game's `Wall` (300) times the stuff
factor of rendered block (limestone-like, 0.8) = 240; the steel doors are the game's `Door` (160); set dressing uses the preset kits' per-material numbers (`preset-buildings.md`: steel 150, glass 60; plastic
and cloth 60, our number). A piece at 0 is swapped for its pre-fractured chunks (`<Piece>__Cnn`, as
`breakage.md`), and everything hanging on it (sills, grilles, balconies, AC units, signs, parapets on the top wall)
breaks with it (`hit` returns them all). Wall cells stand in for the game's walls, so pathing, cover, roofs and
support use the normal rules once the game builds them as walls (code task below).

## Results (2026-12-20, cloud trial)

All six jobs ran on one cloud container, two at a time, 10:35 to 11:54 UTC (79 min): SR_1 25 min / 175,642 tokens,
SR_6 26 / 193,534, SR_2 26.5 / 215,907, SR_3 28 / 228,005, SR_4 22.5 / 174,553, SR_5 24 / 169,938: **1,157,579
tokens**, 57 pieces, all with chunks. Each GLB embeds its own copy of the library maps; `tools/shoprow/pack_kit.py`
moves every image out to one shared `textures/` (70 files) beside six geometry-only GLBs (1.2 GB of PNG + GLB).
The packed kit is in project files `shoprow/kit_parts/` (tar in 20 MB parts, for the PC copy). Known for the import:
SR_2 and SR_5 both named a material `SR_Enamel` (different maps): rename SR_5's on import. `SR_Pier` (SR_1) is
spare: corners use `SR_Corner`. Notes from the previews: the B wall looks repeat their fallen-render patch cell to
cell (a mirror flag per piece, or a fourth look, would break it up); every stair door carries the same house number.

## Preview

`simrun --shoprow row.json --seed N [--shoprow-lots 5]` writes a row as JSON; `tools/shoprow/preview.py` renders it
in Blender (street, aerial or back view), using the kit's GLBs where they exist and simple stand-in shapes for
pieces not made yet.

## Code tasks left (each its own thread)

1. Unreal: `UShopRowSubsystem` instancing the kit meshes per building (HISM per mesh, tint and grime as per-instance
   custom data), chunks on break, the stand-ins until art is imported.
2. Sim: walls, doors and slabs of a generated building become real `Wall`/`Door`/floor things (walkable inside,
   rooms, roofs, support); attachments stay cosmetic pieces with hit points.
3. Interiors: stairs, flats and shop rooms per storey from the preset planner (`tools/presets`).
4. City generator (towns step 14): plots in Harbourside and the Stacks call `generateRow`.
5. Import: the six GLBs through the codex art steps (`codex_art.json` entries per piece, shared material dir).
