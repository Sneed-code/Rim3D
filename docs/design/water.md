# Water

sneed (2026-11-16): water and swimming are part of the game, and should look and behave like real
water, not a flat coloured floor that bodies clip through. Rivers flow, bodies wade and swim, and the
water reacts to them. It must stay light on the PC.

Moving water (floods, burst tanks and pools, a river let in through a dug bank, water on upper floors) is its own
layer over this one: [flood.md](flood.md).

The sim decides where water is, how deep, how fast it flows and what it does to bodies. Unreal draws
a surface from that and makes it react to what moves in it. Nothing in the drawing changes the game.

## Sim (built, cloud)

Code: `Map::waterSurface`, `Map::waterDepthAt`, `Map::flowAt` (`Map.h`), `Water.h`/`Water.cpp`, the
movement in `Movement.cpp` and `MovementSystem.cpp`. Tests: `Tests/WaterTests.cpp`.

**One water table.** Every lake, river and shallow rim on a generated map has its surface at one height,
the water table: 22% of the top height, 13.2 m (the old line between water and land, so no cell
changed). A cell's depth is the table minus the ground under the point (the same corner heights the
terrain mesh is drawn from). Lake rims run 0 to 1.5 m deep, deep lake water deeper.

**Rivers** (`carveRivers`) were changed so the water table fits them: the shallows' bed rises from 12 m at
the channel's edge to 0.25 m under the surface at the shore, the deep channel stays at 10.2 m (3 m of
water), and the banks slope down to 0.15 m above the surface instead of to 12 m, so no dry ground lies
below the water's level (a dry pit beside a river would show a wall of water). A ford is waist to chest
deep in the middle. Terrain is unchanged; heights on maps of 192 m and up changed.

