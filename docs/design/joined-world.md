# One connected world

sneed, 2026-12-23: "the world is all connected, the tile is just the rule-box for my colony". A game made with
`world.joined` has every tile in one frame. You walk over a tile's edge and carry on; there is no loading. Off by default: all
other games are as before. Code: `JoinedWorld.{h,cpp}`, `JoinedGround.cpp`; numbers: `Rules/JoinedWorldRules.json`.
**The sim half works and is measured. The Unreal half is written and has never been compiled or seen** ("On the screen" below).

## How it works

- **One land.** The colony's `OuterLand` (what the horizon draws, to 3 km) is the land rule. A neighbour's map is cut out of it:
  same ground, rock, water and trees. So what you saw from afar is what you stand on.
- **A tile is a place, not a level.** `Sim::tilePlace` gives a tile's corner in metres from the colony's. Pitch = `tileMetres`
  (`WorldTravelRules`, 1000 until that file is merged), or the home map's width if that is more. The detailed map in it is `mapSize`
  a side; if that is smaller than the tile, plain walkable land lies between.
- **The rows lie half a tile over**, like bricks, because the world map is a grid of hexes: a tile has two neighbours to the north, two
  to the south, one on each side. So a road or railway between two tiles of the world map has a real side they share.
- **Made ahead.** When somebody of the player's comes within `prepareM` (250 m, or 8 s of their own speed if more), the map is made on
  another core. It joins at `joinM` (100 m) whatever happens, so a replay gives the same game on any PC; if it isn't ready
  the game waits for it.
- **Light tiles.** Faster than `lightSpeed` (15 m/s) nobody makes an empty tile: they pass over the plain land. It is made when they slow
  down. A tile with a town or a place to explore is always made. Colonists nobody has in hand make an empty tile only within 60 m.
- **Crossing.** 2 m inside the next map the pawn goes over to it, keeping place, speed, stance, orders and the player's hand.
  With them go their horse, their vehicle and everybody in it, or the body they carry. Event `TileCrossed`: old and new entity, one
  for each that went. The colony keeps the pawn's slot (`AwayPawn`), so coming back is the same person.
- **Fights go over too.** Enemies fighting somebody who crosses come after them (within `chaseM` 60 m, 12 at most) and go home after
  15 game minutes without seeing anybody. Shots fly over the line and hit on the other side.
- **Sleep.** With nobody within 300 m a tile is packed into its save on another core and leaves the step; if nothing there was changed
  it is dropped altogether, since the seed makes the same one. It wakes as it was, plus up to 15 days of growing. Towns do not reset.
- **The colony never slows down.** It runs every step at full rate wherever the player is. See "Lower rate" below.
- **Raids and events** stay on the home tile. Never two events at once is the quest thread's rule.
- **Not getting stuck.** Somebody sent over the edge on foot used to feel their way and could end behind a rock. They now keep
  to its side and go round it, trying the other way after a while; in a real dead end they give up and come home.

## Roads, the railway and Thalassa

- `joinedRouteSides` puts every road and track at one spot of the side two tiles share, the same for both (the railway at 0.3 or 0.7
  of it, the road at the other). At the line the railway's bed lies on the bare land, so both sides have it at one height.
- The big city's paving is level, so the land is made level where it stands, and meets the country over 160 m
  (`OuterLandSettings::flat`, `Sim::layCityFlat`). Thalassa is a harbour in hilly country: land over the sea keeps only `cityLowShare` of its
  height there, all of it `cityLowReach` metres out, so the city stands about 25 m over the sea and the coast stays where it was. Its map calls that height 0 (`Sim::tileRise`).
- Thalassa's map fills its tile. On an older save's smaller map `Sim::joinRails` carries the line on past the map's edge, in a curve, to where the next
  tile's begins; the track is drawn there and trains run along it.
- Neighbours drawn from afar show roads and tracks only near the line until their map is made.
- In a connected world a tile's width is `tileMetres`, whatever `outlook.tileSpanM` says.
- This holds with a home map as wide as a tile. With a smaller home map plain land lies between and the ends don't meet.

## What it costs (cloud machine, 4 cores; 30 colonists, 300 animals, 1 km tiles)

The budget is 33 ms a step at normal speed, 11 ms at 3x.

| | step avg | p99 | memory | save |
|---|---|---|---|---|
| colony alone | 1.6 to 2.1 ms | 5.3 | 200 MB | 11.7 MB in 70 ms |
| + 1 live tile | 2.2 to 2.5 | 4.1 | 360 MB | 34 MB in 200 ms |
| + 2 | 2.3 to 3.4 | 5.9 | 510 MB | 45 MB in 290 ms |
| + 4 | 4.3 | 7.0 | 805 MB | 52 MB in 330 ms |
| + 7 | 5.6 | 9.6 | 1240 MB | 74 MB in 540 ms |
| + 4, and a battle of 100 a side in a town, one after the other | 7.8 | 14.7 | | |
| the same, the battle on its own core | 5.1 | 9.0 | | |

Timings swing by about 30 % from run to run. The saves in this table are the first version's: see "Saves". The single steps of 86 to 110 ms
were the game's own hourly fingerprint for replays, not the tiles; the game no longer takes it (`checkpointEvery` 0).

In play one to three tiles are live (three at a corner). Each costs about 0.6 ms, 150 MB and up to 11 MB of save.
Crossing took 1 to 2 ms and the pawn's largest move between two steps was 0.28 m. Making a 1 km map takes 3 to 5 s on another core; at
250 m ahead a walker needs over a minute to get there. (The trial runs about 15 times faster than play, so there it waited
once for 1.1 s. A vehicle over 30 m/s or a train needs `prepareSeconds` raised to match.)
A 500 m map is about a quarter of that: made in 1.0 to 1.6 s, 60 to 70 MB, 3 MB of save. Its step costs hardly less, since the cost is people and animals.

