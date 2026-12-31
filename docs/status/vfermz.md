# vfermz: The Lanterns, Thalassa's night centre (2026-12-31)

A tenth district, built in the cloud on uq3bue, and **iokg7y (the city can be broken) is joined in**, so this branch replaces both; **no PR, never compiled or seen in Unreal**. Design and rules: [city-layers.md](../design/city-layers.md).

- **Where**: tile 76,29 beside Highgarden and the Stacks, on the Coast Highway and the railway. Nothing that was there is gone; the city is one tile bigger.
- **Two levels**: nine blocks of towers with a raised floor for people on foot at 9 m, nine stairs and nine moving stairs, bridges between towers. The raised floor is the map's
  level 3 (`Map::layRaised`, `layStair`, `standsRaised`): walked on like an upper floor, made again by the land, in no save. People and the player walk up and down without a jump
  (`CityLayersTests`, in the home world, and after loading a save).
- **236 pieces of our own by Astra** (`NC_`), nine spare ones kept with the originals (`nc_set.py` SPARE). Dense and worn at the foot, plain and sleek above.
- **Signs and screens**: about 3,900 signs and 520 screens. Screens show 16 adverts of invented brands and notices of the Concord, and a news strip. Every advert moves in its own way (rain,
  spotlights, steam, bubbles, gleams), all worked out in the material `M_DistrictAdvert` from the still pictures: no films, no live pictures, nothing to pay for when far off.
  `advert_view.py` shows that very code without Unreal.
- **Neon light**: street lights of kind `neon` shine in the signs' colours (`DistrictSubsystem`).
- **Older districts**: the main streets of the Stacks and Harbourside got signs, fading in the side streets (`mainSigns`).
- **From next door** one sees the real towers with their names (`data/city/skylines/lanterns.json`, `skyline.py`; run it again after any change of the plan or the tower rules).
- **Clear of each other**: `CityDistrictTidy` now knows the raised floor, bridges, big signs and screens. Measured: nothing stands or hangs in anything, no door is blocked.

Cost by `cost.py`, everything drawn all round, nothing hidden: 22.6 M triangles, 2,937 draws, 128 lamps on High from the walkway (first pass 24.2 M and 2,140, second 21.1 M and 2,724; Crown Centre 17.3 M, 1,495). Fewer
triangles than before although there is more to see: tower walls are simpler from afar. Each kind of piece and each slot is one draw, that is what grew; alike pieces are joined over all finishes since (`joinAlike`). All new pieces are Nanite, so the real cost is
lower; look at the frame time on the PC first. If it is slow: `share` of the tower signs in `districts.json`, then the view distances of `NC_` in `CityDistrictDetail.cpp`.

**After merging, on the PC:** new files in the project files `vfermz/city-district-add/` (part-42-0 to 9) and `iokg7y/city-district-add/` (part-41-0), both on top of uq3bue's part 28 (there is no part 29 any more), then the art step `district-art` once. Smokes `district`, `devtravel`.
**Look at:** walking up a stair and along the edge of the raised floor; the screens (does the material compile, do they move); neon light at night; the seam to the Stacks and to Highgarden; frame time.

**Not proven:** everything drawn (Unreal has not run). The camera from above looks onto the raised floor, the street under it is seen only from the street. Wet ground is what the city's streets have
already (puddles in the material), nothing new was made for it.

Joining: `Rules`, `SignRule`, `Character::bridge` (now a list) in `CityDistrict.h`; `districts.json`, `district_pieces.json`, `district_materials.json`, `district_files.json` have new rows.

**Second pass the same night** (sneed: more detail, realistic roads, office towers or corporate mega towers in a CBD, no blocky shapes):

- **Towers**: twelve kinds instead of four. Office towers of glass (slab, stepped, round, chamfered, braced) with rooms behind the panes, and mega structures (ziggurat, one with a head, one of ribs).
  An office tower keeps one front from foot to top (`oneFront`, `seams`, `braid` in `BuildingRing`/`BuildingRule`); letters stand on ledges (`top` in `SignRule`).