**Flow.** Each river cell has a current along the river's course (its direction from the seed, turned by
the bends of its middle line): 1.0 m/s in the middle, 0.35 m/s at the edge of the shallows (ours: a
lowland tropical river; real seconds at 1x, so a thirtieth of that a step, against a man's walk of 4.6 m/s). Lakes and marsh are still. Flow is made from the seed with the map and not saved
(like geysers). `Map::setFlow` sets it by hand for tests.

**Marsh** has a 0.1 m film of standing water over its ground (ankle-deep for a person). Mud has none.
Water put down by hand (tests, flat maps), or anywhere above the table, stands 2.5 m (deep) or 0.5 m
(shallow) over its own ground.

**Bodies.** How deep water is for a pawn depends on its height (`Sim::bodyHeightM`: a person 1.80 m times
their looks' height, an animal 0.9 m times the square root of its body size, ours). By depth as a share
of that height (`WaterBand`):

| Band | Depth | Speed | Current carries |
|---|---|---|---|
| Dry | under 3% | the ground's | none |
| Ankle | 3% to 30% | water cells: RimWorld's shallow water 30; marsh and mud keep their 14 | none |
| Waist | 30% to 60% | RimWorld's shallow water 30 (30% of a walk) | 25% |
| Chest | 60% to 80% | RimWorld's chest-deep moving water 42 (24%) | 50% |
| Swimming | 80% and over | 20% of a walk (about 0.9 m/s for a man), slope ignored | all |

The current adds to or takes from a wader's or swimmer's pace along its heading (never below a quarter of
it, and the current alone never takes it below 6% of the pace on dry level ground), so walking downstream is quicker than up. Water at least 0.3 m deep puts out a burning body.

**Swimming.** Deep water still can't be walked, and the pathfinder still never plans through it, so other
pawns wade rivers at the shallows and fords but don't swim across. **The player's colonist can swim**:
`DirectMoveCommand` counts deep water as open (`swimmerFitsAt`). A swimmer can't roll, shoot or fight
(the commands fail). A pawn in deep water that isn't controlled (let go mid-swim) swims for the nearest
walkable cell within 24 m, carried by the current, and walks on from there.

**Snapshot.** `ThingView::waterDepth` (metres over the ground at the pawn's feet; the surface is
`z + waterDepth`) and `ThingView::swimming`. Unreal reads `Map::waterSurface`, `Map::waterTable` and
`Map::flowAt` to build and animate the surface.

## Unreal, W1 as built (PC, 2026-11-17)

- `USimWaterSubsystem` (`SimWaterSubsystem.h/.cpp`; the engine's Water plugin owns the name `WaterSubsystem`) builds a
  surface mesh per 32 m chunk over every Water and ShallowWater cell with a surface, plus **two cells of margin** under
  the bank. A vertex stands at the cell's `waterSurface`; on the margin's outer edge it dives 0.15 m under the ground (a
  skirt), so the surface is always cut by the bank and never ends in the air. UV 0 is the map position in metres, UV 1 the
  flow (m/s), UV 2.x the depth over the ground (negative under the bank). Marsh is left to the terrain material. A few
  chunks a frame (`Water.ChunksPerFrame`, 4) are hashed and remade when their open water changed (a moisture pump).
  `GetStats()`: chunks, triangles, vertices, full build and rebuild ms. Seed 42, 512 m rainforest: 31 chunks, 16,626
  triangles, built in 25 ms.
- `M_Water` from the **WaterArt commandlet** (`-run=WaterArt`, needs the terrain's `T_water_normal`, so run
  TerrainMaterials first): Single Layer Water; absorption (0.9, 0.6, 1.6)/m and scattering (0.05, 0.06, 0.035)/m (ours,
  murky green-brown, nearly clear in the first 20 to 30 cm); two ripple normal layers (3.2 m and 1.3 m, the second turned
  a quarter) advected along the flow with the two-phase flow-map blend (4 s cycle), a slow wind drift on still water,
  ripples stronger with speed; foam from the vertex depth at the shore (under 0.2 m) and where flow is over 0.7 m/s,
  through the Opacity pin; refraction 1.33; reflections from Lumen. All numbers are material parameters.
- The terrain paints Water/ShallowWater cells as a **wet bed** (dark mud and gravel, wet sand in the shallows) while the
  surface is drawn; `Water.Enable 0` (or no `M_Water`) brings back the old opaque water colour.
- **Bodies (W4 minimum):** `WaterDraw.h`: a swimming pawn or animal is drawn floating, its feet 80% of its body height
  (`Sim::bodyHeightM`) under the surface, eased in and out; the protagonist's camera follows the floating body. Not yet
  seen in a smoke test (compiled only).
- Cost (smoke test `water`, 1080p offscreen, river scene): GPU 5.2 ms without the surface, 5.5 ms with it (+0.3 ms);
  render thread +0.3 ms; game thread unchanged.
- Left: the water still reads a little flat and opaque from above (tune absorption/ripple strength in play); the
  shoreline follows the cell-sized bed heights, so diagonal banks show small steps; the seed-42 512 m map has no still
  lake (776 still cells, all lake rims), so the `lake` shots show the river; cover leaves on the shallows are the terrain's.

## Unreal, W1 tuning and W2 so far (PC, 2026-11-17)

- **The murk was 100 times too strong.** Unreal's Single Layer Water measures the depth behind the surface in
  centimetres, so absorption and scattering per metre must be scaled by 0.01; `M_Water` now does that inside the material
  and its `Absorption` (1.1, 0.8, 2.0) and `Scattering` (0.08, 0.1, 0.06) parameters stay per metre (ours: the bed shows
  through the first 30 to 50 cm, gone by about 1.5 m). Shots `river_tuned`, `river_tuned_above`, `shallows_tuned` in
  `OneDrive\Documents\Rimworld3D\water`.
- **Shoreline:** UV 2.x is now the water's true depth before the skirt (it runs smoothly through the bank's line), the shore
  foam is a broken froth between 3 and 15 cm deep that fades on both sides, and ripples calm in the last 30 cm. No more
  white outline or cell-sized steps in it. The wet bed is a little lighter (terrain tints 0.52 / 0.72).
- **Ripples:** a third, fine normal layer (0.45 m), strength 2.0, roughness 0.02. `RippleUnpack` (1) is the texture's
  * 2 - 1 decode; set to 0 the water goes flat (shot `river_unpack`), so the decode is right and the swamp normal texture is
  simply weak. Ripples read a little now; a stronger ripple texture is still left. The bodies' waves (W2) show clearly.
- **Tuning from the console:** `Water.Param Name V` or `Water.Param Name R G B` sets any `M_Water` parameter on a dynamic
  instance (kept across rebuilds), e.g. `Water.Param Absorption 1.1 0.8 2.0`.
- **W2 (works, checked 2026-11-17):** `USimWaterSubsystem` runs a wave equation on three 256 x 256 half-float
  render targets in turn over 64 m round the camera (25 cm a texel, moved in whole texels), one step a frame drawn with
  `M_WaterWaveStep` (WaterArt commandlet): ripple speed 0.8 m/s, fading to a third in 1.2 s, kept to open water by a mask
  of the map's water cells. The 16 bodies nearest the camera with water over 5 cm push a soft dip sized by their height,
  harder with speed (a moving body leaves a wake), a faint bob when still, one strong push when they come into the water.
  `M_Water` adds the field's slope to its ripples. Console `Water.Ripples 0/1`, `Water.RipplePush`,
  `Water.RippleMask`. The first runs wrote nothing: a material's emissive is kept at 0 or more, so the field is now stored
  as (above 0, below 0) in red and green. With that the wader leaves rings and a wake that reflect the bank (shot
  `river_wake.png`); the field reaches |h| 0.84, so `WaveStrength` is 3. Smoke test: a drafted colonist wades between
  two cells 1 m deep and the controlled one swims circles in 3 m (both checked), then the field is read back.
- Cost so far (1080p offscreen, river with the two bodies): GPU 6.1 ms with the surface and wave step, 6.1 ms with
  `Water.Ripples 0`, 5.6 ms with `Water.Enable 0`.
- Left: a stronger ripple texture, W3 splashes, W4 swim animation and the underwater view. The Mixamo clips for W4 are on
  the PC (not in Git): `assets/raw/mixamo/Treading Water.fbx` and `Swimming.fbx` (FBX, without skin, 30 fps, Swimming in
  place), to retarget like the other clips.

## Unreal (planned, PC)

How real water is done in today's games, and what we do. A true 3D fluid simulation (every litre of water
simulated, as in film) costs 5 to 20 ms a frame for a tank a few metres across, so no game does it for
lakes and rivers. Instead, a few cheap layers together look and behave real:

1. **The surface (W1).** A mesh at the water's height over every wet cell (32 m chunks, like the
   terrain), drawn with Unreal's Single Layer Water shading: light is absorbed and scattered by depth
   (clear at the edge, murky green-brown in the deep middle, as tropical water is), the ground shows
   through and bends (refraction), and the sky and trees reflect (Lumen, or the ray tracing already on).
   Ripples are normal maps that move with each cell's flow vector (a flow map, blended in two phases so
   it never stretches), faster and rougher where the river runs fast, with foam at the shore and in
   fast water. Banks get a wet band just above the surface. Marsh becomes wet ground with puddles in the
   terrain material. We use the shading of Unreal's Water plugin, not its water bodies: those are built
   around the Landscape and splines, and our ground is our own mesh made from the sim.
