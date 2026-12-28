# Terrain, roofs and plants on screen

Code: `game/Source/Rim3D/TerrainSubsystem.*`, `TerrainDraw.h`. Smoke test: `world`
(`tools/smoke.ps1 -Test world`). Task U3. Unreal side only; the sim is untouched except that
plant defs got a `visual` field and `USimSubsystem` counts how often the sim is replaced.

## What it is

`UTerrainSubsystem` (one per game world) draws what the sim says about the ground. It starts by
itself whenever a sim exists and rebuilds everything when the sim is replaced (a new start or a
load, `USimSubsystem::GetSimGeneration`). One actor holds, for each 32 m chunk of the map:

- a **procedural mesh** with two sections: the ground and rock (section 0) and the roofs (section 1);
- **instanced plant meshes**, one component per plant kind that grows in the chunk.

A 1 km map is 32 x 32 chunks. Chunks are separate components so that mining a cell rebuilds one
chunk and not the whole map.

## The ground

The sim's ground is a smooth curve over the cell corners (`Map::landHeight`, [smooth-ground.md](smooth-ground.md)); the mesh follows it,
in finer steps near the camera, so pawns, items and plants standing at `Map::heightAt` stand on the mesh.

**The terrain material (A2).** `M_Terrain` blends four PBR texture layers (grass, sand, gravel, rock) and water. The
mesh carries the mix in each vertex: the vertex colour is a tint (0.5 is neutral, so up to 2x), UV 1 is the
sand and rock weights and UV 2 the gravel and water weights (the rest is grass). A vertex's weights are the
average of the up to four non-rock cells around it, so the ground blends over about a metre where the type
changes. Soil's tint follows the fertility the plants use (dry, soil, rich) and its low-fertility end mixes in
some gravel; rough stone (mined floor) is gravel; rock blocks are the rock layer, a little lighter or darker
block by block, with their sides in shade. The material itself:

- textures are placed by **world position**, not by the mesh's UVs, so chunks line up and a block's sides are not
  stretched. Ground layers are seen from above; the rock layer is triplanar (three views blended by the normal);
- **steep ground turns into rock** (`slope.rockFrom` 0.84 and `rockFull` 0.62 in `assets/terrain_textures.json`:
  the up-facing part of the vertex normal), so hillsides are bare;
- big soft patches of lighter and darker break up the textures' repeat; each texture's normal map bumps the
  surface's own normal (made in world space, the material has "tangent space normal" off);
- solid colours (the built, thin roof) use the same material, with the vertex colour's alpha set to 1;
- a `Wetness` input (0 to 1, since U13) darkens the ground (x0.55) and makes it shinier (roughness x0.3) in the rain;
  the terrain subsystem keeps one dynamic instance of the material for all chunks and `SetGroundWetness` sets it
  ([sky.md](sky.md)). Old generated materials without the input still work; the ground just does not get wet.

**Mud, puddles and tracks** (2026-12-20): a fifth, scanned mud layer with a height map, puddles that fill and dry and
tracks worn by walking come from a per-cell state texture: [ground-surface.md](ground-surface.md).

The textures are free CC0 ones from Poly Haven and ambientCG, listed in `assets/terrain_textures.json`
(`forrest_ground_01`, `coast_sand_01`, `gravel_embedded_concrete`, `rock_face_03`, 1k, with how many metres one
repeat covers and a roughness). Neither the textures nor the generated material are in Git
(`assets/manifest.json` has the same lines); to make them:

```
python tools/terrain_textures.py
"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" game\Rim3D.uproject -run=TerrainMaterials -unattended -nosplash -AllowCommandletRendering
```

**To swap in other textures (Megascans, say):** set the layer's `"source"` to `"local"` in the JSON, put
`<layer>_color.jpg` (or `.png`) and `<layer>_normal.jpg` (DirectX style normals) in
`game/Content/ThirdParty/TerrainTextures/`, change `tileMetres` and `roughness` to suit, and run the commandlet
again. Nothing in the game changes. Without the generated material (a fresh checkout, CI) the terrain is drawn as
before, flat vertex colours with the engine's `VertexColorMaterial`; `Terrain.Textured 0` does the same on purpose
(read when the terrain is built, so set it at start:
`tools/smoke.ps1 -Test world -ExtraArgs '-ini:Engine:[SystemSettings]:Terrain.Textured=0'`).

Cost (RTX 5080, 888 x 500): about 15 texture reads a pixel; the `world` smoke test's GPU time is 1.5 to 5 ms
with it and without it; the mesh got two more UV sets (8 bytes a vertex each).

Not done: a side-by-side with an Unreal Landscape. A fair one needs a Landscape layer blend and Megascans; the
screenshots handed to sneed with A2 are before (flat) and after (textured) on our own terrain.