Ground against the far view: mean 4 cm, 3.4 % of cells off by more than 5 cm (rock faces, where the grid is square), trees 99 % the same.

## Lower rate for what you don't see

sneed's idea was numbers at a lower rate. For **the colony** that is not needed: at full rate it is 1 to 2 ms of 33, and it gives the
same food, work and health because it is the same calculation (test: six hours beside a live tile, every colonist the same to the last digit).
A rougher colony would need every system written twice and would drift. For **everything else** it holds: a tile nobody
is near costs nothing and catches up on waking; far towns are numbers in the world (`Trade`, `World`).

## Saves

A visited tile is saved as its seed plus what changed: 0.2 to 0.3 MB (it was 11). A game with four tiles is 13.1 MB beside 12.2 MB with one.
Litter, blood and tracks on a sleeping tile are forgotten. A town keeps everything done to it.
The land rule's version must be stored in the save before the rule is next changed, or an old save's far land shifts.

## On the screen

Written, checked only by `uecheck.py`. Off unless `-SimJoined`, or `World.Joined 1` before a new game.

- **Nothing moves at the line.** `USimSubsystem::ViewMap` gives each tile its own origin, so a place has the same Unreal coordinates
  whichever map is drawn. The view follows in the same frame (`FollowCrossing`), and `OnCrossed` says who everybody is now.
- **The same person.** The body, clothes, hair, camera and held keys carry on under the new number (`Renumber`, `CarryOver`).
- **The ground is drawn ahead.** `UTerrainSubsystem` keeps one picture for each live tile. A neighbour's meshes are made on the thread that makes its
  map, the rest 1.5 ms a frame (`Terrain.AheadMs`), and it shows when whole. Crossing only changes which picture is the current one.
- **One horizon.** It is always the colony's land and is not made again at the line. It leaves out the tiles that are drawn
  (`FHorizonShape`). The planet's curve starts 40 km out, since the tiles are flat.
- **What you left stays.** Buildings, water, roads and wrecks of the map you walked off stay as a still picture (`JoinedPictures`).
- **Who is over the line.** The bridge keeps the two newest snapshots of the joined maps within 260 m of the camera as well. Inside an
  `FSimBeyondLook` it answers for such a map (sim, snapshots, origin), so people, animals, weapons in hand and vehicles over there are drawn
  by the same code as here. Each of those subsystems keeps one list of bodies a map (`BeyondBodies.h`): at a crossing the lists change places and
  whoever crossed moves from one to the other, so nobody's body is made again (`OnCrossed`, `OnPassed`). `World.SeeBeyond 0` turns it off.
- **A place shows before you are there.** `JoinedAhead.h`: a second one of each subsystem that draws buildings, upper floors, roofs, glass houses,
  roads, the city, stops and set dressing works with the next tile's sim, one kind after the other over about two seconds, and hands what it
  drew to `JoinedPictures`. That picture goes half a second after the tile is walked on and drawn for real. `World.DrawAhead 0` turns it off.
- **Vines, logs and rubble come a little every frame** (`UProcDressSubsystem`, 4 ms, up to 12 ms in slow frames: `ProcDress.StepMs`), nearest first,
  for the tile ahead and for the one just walked onto. All at once they took 1.8 s, twice at each line (world's trial, 2027-01-02). Their picture from before
  stays until the new ones all stand. Plant models that aren't in memory yet load in the background meanwhile.
- Weather and ambient sound go on.
- **What still gets made again at the line:** the next map's buildings, water, roads, loose things and about
  45 small systems. That is the hitch to measure: smoke `joinedwalk` runs over the line and back, notes the longest frame beside the usual one and the three longest of each whole phase,
  and the log names what took it. Move the worst ones to "made ahead" next, not all of them.

**PC session (short):** `joinedwalk`, then `othermap`, `horizon`, `world`, `devtravel`, `saves`. Look at the two pictures of `joinedwalk`.

## Limits

- People over the line show their body, clothes, weapon and mount, but not blood, wetness, tracks, tools of their work, gliders or their shots, and can't be
  clicked or aimed at on screen until you are on the same map. Loose things on the ground over there (crops in a pile, litter) aren't drawn.
- A town drawn ahead is a still picture: its doors don't open until you are on its tile. Its water is the horizon's until then.
- A vehicle that crosses gets a new model at the line (people and animals keep theirs).
- Sounds and effects of the colony's own fights are placed as if they were on the map you are on.
- The wet ground's puddle map covers only the map you are on.
- Colonists cross on foot by themselves; they don't ride or drive across unless the player does, and take no train by themselves.
- Orders across several tiles go straight; a route by tile, then a path in each, is still to do.
- The land follows the world map all the way round (tested on every seventh tile). A tile's own water table is its lowest water; rivers above it stand a fixed depth over their bed.
- Railways climb at most 4 % and highways 6 %; the land has a valley where they go through hills (`railway.md` "Slopes").
- Thalassa's districts fill their whole tiles (1,000 m): two of them touch along the side, and a boulevard runs on the line (`city-seams.md`).
- 500 m tiles need a 500 m home map, or a home that covers four tiles.

## Try it

`./build/simrun --joined-walk --png joined.png` (the walk, about 30 s), `--joined` (all the costs, about 2 minutes), tests in `JoinedWorldTests.cpp`.