2. **The water reacts (W2).** A small simulation of waves (a wave equation in a 256 by 256 texture that
   follows the camera over about 64 m) runs on the graphics card. Every body in the water pushes it each
   frame, by its size and speed: a swimmer leaves a V-shaped wake, a wader rings that spread and bounce,
   a thing dropped in a splash ring. The surface reads it for its ripples (and, close up, a little real
   height). This is what makes bodies and water touch instead of clip.
3. **Splashes and wet bodies (W3).** Niagara spray and droplets when a body jumps or falls in, at each
   step in the shallows, at each swim stroke and where a bullet hits water; the sounds (`Step_Water`) by
   depth. Skin and clothes darken and shine when wet and dry over a minute or so; drips as a body
   climbs out.
4. **Swimming bodies (W4).** Treading water and a swim stroke (from the Mixamo packs), the body floating
   with its shoulders at the surface and bobbing gently; wading slows the hips and swings the arms
   higher. In first person, an underwater look (fog, colour lost with depth, light patterns) when the eye
   goes under.
5. **Floating things (W5).** Once the loose-props physics from the animation work is in: light props
   float and drift with the flow (a few sample points per prop read our surface height and current).

**Cost on the PC.** About 1 to 1.5 ms a frame together at 1440p on the RTX 5080: the surface is one
material over a few chunks, the wave texture is tiny, splashes live a second. Only water near the camera
gets the wave simulation and splashes; far water keeps its flowing ripples. A Water quality setting
(Low: no wave simulation, simpler reflections) goes in the graphics options.

## Caustics: light ripples on the bed (sneed 2026-12-31)

sneed: "caustics should be its own setting to test it on its own though not low". Settings, Graphics: "Light ripples on the floor of pools and shallow water" and
how strong (`Look.Caustics`, `Look.CausticStrength` in percent). No quality preset touches them.

- **The light is real**: `CausticBake.h` lights a small sea of water waves (1.7 m, repeats after 6.4 s) from above and counts where the light comes down, .25, .8 and
  2 m deep. The commandlet `WaterArt` stores it as `T_Caustics` (128 x 128 x 128, red, green, blue = the three depths, 8 MB). Deeper water has the sharper net.
- **On the floor, not on the surface**: M_Water multiplies what lies under it (`ColorScaleBehindWater`) by the light at the spot where the bent view meets the bed, so
  it falls on people and steps in the water too, and shade stays shade. Two layers take turns in patches, so the repeating isn't seen. One lookup of each per pixel,
  only within 45 m (`CausticNear`); nothing at all when off.
- **Fades**: thinner than .2 m, deeper than about 3 m, in fast water, under cloud and a low sun; under a roof 45% (`CausticIndoors`), since only windows and lamps
  light it. The roof is vertex green (white: open sky), written when a chunk of water is built.
- Known limits: on a pool's walls the net is the floor's, seen through the wall; a roof built over an open pool shows once that water is next remade. Waterfalls,
  the far sea and the deck's sea don't have it.
- Look at it without the game: `tools/water/caustics.cpp` and `tools/water/film.py`. Smoke `pool` takes a picture with it off and one with it on.

## Not yet

- Other pawns swimming across deep water (needs the pathfinder to know terrain costs, movement.md).
- Drowning, and downed pawns in deep water.
- Things that fall in drifting in the sim, fishing, waterfalls and rapids (the table is flat; a river
  over 1 km would fall about a metre, too little to see).
- The current pushing a swimmer sideways in the sim (it speeds or slows it along its way only); the
  player's colonist will drift in Unreal (W4) and the sim accepts its moves.
- Watermills stand on rivers that come from the world map (new planets); rivers of older worlds are still not marked as moving water.
- Body motion and deep water (body-motion.md, merged after this): a clip's travel is swept with the walker's
  check (`BodyMotionSystem::fits` uses `pawnFitsAt`), so a roll, lunge or knock stops at the edge of deep water and
  moves a swimmer nowhere. Nobody is trapped (the player's swimmer still moves by `DirectMoveCommand`), but a body
  can't be knocked into the river yet. Whether it should is for the body-motion work and sneed to decide.