**Rock stands on the ground as a solid block**, `TerrainDraw::RockHeightM` (4 m) tall, a flat top
that follows the ground height and sides wherever the neighbour is not rock. The sim keeps no rock
height (its ground height under rock is the hillside itself), so the block is only the picture; the
sim's cover and sight already treat rock as the tallest obstacle. **Mining** turns the cell into
rough stone at ground level: the block goes, the tunnel's walls are the sides of the blocks around
it. The CellMined event rebuilds the chunk and the chunks of the four neighbouring cells (their
blocks grow or lose a side).

Picking and the overseer camera know about the blocks (`TerrainDraw::SurfaceBonusCm`): a click
on top of a rock block picks the rock cell, and the camera does not dip into a block or into the
mountain's roof.

## Roofs

Section 1 of each chunk. Two kinds, both drawn as a slab seen from above and below:

- **Thick** (`Map::roof == Thick` over a cell that is no longer rock): the mountain's roof over mined
  rock, level with the top of the rock blocks, so a mined tunnel is closed from above.
- **Thin** (the snapshot's `roofCells`): the roof C5 puts over enclosed rooms, `RoofHeightM` (3 m)
  above the ground. `Snapshot::roofChanges` says when the set changed; the terrain compares it with
  its own copy and rebuilds only the chunks whose cells differ.

**Roofs are hidden while the overseer view is the one in use** (so the colony can be managed from
above) and shown in any other view (direct mode, first person). `Terrain.Roofs` overrides it:
-1 automatic (the default), 0 hidden, 1 shown.

## Plants

Read straight from `sim.plants()`, not from the snapshot (docs/design/plants.md said U3 would
decide). A full copy of 119,000 plants each step would be wasteful, and plants change slowly, so:

- A plant's look is its def's `visual` (below). Each plant kind gets one static mesh made when the
  sim starts (cones, cylinders and low spheres with their colours baked into the vertices, lit by
  the shared `VertexColorMaterial`). A def with `visual.mesh` (an asset path, made by A1: `building-draw.md`) uses that
  mesh instead.
- Each plant is one instance. Where it stands in its cell, which way round it faces and a few
  percent of size come from a hash of the cell, so a forest isn't a grid; none of it is sim state.
- A plant is drawn at one of six sizes between a sprout (20%) and fully grown. A chunk's plants are
  rebuilt when one of them steps to another size, dies, is felled, picked or built over.
- How a chunk finds out: the sim's `PlantRemoved` and `PlantHarvested` events mark it at once;
  everything else (growth, death, a building going up, a plant placed by a dev tool) is found by a
  scan that works out a signature of each chunk's plants, `Terrain.PlantScan` (24) chunks a frame,
  so a 1 km map is covered in about 45 frames. The scan costs about the same whether or not
  anything changed and needs no events.
- Grass and flowers have a cull distance (90 m for grass), so a hundred thousand tufts are never
  all drawn. Trees are drawn out to 1.5 km. Anything under 1.5 m tall casts no shadow.

### Real plant meshes and the ground cover (L2, 2026-11-15)

Since the look pass L2 the tropical plants are Megascans meshes from Epic's free Electric Dreams sample, copied into
`game/Content/Megascans/` with their `/Game` paths unchanged by `tools/electric_dreams.ps1` (not in Git; a fresh clone
draws the old shapes until it is run). A plant def lists several meshes in `visual.meshes`; the cell's hash picks one,
so a field of grass or a jungle understorey is not one plant copied. Each mesh is scaled so it stands `visual.fitHeight`
metres tall when fully grown (times `visual.scale` and the matching `visual.meshScales` entry). Every mesh is its own
instance kind, so a chunk holds one component per mesh in use: keep the lists short (four to eight).

| Def | Meshes (Electric Dreams) | Height |
| --- | --- | --- |
| Plant_Grass, Plant_TallGrass | Kikuyu grass, 4 each | 0.35 m, 0.8 m |
| Plant_Bush | jungle ginger, taro, arrowhead plant, Boston fern, bird of paradise | 1.1 m |
| Plant_Brambles | fern, silver lady fern | 0.6 m |
| Plant_Dandelion | white windflower | 0.3 m |
| Plant_Moss | moss clumps | 0.1 m |
| Plant_TreePalm | Alexandra palm | 6 m |
| Plant_Bamboo | cane palm | 5 m |
| Plant_TreeTeak | Poly Haven island trees 01 and 02 (L6) | 8 m |
| Plant_TreeCecropia | Poly Haven small tree 02, jacaranda (L6) | 7 m |

**Trees (L6, 2026-11-15)**: `tools/tree_art.py` downloads the Poly Haven trees in `assets/tree_art.json`; the `TreeArt`
commandlet imports each whole (one mesh, Nanite on with foliage keeping its area, full textures) into
`/Game/Rim3D/Generated/Trees/`. The `FoliageMaterials` commandlet (run after it) gives every tree slot an instance of
`M_FoliageTex` (the plant master for ordinary, non-virtual textures): leaves and branch cards masked, bark solid, all of a
tree swaying alike. The glTF import's own materials drew the leaves black.

**Rocks (L6)**: open soil, sand or rough stone beside rock gets a boulder or mossy stone now and then (`data/look.json`
`"rockScatter"`: chance per cell, more with more rock neighbours; each scaled to `size` metres across; Poly Haven's
mossy rock sets and boulder, imported by `TreeArt`, which keeps a set's pieces as separate meshes). Like the ground cover
they are cosmetic, rebuilt with the chunk, and never on built cells. The terrain material puts moss (the soil layer) on
the flat tops of rock blocks (`assets/terrain_textures.json` `slope.rockMoss`), so cliffs are green on top and bare on
the sides.

**Wind**: the Megascans foliage materials sway by world position offset. `visual.windDistance` (metres) is how far
out a kind keeps moving (`SetWorldPositionOffsetDisableDistance`); past it the leaves hold still and cost nothing.
`Terrain.WindDistance` scales every kind's distance (0 turns plant wind off), read when the terrain is built.

**No plant without its picture**: only plants built from simple shapes get `M_PlantShapes` (it draws vertex colours, and a
model has none, so it comes out white). When the terrain loads its plants, `UTerrainSubsystem::CheckPlantPictures` lists every
plant and rock material that would be drawn without a colour picture (`FTerrainStats::PlainPlants`, an error in the log), and
every smoke test with a map fails on that list. A bought plant whose own material names its picture otherwise is only a
warning.

**The ground cover** (`data/look.json` `"groundCover"`) is cosmetic and never a sim plant: low leafy tufts, clover and
dead leaves on open soil with fertility at least `minFertility`. Each cell tries `perCell` times; a try succeeds with
`chancePoor` at the lowest fertility up to `chanceRich` on rich soil, times `underPlants` where a sim plant grows. None
on built or levelled cells, under any building, or inside a roofed room; a chunk's cover is rebuilt with its plants and
whenever its ground is. It is drawn out to `cullDistance` (45 m) and casts no shadow. `Terrain.GroundCover` (0 to 1,
read at build) thins it for slower PCs, times the graphics option `Gfx.GroundCover` (Off 0, Low half, High all); changing
either rebuilds the terrain.

### The `visual` field of a plant def

```json
"visual": {
  "stem":  { "shape": "cylinder", "radius": 0.28, "height": 2.6, "color": [0.30, 0.20, 0.12] },
  "crown": { "shape": "sphere", "radius": 2.1, "height": 3.4, "lift": 1.8, "color": [0.16, 0.34, 0.12] },
  "cullDistance": 1500
}
```

`shape` is `cylinder`, `cone` or `sphere`; `radius`, `height` and `lift` (how far the part's bottom
is above the ground) are in metres at full growth; `color` is red, green, blue from 0 to 1. Both
`stem` and `crown` are optional; a plant with neither gets a small green cone so it still shows.
`cullDistance` is in metres (0: never culled), `scale` and `jitter` (0.15) change the size.
`mesh` is an asset path (A1's meshes, `building-draw.md`); if it does not load, the shapes are used.

## Upscalers (DLSS and later)

Everything here uses Unreal's ordinary mesh and material path: static meshes, procedural meshes and
instanced meshes with a normal lit material, no custom render passes, no screen-space tricks, no
materials that move vertices without motion vectors. That keeps NVIDIA's DLSS plugin (and later
upscalers) possible to switch on. Later art tasks should keep to it: no world-position-offset
animation without a velocity, no dithered fake transparency drawn as noise (the cull-distance fade of
grass is the one dither in use, and it is ordinary).

## Console and numbers

- `Terrain.Enable` 1 or 0, `Terrain.Roofs` -1, 0 or 1, `Terrain.PlantScan` chunks a frame.
- `TerrainDraw.h`: `RockHeightM` 4, `RoofHeightM` 3 (walls are drawn that tall, [building-draw.md](building-draw.md)), `ChunkCells` 32.
- `UTerrainSubsystem::GetStats()` says what is drawn and what rebuilds cost; the smoke test writes
  them to its notes.

## Not here yet

Megascans materials and slope blending (A2); terrain defs replacing the four placeholder terrain
types (the colours and fertility change when they do); water as a surface rather than a coloured
floor; shadows of roofs on the floor below (there is no light model for interiors yet); fire, snow
and weather; collision (nothing uses Unreal collision, picking reads the sim).
