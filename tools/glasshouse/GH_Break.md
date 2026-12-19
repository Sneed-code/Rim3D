# GH_Break: breaking glass + the irrigation unit  [Codex Astra 6.3, HIGH]

Run name `GH_Break`. Material prefix `GH_B_` (e.g. `GH_B_Glass` for shard surfaces: clear glass, keep the colour
neutral, the game swaps in its own glass shader by name; `GH_B_GlassEdge` for fracture faces of glass: the white-grey
conchoidal broken edge of 30 mm float glass with hackle marks; `GH_B_Steel`, `GH_B_Tank`, `GH_B_Pump`, `GH_B_Hose`,
`GH_B_Inside`). Another run makes the frame and the glass textures; you make what BREAKS and the irrigation machine.

## A. Shatter sets (the glass, 30 mm thick, breaking realistically)
The game breaks a pane by swapping it for one of your pre-fractured panes, scaled to the pane's size (0.4x to 1.6x in
X and Z, thickness never scaled), and gives each shard physics. Real 30 mm annealed float glass hit by a bullet or a
blow breaks with radial cracks from the impact point and concentric rings, into long dagger shards near the impact and
big slabs at the edges; a heavy blast breaks it into many smaller shards. Model it like that (crack pattern first,
then cut real 30 mm thick shards with slightly curved, hackled fracture faces, a crushed white cone at the impact
point), NOT Voronoi cells.
Each set: a 1.0 x 0.03 x 1.0 m pane (X across, Y thickness, Z up, origin at the pane centre) as `Pane` plus its chunks
`Pane__C01...` (the shards, origin at each shard's centre of mass) that rebuild it exactly.
| set | shards | the break |
|---|---|---|
| `Shatter_Bullet_A`, `_B` | 18-30 | bullet impact off-centre (A at (0.2, 0.15), B at (-0.3, -0.25)): radial daggers + two rings |
| `Shatter_Blunt_A`, `_B` | 25-40 | sledge/body blow low in the pane, bigger slabs above |
| `Shatter_Blast_A`, `_B` | 60-90 | blast wave from -Y: small sharp shards everywhere |
| `Shatter_Tri` | 15-25 | a right-triangle pane (gable end, 1 x 1 m legs on -X and -Z) breaking from a centre hit |
Also, per set, a JSON list of which shards stay held in the frame (a 2-4 cm band of jagged teeth along the edges that
real broken panes keep) in `pieces.json` under `"remnant"`.
| piece | box | notes | tris max |
|---|---|---|---|
| `Remnant_A`, `Remnant_B`, `Remnant_C` | 1.0 x 0.03 x 1.0 | the jagged teeth left in the frame after a pane is fully gone (thin band of glass round the edge with long sharp spikes), for the "broken pane" state | 4,000 each |
| `Shard_01` ... `Shard_12` | 0.02-0.35 m | loose shards lying on the ground (varied: slivers, triangles, curved chips, a corner with gasket still on it) | 400 each |
| `ShardScatter_A`, `_B` | 1.2 x 1.2 x 0.03 | a single flat mesh of 150-300 small shards and glitter lying on the ground (decal-like, for under broken panes) | 20,000 |
Shards use `GH_B_Glass` on their two flat faces and `GH_B_GlassEdge` on the fracture faces. Keep shard tri counts low
(they are physics bodies): 60-400 tris each, real bevel-less sharp fracture edges, slight hackle ripple on the faces.

## B. The irrigation unit (a separate building that stands OUTSIDE the glass house, like a cooler, and is piped in)
A farmer-built water plant on a frontier world: a skid of 2 vertical stainless/galvanised water tanks (like the
concept's tall white-grey tanks with domed tops, sight glass, ladder rungs, rust and algae streaks), a centrifugal pump
with an electric motor (cooling fins, conduit, junction box), a sand/disc filter, a fertiliser dosing drum, a control
box with a small glowing status lamp (emissive green), valves with red handwheels, pressure gauges, flanged pipework,
all on a bolted steel skid on concrete pads. Footprint **2 x 1 cells** (2.0 m along X, 1.0 m along Y), up to 2.8 m
tall, origin at the footprint's ground centre, front (gauges and control box) facing -Y, pipe OUTLET at +Y at 0.3 m up,
centred on X (the game runs a hose from there to the glass house's `Base_Pipe` port).
| piece | box | notes | tris max |
|---|---|---|---|
| `Irrigator` | 2.0 x 1.0 x 2.8 | intact unit; moving parts `PumpShaft` (spins, origin on its axis, axis +X), `Gauge1Needle`, `Gauge2Needle` (origin at the needle pivot, rotate about Y), `Lamp` (emissive part, separate) | 120,000 |
| `Irrigator__C01..` | | 10-16 chunks: tanks dent and split at seams spilling (open shells), pipes snap at flanges, pump falls off its mount | |
| `Hose_1m` | 1.0 x 0.08 x 0.08 | 50 mm reinforced rubber/PVC hose along +X, evenly subdivided (edge loop every 3 cm; the game bends it along the ground), mud on it | 3,000 |
| `Pipe_1m` | 1.0 x 0.08 x 0.08 | rigid galvanised pipe along +X with a coupling at one end | 2,000 |
| `Pipe_Elbow` | 0.15 x 0.15 x 0.08 | 90 deg elbow | 1,500 |
| `Hose_Coupling` | 0.12 x 0.10 x 0.10 | camlock coupling that meets `Base_Pipe`'s port | 2,000 |
| `Drip_Line` | 1.0 x 0.03 x 0.03 | inside the house: black drip pipe along +X with an emitter every 0.25 m, wet dark spots below each | 1,500 |
| `Sprinkler` | 0.12 x 0.12 x 0.6 | overhead mister/sprinkler head on a drop pipe (origin at the top mount), spinning deflector `Deflector` | 3,000 |
| `Valve_Manifold` | 0.6 x 0.25 x 0.5 | inside the house at the inlet: manifold with 4 zone solenoid valves and a pressure gauge, wall-mounted (origin back centre) | 15,000 |

## Previews (fresh scene, from your GLBs)
- `preview_shatter.png`: every shatter set shown twice: intact pane with the crack pattern drawn on it, and exploded
  (shards pulled apart 3x from the impact, so the pattern reads), in raking light against a dark ground.
- `preview_fall.png`: a quick Blender rigid body simulation: one `Shatter_Bullet_A` and one `Shatter_Blast_A` pane
  (remnant shards kept fixed) dropping their shards onto a concrete slab; a frame part way through and the settled pile.
- `preview_shards.png`: loose shards, remnants and scatter close up (0.6 m across) on soil and on concrete in low sun.
- `preview_irrigator.png` and `preview_irrigator_34.png`: front and three-quarter, with a 1.8 m human silhouette, a
  4 m `Hose_1m` run bent along the ground to a stand-in wall with a `Hose_Coupling`.
- `preview_irrigator_close.png`: 0.8 m close-up of pump, gauges and valves.
- `preview_inside.png`: drip lines along two planter rows, a sprinkler and the manifold on a stand-in wall.
- `preview_broken.png`: the irrigator's chunks after a break (laid as fallen, shells open).
