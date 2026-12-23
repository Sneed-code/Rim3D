# Floating rocks and mountains

sneed, 2026-12-23: floating rocks and mountains like Pandora's in most tropical tiles, realistic cliffs and greenery, one
biggest and many fragments at different heights, none lower than 50 m, giants in the distance, waterfalls, mist, vines,
harpy nests, and a rare metal that needs flight. Tropical rainforest and tropical swamp only for now (`skyRocks` in
`Biomes.json`, the chance that a tile has them: 0.85).

**Why they hang there** (`lore.md`): loftiron, a dense ore that locks onto the planet's magnetic field, which runs level and
strong at the equator.

## What a map gets

All numbers are in `data/defs/Rules/SkyRocks.json`, in metres. Made from the map's seed, so a tile always has the same ones.

- **The main rock**: 36 to 80 m in radius by map size, 62 to 84 m clear of the highest thing under it, away from the start.
- **Isles** (9 to 23 m): a cluster near the main one, some loose. **Fragments** (1.4 to 9 m): 24 to 52.
- **Giants** (90 to 620 m) 1.5 to 11 km out, 20 of them. Only looked at.
- Nothing hangs lower than 50 m over the land or rock under it (tested on many seeds). Maps under 256 m have none.
- Streams with a pool on top that run to a lip and fall 70 to 100 m, blowing away as mist; roots slung between near rocks.
- Ore on the tops: uranium and **loftiron** (new, ours, ordinary mining work once you are up there).
- **Nests**: level clear places, the biggest first (`SkyRocks::nests`), for the harpies (`harpies.md`).

## One shape

`SkyRocks` (sim) holds each rock as one formula, `field(id, column, z)`: over 0 inside, 0 on the surface. Everything asks it:
the drawn skin (`SkyMesh`), what stops shots and craft (`hit`, `solidAt`), the walking surface (`topAt`). So the rock one
sees is the rock that stops one, at any detail. An outline of merged discs, a stepped top, a brow, beds and joints, and an
underside that tapers into hanging teeth.

## Tops are real ground

`Map::kSkyLevel` (4) is one more level over the storeys: `heightAt`, `walkable`, items, mining, orders, fights, saves
all work there with the code every level uses. The way up is by air: a rider lands on a top and gets off.

A place up there shut in by trees or ore counts as outdoors: it never becomes a room and gets no roof. A ridden craft may
climb to 40 m over the highest rock on such a map (the skyrider's own ceiling is 30 m over the ground).

Not possible, on purpose or for now:

- No building on tops, and the trees there can't be felled.
- Walkers and the player stop at the edge; nobody falls off, and thrown bodies are not used up there.
- Craft without a rider ignore the rocks and are only sent where the sky over the spot is open. A ridden craft is stopped.

## The dressing

`skyDress` works out what a rock wears, from its shape and seed, never saved: scanned cliffs (the Megascans kit of
`mountains.md`) in three sizes seated in the faces, the tops' forest (the sim's trees) and floor plants, a mantle of bushes and
saplings down the upper faces in tongues, ivy sheets, curtains over the brims, lianas, forking roots, mist. Climbers only grow where there is wall enough behind them. Giants
wear only a coarse skin with great streaks, and a forest that runs down over the brow. Fronts of waterfalls stay clear.

## Drawn in Unreal

`USkyRocksSubsystem` works each rock out on other threads and puts up one a frame. Skins have three levels of detail on
the terrain's own material; scans are Nanite; small plants go at 160 to 900 m and are thinned by the foliage quality setting.
Rocks and big plants cast shadows, giants don't. The falls are drawn by
`UWaterfallSubsystem`, from where the stream's bed turns steep. In the overseer's view a rock
between the camera and the ground is hidden but keeps its shadow, and clicks go through it; from the side, orders can be given
on tops. No new art step: every mesh and material is one another system already makes.

Console: `SkyRocks.Enable`, `SkyRocks.Mist`, `SkyRocks.CullScale`. Smoke test `skyrocks`. Tests: `SkyRocksTests.cpp`.

## Preview in the cloud

`tools/sky_rocks/scene.py` (Blender) draws a dump of the sim's own rocks and dressing with the scans and the plant library,
and `haze.py` lays the air in. The land under them there is a stand-in.
