# Swimming and swimming pools (sneed 2026-12-24)

"Can we add swimming and swimming pools (and these can be done indoors too or with glass houses) again as a form of recreation."

## Pools

- **Swimming pool** (`PoolBasin`, Recreation tab): dragged out like a floor, any size and shape, 5 blocks a cell. Cells that touch
  are one pool. In the open, in a room or in a glass house. Needs level ground, no rock or water.
- 6 m or longer it slopes: 1.1 m at the shallow end with steps, 2.3 m at the deep end with a ladder. Shorter ones are 1.2 m.
- **Water** is the game's own (flood.md). Aim an open pipe valve at the pool and it fills by itself and stops when full; or haulers
  carry it from a river or lake within 60 m (work type `FillPools`). Rain and drying work as anywhere. Water ends at the edge.
- Its panel says how full and deep it is, and has: carry water by hand or not, deep end at the other side, empty it.
- Walkers go round (each pool cell costs 12 m extra), but nothing is trapped: a body in the water can always get out.
- The old `SwimmingPool` (a tub that brings its own water) is now called "above-ground pool"; swimming works there too.

## Swimming

- Recreation kind `Swimming`, for pools (joy factor 1.2) and for calm natural water at least 1.2 m deep off a dry bank (lakes, the
  sea; not a river running faster than 0.5 m/s). By day in natural water, at any hour in pools. Not below 16 C.
- A swimmer changes into swimwear at the edge, goes in at the steps or ladder, swims lengths in different strokes, rests, treads
  water where it is deep, and gets out. Up to one swimmer to 4 cells; they keep apart. Drafting ends it at once.
- **Good for**: recreation, the thought `Swam`, cooling (water caps the felt heat at 26 C, and a swim is worth 1.3 as much above
  30 C), a little exercise (3 % faster on its feet for a day).
- The player's own colonist swims as before (water.md), now with real strokes: breaststroke, crawl when sprinting, treading water
  when still.
- `Sim::pawnSwimming` answers "is this pawn swimming" (not `waterContactAt`).

## The motions

Five loops from Carnegie Mellon's free recordings (crawl, breaststroke, backstroke, butterfly, treading water) and one recorded for
the game: floating on the back (`FloatOnBack`, turned and lifted to where the strokes lie: `SwimBackFloat`).
`tools/swim/swim_clips.py` cuts one or two whole strokes, closes the loop and takes out the bench the swimmers lay on. In
`MotionTakes`/`Motions` they are named by the sim's stroke (`when`); the sim gives a swimming pawn its motion each step
(`SimMotions.cpp`). All pass `tools/clipping/check.py` on seven bodies.

Drawn height: lying strokes hold the hips 13 cm under the surface, upright ones the shoulders at it (`WaterDraw.h`). The step over a
pool's edge is eased out.

Treading is made from the breaststroke's kick. **Still to record**: playing in the water, real treading.

## In and out

Four more moves, put together from recordings (people climbing out of a pit and on a ladder, somebody sitting on an edge) by
`tools/pools/pool_clips.py`: `PoolSitIn` (sits down on the edge, dangles the feet, slips in), `PoolPullOut` (hands on the edge, a knee, up),
`PoolLadderIn`, `PoolLadderOut`. Each clip is laid against the pool the game builds: its origin stands under the edge.

- **Which one**: by the ladder's cell the ladder, by the steps the steps (waded as before), anywhere else over the edge. The rails
  stand half a metre apart: somebody very broad uses the edge there (`poolmove::ladderFits`). Getting out, the steps and the ladder are
  worth a little way. One at a time at each place. In lakes and in pools standing on the ground: waded, as before.
- **The sim plays them** (`PoolSystem::playMove`): half a second to turn and take hold, then the clip by the sim's own clock; the pawn
  is carried from one side of the edge to the other while the clip's body goes over. Saved mid-move.
- **Hands and feet belong somewhere, by rule** (`PoolMoves.h`): the tool also writes `data/defs/PoolMoves`, where each wrist and ankle
  belongs every tenth of a second, measured from the pool's own edge, rails and treads. The body is scaled about the edge; the ladder
  is one size for all, so hands and feet are brought to it. The hands go up the
  rail where shoulder and forearm want them (`up_the_rail`), the elbow behind the fingers. A hand lets go of what it can't reach, a
  wrist bends only so far, the heel of
  the hand comes up before fingers go into the stone, a thick seat sits higher.
- Drawn by `PlaceOverPoolEdge` and `HoldPoolEdge` (`PawnActor.cpp`), hands by the arm solver, feet by `FMakeHumanFeetNode`.
- **Checked** on seven bodies, small to very heavy: `tools/pools/check_moves.py` (against stone, wall and ladder) and
  `tools/clipping/check.py` (against the body itself).

    python3 tools/pools/pool_clips.py <Mocap/clean> <out>      all four again, and data/defs/PoolMoves
    PAIR_WORK=<work> python3 tools/pools/check_moves.py

## Swimwear

A one-piece suit for women, trunks for men (`tools/pools/swimwear.py`), made on every body by a rule, like the harpies' scraps: the
skin's own surface cut along smooth lines, smoothed so nothing shows through, on its own sheet of knitted cloth. It is a look only:
nobody owns, makes or loses it. `ThingView::swimwear` switches the pawn's drawn clothes to the cuts named in `PoolRules`
(`visual.cuts`), in one of eight colours the pawn keeps; the gun is left with the clothes.

    python3 tools/pools/swimwear.py measure     where the lines run -> swimwear_cut.json (in Git)
    python3 tools/pools/swimwear.py paint <out> the sheets -> assets/raw/pools (not in Git)

## Models

`UPoolSubsystem` draws the tiled bottom and walls from the sim's floor (`Map::poolFloor`), with a dark mosaic band under the edge and
lane lines in pools of 8 x 3 m and more. Round it, laid by rule: edge stones (three variants, cut ones and corners), steps with a
rail, ladder, skimmer, inlet and drain. `UTerrainSubsystem` leaves the ground out there; `USimWaterSubsystem` draws pool water as its
own section, clear and slightly blue. Plans and frames are `UBuildingSubsystem`'s (`visual.builtBy`).

    python3 tools/pools/fetch_scans.py <sources>                CC0 scans (Poly Haven, ambientCG)
    python3 tools/pools/make_textures.py <sources> <tex>        tile, mosaic, stone, steel, rubber (2 m sheets)
    python3 tools/robotics/make_textures.py <sources> <tex> RF_Concrete RF_Dark
    python3 tools/pools/look.py ...                             previews
    python3 -I tools/pools/export_pools.py <tex> <Rim3D_Codex>  GLBs, PL_Textures, entries in assets/codex_art.json

Smoke test `pool`: one pool outside, one in a room, six people who want a swim.

## Code

`Pools.h` / `Pools.cpp` (shape, water, swimmers' next move), `PoolJobs.cpp` (carrying water, the swim job), `Rules/PoolRules.json`,
`Tests/PoolTests.cpp`. Pools live on their cells' `PoolPart` (saved); everything else is worked out from the buildings.

Light ripples on the floor: [water.md](water.md), "Caustics".

## Known limits

- Carrying water shows no bucket yet. No pool lamps. Children, animals and mechs don't swim for fun. Nobody drowns.
- Changing clothes is instant.