- **Roads, in the whole city**: `M_DistrictRoad`: coarse bitumen, patches, tar, cracks, ruts, oil, a gritty gutter, worn paint (`materials.py` `road`, the same sums in `DistrictArtRoadCode`). The strip's
  width goes to the material as instance data 1. Lanes and crossings are flat paint now, not raised plates. Two more free scans (asphalt_pit_lane, asphalt_track).
- **Pavements and yards, whole city**: laid slabs with joints of their own size (`slabs` in the table, `StoneX`/`StoneY`), about half the puddles.
- **Traffic, every district with cars**: six new vehicles (`NC_Car_`: coupe, taxi, small van, old saloon, Concord patrol car, lorry) beside the older three (`cars` in `districts.json`).
- **Raised floor and lanes**: markets, kiosk, parasols, fish basin, planters with a tree (`tree` in a dressing), busker's corner, shrine, a 7 m landmark; stalls, piles and seats in the lanes.
- **Metal**: calmer sheets for the large panels (`T_KDC_`, `calm_metals.py`), as the first ones looked like camouflage from afar.
- **Astra, high effort** (the first pass was medium), three rounds: office and mega pieces; signs, wall clutter, street piles and a finer rebuild of the older street pieces; vehicles and the raised floor.
  Weak spots it names itself: the cars share a spoke pattern, fruit is a little angular at 2 m.
- **Breaking**: every new piece has its kind in `breaking.json`; the giant towers of the middle stand on as wholes.

**Third pass** (the weakest spots of the second):

- **Paint of vehicles, whole city**: `M_DistrictLacquer`, a clear coat over the colour (`materials.py` `lacquer`, the same sums in `DistrictArtLacquerCode`); road spray low down, dust on top, chips on rubbed
  edges. Ten colours. Until now every `NC_Car_` was painted in the first colour only, a fault in `furnTraffic`.
- **Scooters, whole city**: four designs by Astra (`NC_Scooter_A` to `_D`) take the old grey one's place (`better` with `any`, weights). Four cars have rounder bodies.
- **Kerbs, whole city**: `layPavement` in `CityDistrictEmit.h` lays every pavement; where another street comes in it ends in `DX_PavementEnd_A` or `_B`: a quarter circle that drops, with studs.
- **Offices**: a room is for desks, meetings, machines or sitting about, by the zone; light falls from the ceiling, blinds have slats (`office_window`, `DistrictArtGlowCode`).
- **Raised floor**: 14 pieces (benches, troughs with a hedge, drains, mended places, vents, games, a dug-up place, an open hatch in a slab of its own). `by` in a dressing puts a thing only
  beside its reason (a mended place at a tree's roots, a covered cable at a stall); `flat` lies in the floor and people walk over it; `planted`. Street lamps up there, it was too dark.
- **Shops one looks into** (Astra, high): six for the street (`NC_WallBase_Shop_B` to `_G`: noodle bar, implant clinic, repair shop, gaming hall, tailor, grocer) and four for the raised floor
  (`NC_GlassLobby_Shop_B` to `_E`: records and books, tea house, optician, florist), each with a real lit room; between them six more fronts with something behind the glass (stair
  house, club, parcel depot, laundry, two office receptions: `_Flats_B`, `_Den_B`, `_Dock_B`, `_Wash`, `NC_CorpBase_B`, `_C`). Until now one shop was repeated. No two of a kind side by side (`estateTrade`).
  They wear one wall finish everywhere (`fitted` in the piece book), and pieces without a wall finish are no longer drawn once for each (`joinAlike`, whole city): every finish is a draw.
- **Before their doors**: mats, boards, pots, cafe tables (`before` and `side` in a dressing); bins at the lamps; a second, battered street bin for the whole city.
- **Tidy pass**: a thing that is moved out of another's way now touches nothing where it goes (a hydrant ended up against a bin).
- `nc_view.py` drew every scanned surface of a loaded piece black or pale (it asked for a colour layer of another name). Pictures before the third pass are darker than the city is.
