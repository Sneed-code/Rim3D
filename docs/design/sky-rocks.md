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

**The edge.** A walk stops at it, a run goes over. The fall is a real one by the one rule of `falls.md`: from 50 m up it
kills, over deep water it doesn't. Shot down or flung off is the same rule (`Thrown`).

**A town's island** (`SkyRockPlan::townRadius`): one rock with a flat top wide enough for a whole town of a flying people ([sky-towns.md](sky-towns.md)).

## Building on the tops

Everything that stands on the ground can be built on a top, but no upper storeys and no stairs. `Construction::whyNotOnTop`
says why not: a tree in the way (fell it first), or more than 2 m from the lowest to the highest rock under it (ours).
The rock is never dug: when a building or floor is finished, earth and stone are laid under it up to the highest rock in
its footprint, level with what already stands beside it (`Construction::evenTop`, `Map::fillSky`), and a room's floor is
filled to its walls. That made ground is the sim's own height for walking, shots and drawing, kept in saves with the
felled trees (section `skyTops`). Rooms, roofs, light, power, wind and sun openness work up there as on the ground: whatever
keeps one entry per cell goes by `Map::surfaceIndex` (ground cells first, then the tops'). Trees or ore alone still shut in
no room.

**Trees.** `Plants` answers for the rocks' trees on level 4: kapok, cloud laurel, cecropia and tree fern (`trees` in
`SkyRocks.json`), with their own wood and hit points. A giant takes nine cells and is felled from any side. Felled, they
don't grow back.

**Work.** Marks, plans and items on the tops are offered only to who can get there: whoever is up there, and whoever has a way up
("Ways up and home" below). Nobody else is asked, so no job fails.

Not possible for now:

- Fires don't spread up there, and nothing is sown (no growing zones on tops).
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
between the camera and what is looked at is hidden but keeps its shadow, and clicks go through it. A felled tree falls over and
is gone; made ground is a mesh of its own, and small plants on it go. No new art step: every mesh and material is one another system already makes.

Console: `SkyRocks.Enable`, `SkyRocks.Mist`, `SkyRocks.CullScale`. Smoke test `skyrocks`. Tests: `SkyRocksTests.cpp`, `SkyTopsTests.cpp`.

## Ways up and home

`WayOver` (`WayOver.h`) is a means of getting where no path leads: `has`, `reaches`, `setOut`, `travel`, `busy`, `comeDown`. The job
system tries them in the order they were added (`JobSystem::addWay`): own wings (`FlightSystem`), a glider (down only), a free
craft. While it decides for a pawn, `Regions::canReach` counts what the pawn's means reach, so whoever has none is never
offered work up there and nothing fails. With nothing left to do on a top a colonist goes home (`thinkHome`, job `GoOver`): to its own bed,
or the middle of the colony. Nobody jumps to get home.

**By craft** (`WorkFlights.h`; every number ours). A colony machine that is ridden, whole, parked with nobody in it and allowed for work
(`AircraftAction::WorkUse`, tick boxes under the Work tab, on by default), with a fifth of its tank left (oil.md; 2% to fly home), counts as a way for whoever can walk to it, if it has room to
set down near both ends: a clear, nearly level round spot of natural rock (tops are looked over every minute). The starship is never
taken: it burns fuel to lift and needs a field. The first aboard flies; it waits a few seconds, longer for
others who have set out for the same top (the shuttle has the pilot's seat and eight behind), then goes (`AircraftOrder::Ferry`) out from under
a rock, over everything between and straight down. Before it goes home it calls everybody on that top who has no other way, up to its
seats, and lands where it stood before. A pilot who passes out stays strapped in and the machine flies on; if the player takes the
pilot's controls, they fly it.

**Stranded.** A colonist on a top with no way home is `Stranded`: it stays, does what work there is up there, and after ten seconds the player gets a
letter. As soon as a machine is free it is fetched: a skyrider comes empty by itself (`comesWhenCalled`), a shuttle is flown up by
somebody with a seat to spare. A skyrider left alone up there flies itself home after a minute.

## Looking round them

`AOverseerPawn`: hold **Z** to raise the view and **X** to sink it (Shift faster), to any height up to 600 m, everywhere. Raised, it may
look up as well as down, and the height is kept while panning. **Page Up** from the empty storey over the highest one built goes to the
rock overhead or the nearest one, and the view then rides its top; **Page Down**, or X down to the ground, comes back. From
5 m under a top upward, clicks and building tools work on the top (`ULevelsSubsystem::GetViewLevel` is 4), lower down on the ground.
Ctrl+Z is still undo, and X still takes a selected building apart.

## Preview in the cloud

`tools/sky_rocks/scene.py` (Blender) draws a dump of the sim's own rocks and dressing with the scans and the plant library,
and `haze.py` lays the air in. The land under them there is a stand-in.
