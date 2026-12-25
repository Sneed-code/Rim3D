# Towns in the air

sneed, 2026-12-24: "create high in the air mountain islands (flat plateaus) for their towns", "large enough", "its only accessible by air"; harpies "are feral and
have bird nests", "buteos serp have buildings". So the two flying peoples with a craft live on floating mountains with a flat top; harpies keep their nests.

| People | Race | What they do | Plan | Walls and roofs | In the middle | Its own |
| --- | --- | --- | --- | --- | --- | --- |
| the Pantiles (`Pantiles`) | Serpentrix | make tiles, sleep warm | winding lane | limewash on a stone foot, a hem of glazed scales; roofs of glazed scales in a snake's diamonds; flat roofs with beds in the sun | coil tower | fire bowls, sun slabs, last year's skins hung out, kilns |
| the Weather Office (`WeatherOffice`) | Buteos | write down the weather | avenue | split shingles in a buzzard's bars, steep roofs with turned-up ends | weather mast | windsocks, louvred screens, roof decks to come home on, kites |

Inside, both have rooms of their own (`tools/towns/sky_inside.py`): charts, ledgers and weather glasses on cream boards; warm stone beds and shelves of test tiles over a foot of scales.

About 75 plots each, 60 of them buildings, 60 people, like every full town ([faction-towns.md](faction-towns.md)); two or three towns a people, in the tropics where rock hangs. Relations are
rolled per game, as for all peoples ([race-towns.md](race-towns.md)).

## The island

One more kind of `SkyRock` ([sky-rocks.md](sky-rocks.md)), not a second system: `SkyRockPlan::townRadius` (from `MapSettings::skyTown`) makes the map's main rock an island with a flat disc of
that radius. Its numbers are `town` in `Rules/SkyRocks.json`. Round the disc the rock goes on for 9 m and more, with spurs, two crags and streams that rise outside the town. No nest, ore or tree stands on the disc. It hangs
85 to 115 m clear of the land, over any biome.

Its top is `Map::kSkyLevel`, real ground, so everything that works on the tops works in the town: walls, doors, roofs (one storey), beds, fires, work, theft, repairs. `Town::mapLevel` says which level a town is on. The town's ground is level to 2 cm; the wild tops keep their roll.

## The town

A style with an `island` block (`TownStyles.json`): `landings` (how many per size), `landing` (metres across), `planter`. `TownGen` then

- lays the plan on a disc and lets nothing stand outside it;
- puts landing places round the rim instead of a wall and a gate, each with its own way to the square; things can stand `"where": "Landing"`;
- plants gardens in raised beds, because there is a foot of soil on rock. No fields and no stables (`skip`).

`dress.landing.pieces` lie on the landing places. A crown with `"on": "Flat"` is only for flat roofs.

## Getting there

- **Nobody can walk up or down**: the tops are a level of their own with no step between ([sky-rocks.md](sky-rocks.md) "Tops are real ground"). People stop at the edge.
- Wings, gliders, jump packs, aircraft and shuttles can land. Whatever arrives by air with no place named comes down in the town (`landHere`).
- On the world map no road and no railway goes to such a town (`homes.air` on the faction); a road may pass under the rock where there is no other way.
- Traders and visitors on foot stay on the land below. Raiders on foot don't come for people they can't reach; raiders of a flying people do (`RaidSystem`, `homes.air`), and carry captives off in their arms (`takes`).
- A town of a flying people is defended by flyers: some of them come down to fight.
- The two debug scenes start the colony's people on the first landing place.

## Make and check

Pieces: `tools/towns/sky.py` (part of `kit.py`). Pictures:

```
./build/townplan Pantiles 6 --tier 3 --json > plan.json
./build/townplan Pantiles 6 --tier 3 --island rock.bin
python3 tools/towns/preview.py plan.json out.jpg --island rock.bin --kit … --sheets … --scans … --eye 178 -125 62 --look 80 68 -20
```

Tests: `Tests/SkyTownTests.cpp`.
