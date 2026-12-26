# Thalassa
### A city that remembers a request

**Start at the [south-west approach](previews/city.png).** In the lagoon, the regular streets have mostly washed away. The white and gold court stands on the headland to the left. Follow the elevated road past the palace to the ring of old spires. Some of the early builders could grow trees a hundred storeys above a street. The people there today can barely keep the lights on in the first four.

Walk through **[Commons Square](previews/B3_street.png)** in B3, out to the **[Lattice podium](previews/C3_street.png)** in C3, then over the Kessa to **[the Night Market](previews/market.png)** in C4. The [six aerials](previews/tiles_side_by_side.jpg) show the streets from above. Each bank is its own neighbourhood. Crowds, guards, customers and vehicles in motion belong to the running game. These are building and lighting studies.

### How to ask for a change

Give the place, what to change and what to protect. A screenshot with a mark on it is enough to identify the place.

> Make the broad building south-west of Commons Square a 57-floor tower. Keep its neighbours and leave Harbourside as it is.

The city has a permanent survey, a number that chooses what gets built, and a notebook of requests. Every plot has an address on the survey. The editor can look up the address, record just that change, rebuild the affected tile and show what moved. Clearing the building leaves its address there for next time. Ask to **lock** a district or tile before trying a new number. A lock saves what was actually there, down to the lamps. Unlocking lets the current rules apply again. Damage belongs to the saved game.

The [change record](previews/edit_proof.jpg) shows the actual result of that request in a throwaway copy. The orange site changes. The blue-green district stays put even when its rule is changed to build nothing. The example file shipped here leaves the site at 32 storeys, sets aside a nearby park, warms the tint on the great spire and locks the Palatine. It is safe to experiment on a copy.

### Reading the map

The sea is west and south. Columns A through E run east. Rows 1 through 5 run north. Each square is a kilometre wide. The count lives over the Sleeper in A3. The gate and Commons Hall are in B3, Guild Exchange and Central Station in C3, the two markets by North Bridge in C4. The nine districts share transport, water, electricity and emergency services. The court's stone is kept clean. A little farther down the road the same tropical rain collects in seams, carries rust down a shutter and feeds the figs on an abandoned tower.

---

## Rebuild and inspect

The runtime is in [code](code). Run from this directory. The build makes an include alias in build/ for the flattened ColonySim headers, and links the original ShopRow implementation. The samples below that change state should be run in a working copy.

```sh
make -f code/Makefile
build/tests
build/city all
build/city near 1850 2350 100
build/city pieces B3 B3.CC.L08
build/city print
cp tiles/B3.json build/before.json
printf '%s\n' '{"op":"set","id":"B3.CC.b22-27.p1","type":"HighRise","storeys":57}' >build/change.json
build/city apply build/change.json
build/city tile B3
build/city diff build/before.json tiles/B3.json
build/city lock HA
CITY_SEED=9001 build/city tile C4
build/city unlock HA
build/city hit C4 C4.HA.L15.p0 0 80
```

[tools/proof.py](tools/proof.py) performs the edit, lock, version change and unlock in isolation. The game calls City::load once, then tile(name, seed) when a tile streams in. The CLI defaults to 6650. The near command includes intersecting roads and routes, lamp group addresses, plot centres, block IDs and building handles. Supply a plot ID for building edits. To change a bank of street lights, supply the street name before the final @distance. Store the chosen 64-bit seed in the world save. Tile exports include it. The runtime has no Python or engine dependency.

## Survey and addressing

| File | Authority |
|---|---|
| [thalassa.json](data/cities/thalassa.json) | District boundaries, grid pitch and rotation, land and water, terrain control points, seam intersections, continuous routes, surveyed street sections and eligible plots |
| [rules.json](data/cities/rules.json) | Version, mix entries in type/weight/low/high order, fill percentage, tints, era, wear, prop kits, permitted types, street sections, light schedules |
| [thalassa_edits.json](data/cities/thalassa_edits.json) | Operations in application order, saved district or tile results, sparse per-plot damage |
| [tiles](tiles) | Disposable resolved layouts. Each contains its own terrain controls and complete source lines for touching streets, with locally owned fixtures |
| [Job index](jobs/README.md) | Additional meshes and dependencies in [jobs.json](jobs/jobs.json) |

Survey compilation is separate from playing. [tools/survey.py](tools/survey.py) uses the supplied atlas, Shapely 2.2 and the landmark table to author the checked-in metre coordinates. It does not run on either game platform. Use the checked-in layout as the common input. Reauthoring a boundary is a survey migration and calls for an address diff. [tools/rules.py](tools/rules.py) writes the initial rule book. Preserve subsequent hand tuning when regenerating it.

The survey subtracts water, the 35 m half-width of the river, the reservoir, wall and transit envelopes before filling. Keep the Drowned Coast over water. Clip grid lines against formal reservations and buffer both street edges. Fit full lots, narrow them in four-metre increments when needed, then try short frontages in leftover wedges. No ordinary plot may span a tile boundary. Fronts lie on the local negative Y edge. Approach segments run from a frontage to its named street. A visibility test tries other curbs if another plot blocks the nearest one. Discard unserved infill. The atlas coordinates remain in each landmark's atlas field. Actual pads use x and y. The market turns to look down the crossing. The seven spires spread around the core. The headland road skirts the palace. North Bridge bends across the market sightline. The atlas label for the dam describes the lake centre, so its pad sits on the shore.

Positions are metres from the south-west corner, X east, Y north, Z up. A tile owns its minimum edges. A grid address like `B3.CC.b22-27.p1` gives tile, district, signed grid indices biased by 30, and a permanent quadrant. Smaller frontage addresses use surveyed centres. Landmarks have L01 through L52 as well as readable labels. Secondary spires have fixed spoke numbers. A plot's building handle ends in .house. Grid street IDs encode axis, line number and first surveyed point. Major lines use their names. Light groups append a role or an @ distance from line origin. A crossing key X23 means the line x = 2000 over y = 3000–4000. Y reverses the axes. Seams come from one global table. Clip render geometry at the seam, keep the adjacent tangent on both sides and never restart lamp or pier spacing at zero on the next tile.

Every plot uses its own PCG stream, seeded by feeding the bytes of its address into splitMix64 starting with the city seed. Draw the variant before type, height and occupancy. Regenerate finishing from the stored variant. Rules use integer probabilities and stable array order. No iteration over a hash table contributes to a decision. Survey angles have precomputed basis vectors in millionths. Edits move along these axes. Slot selection never uses engine physics or floating random thresholds.

## Editing contract

| Operation | Input and effect |
|---|---|
| set | Plot id plus one or more of type, storeys, variant, era, tint. Tint is six hex digits without a hash. Variant is unsigned 32-bit. Limit 140 floors. Shop rows clamp to 2–4. |
| clear | Plot or block id and to set to Park, Plaza or Yard. Retain the parcel and path. |
| split | An unlocked non-landmark frontage at least 24 m wide. Equal buildable widths of 4n+2 m with a passage between. Children inherit the address plus a and b. |
| merge | id and other identify parallel neighbours in one block with matching cross-section. Retain the first address and profile. Do not reuse the absorbed name in later operations. |
| pin or move | id identifies the current landmark plot. other is a free-of-landmarks receiving site at least as large, in the same tile and district. Pin the identity and programme there and return the old site to the plaza network. Larger relocations need a new surveyed reservation. |
| close | A named street becomes closed to vehicles. Its public pedestrian path and services remain. |
| add | A new id, district and two global points in one tile create a local 8 m lane. The tool rejects a road that would cross a plot, leave the tile or be shorter than one metre. Choose a clear, level land corridor that joins an existing road. Permanent through routes belong in the seam survey. |
| light | A street id and kelvin change the group. Omit kelvin to extinguish the group. |

Invalid operations and stale targets go to warnings. The CLI validates the candidate against the city before writing. Earlier operations still replay when a lock is removed. To protect a result, save a **snapshot**. A tile lock returns the complete serialised tile. District locks store the resolved plots and streets, including lights and appearance parameters, partitioned by tile. Major shared networks and topography belong to the city and remain on the common survey. Tile locks have priority over overlapping district locks. A frozen plot also records the piece recipe version. Keep the v1 assembler and its ShopRow dependency available when introducing another recipe. A seed alone cannot guarantee this. New rules can change an entire weighted choice while the random draw stays identical.

Resolve a complete capacity decision before replaying edits. Reserve two service structures. When over budget, keep named landmarks and locked plots and return smaller, more distant ordinary sites to yards first. Clearing a site never causes a different one to appear. No new structure past 300. Simulate only occupied levels locally. Give the town brain the district, access, building address, programme and local service circuit. Use background ownership and demand outside the active patch.

## From neighbourhood to doorway

Each weight draws one programme, then a uniform inclusive floor count in that programme's range. Fill is a separate site occupancy draw. It is not a promise of a particular floor-area ratio.

| Code | Street and block grammar | Built form |
|---|---|---|
| PA | 170 m ceremonial spacing with alternate lines suppressed, gate axis, guarded approaches | Limestone courts, clipped planting, four-floor garrison and the gold sanctuary |
| CC | 95 m at 20°, 20 m boulevards, ordinary 12 m cross streets, plaza breaks | Four-way subdivisions with smaller wedge infill, 12–53-floor towers, office curtains, lower shops and sky gardens |
| HA | 75 m at 35°, 8 m lanes between collectors | Mixed 3–16-floor walls, shutters and projecting service galleries. Double bank at L15 |
| NA | 140 m, −8°, long quay-facing spans | Warehouses, cranes, dry dock, containers and a low cold chain |
| HG | 109 m control spacing, contour offsets and large wet exclusions | Villas, garden courts, embassies and high-rises limited to the Ring edge |
| ST | 150 m at −12°, two large frontages per superblock | Stepped 102×58 m worker blocks, farms and schools, shops on residual land |
| FU | 160 m at 5° | Wide industrial floors and local stacks, six reactor cells at L36 |
| DC | 94 m fragmented boardwalk network following the surviving spit | Single-storey huts on piles and flooded resort shells. No wheeled street or road bins |
| GB | 140 m beyond the wall | Wet paddies, plantations, hamlets, landfill and camps |

**Placement.** Offset a piece from the plot's left front corner by local x/y, subtract (w/2,d/2), rotate using axis/1,000,000 and translate by x/y/z. Add the local yaw in degrees. The host snaps gameplay cells in this local frame. Place a foundation to the cut height and slope the landscaped apron down to the street. The hill controls are centre, two radii and lift in metres. Sum the square of the positive remainder of one minus normalised squared distance, times lift. The sea plane is 2 m below city datum. Reserve door paths before decorative growth. Unoccupied forecourts support kiosks, deliveries or a protected garden.

**Near blocks.** Ask for pieces(tile, block, damage) on entering the block. The result is keyed by permanent plot address. Each array entry is mesh or preset ID, local x, y, z, yaw, current HP, support index (−1 for independent), maximum HP and shell fire rate, with the two radii appended for a deformable rib. A building never borrows a piece index from its neighbour. Kit parts retain their bottom pivot. A preset reference such as 19_townhall is a dispatch to the existing game plan. Sim occupancy comes from the floor, door, wall, stair and guard parts. The facade is a layer over the occupied cells.

* The UR_0 room builder lays one-metre slab cells, 2.8 m walls and a 200 mm deck. Keep front and service doors, two stair runs with voids above the lower flights, fire partitions, rear route and a sealed lift. No flight crosses the transfer slab. Width and depth close on a 4n+2 grid for the shell. Shorten residual depth at the back. ShopRow emits finer metre cells, party walls, shop signage, pipes, grille variants and roof fittings. The adapter remaps parent indices after removing the bins and bag piles. The longitudinal market turns two actual ShopRow runs through opposite quarter-turns. Its 12 m street contains two bands of counters and a clear 6 m aisle. Keep trade inventory on the counter sockets.
* A non-playable stack begins at 12 m. One record holds the solid and a list of [first storey, inward offset] bands. Ordinary stepped towers withdraw four metres at level 6 and another four at 10. A super tower closes gradually toward a 38 m shaft, with twelve radial ribs curving from the skirt into an exposed top gallery. Seven separate crown families sit on those bearings. Keep the dark, broken glass behind the ribs. The last occupied slab, exposed terraces and final lid need deck cells. No shell floor creates a room, a destination, a hidden pawn or a shortcut through the solid.
* The arcology uses an 8 m planter cassette with one glazed growing bay below the catchment lip, gardens every fifth floor and water recovery at the core. Carry vines from the outer rail. Alternate the crown garden with a screen of solar panels. A roof tank or plant is a separate hit target.
* For Commons Square use the town hall reservation on the north side, bronze entrance facing south, 6 m eaves and clock cupola at about 14.5 m. The fountain, statues and western arcade frame the public floor. Concord courts have white ashlar, alternating arches, mosaic, gold at construction joints and blue banners. The gate has two protected booths with blast blocks, raised light sockets, barrier and scanner. Never put a vehicle barrier through a walkable stair.
* The six Sunhouse circles use sector pivots at their centres. Two working cores have warm throat lights. The others stay cold. In the lagoon separate the timber piles, 4 m deck panels, metal skin and strapped roof. Keep the first three resort levels flooded in the terrain and navigation pass. Outlying sites use layout programmes and common shells until their unique fit-outs arrive.

## Street and elevated layers

Road records carry the whole centreline, limits, section, kind, profiles, local fixtures and grouped lights. A fixture row contains mesh, anchor x/y, base z, tangent yaw, global chainage, running surface z and signed transverse offset. Positive offset goes left. Use the signed offset before positioning the mesh. Keep the stem and the deck on the same chainage. A lamp row is x/y/z, kelvin, lumens, yaw and offset. Plot lights instead have x/y relative to centre, z above the pad, kelvin and lumens.

Fit the UR road as two 3.5 m asphalt bands, submerged channels and raised kerbs. Outside the pair reserve more pedestrian depth on a boulevard. The lane profile uses a single narrow shared surface. Boardwalks have planks and standpipes. Every eighth metre has an inlet. Typical hydrant spacing is 80 m. Apply drop kerbs in front of through paths. Project street furniture to the verge and suppress duplicate corner items by lowest stable address before instancing. Reserve the approach to every doorway. Do not fill transport headroom with trees.

The Ring is a closed 24 m strip 12 m up. The spokes are 18 m. North Bridge rises to 14 m. Sample both edges of each 8 m girder from the same curve, bisect joints and shorten the terminal part. Five segments make a normal span. A nominal 200 m exit descends from the parent deck, normally 12 m or 14 m at North Bridge, to the last full eight-metre station. The independent checkpoint sits at its foot. The roundings in [corners.py](tools/corners.py) retain the Harbour Road junction and clear surrounding plots. Fit the final bearing to the measured tangent of the adjoining deck. Use the 10 m maglev reservation for the twin guideway and shoulders. Its station settles to a 9 m platform with a 6 percent approach. Chainage is continuous through tiles. A track and canopy use their own pivots. Power conductors, a two-cabin haul line and moored boats are separate from the road path. The barrier shares its alignment with the coast road.

Substations feed a local circuit named after the tile. Watch and transformer entries are service access points. Connect the transformer to trunk power and the water towers to the Highgarden and desalination trunks. The host town brain can cut a whole circuit together. Keep an emergency control domain for the gate, signal beacons and critical clinic services. Pumps, water sources, grates, barrier turbines, salvage, market traders and Watch patrols can use their own programme tags. Player title, contraband, supply queues, flood propagation and town ownership belong to the sim.

## Light through a day

These are the street defaults in the exported rule book. Heights are above the local running surface, including on a ramp. Spacing is along the centreline, alternating sides. Positive multiples of four keep the station sampling exact.

| Group | Pitch m | Mount m | K | lm |
|---|---:|---:|---:|---:|
| Boulevard | 24 | 8 | 3700 | 8200 |
| Street | 20 | 5 | 3200 | 3900 |
| Lane | 16 | 4 | 2750 | 1750 |
| Boardwalk | 28 | 3 | 2250 | 800 |
| Expressway | 32 | 6 | 3900 | 12000 |
| Ramp | 32 | 5 | 3600 | 6400 |
| Maglev | 24 | 2 | 6700 | 2300 |
| Bank | 32 | 3 | 2750 | 1200 |
| Barrier | 48 | 4 | 4000 | 3000 |
| Wall | 64 | 4 | 3600 | 3300 |
| Cable marker | 80 | 0 | 1850 | 420 |

For each occupied bay, hash the window seed with floor and bay indices, once. Compare the resulting percentile to windowShare at local time. Crossfade hourly boundaries over 10 minutes. At 20:00 the base percentages for PA, CC, HA, NA, HG, ST, FU, DC and GB are 57, 54, 55, 33, 48, 64, 28, 30 and 18. Apply the era multiplier before rounding down. Concord runs at 122 percent, Reach 100, Fray 81, Lattice 65. The hour multiplier is 0.19 at midnight, 0.08 at 04:00, 0.02 at noon and 0.67 at 18:00. The exported curve already includes both multipliers. Lattice units above floor index three have no window light. Emergency beacons at 1600 K and 3100 K crown rims run on a separate channel. The post-blackout skyline should still tell a pilot where the city is.

Put a 3050 K, 13,500 lumen grazing spot at either foot of a civic frontage, aimed up and in. Each 8 m market run gets a pool of warm light from the 2150 K lantern cable, a blade reflection at 2300 or 6500 K and two shielded 2500 K counter lights. Put individual filaments in the emission mask. Use one real source for a whole string and a shallow rect for a serving hatch. Dim ordinary street lamps between civil twilight and sunrise using sky illuminance, keeping underpasses active. When a part loses power, drop its local source and switch its emissive instance data in the same update.

**Unreal 5.8 target.** Movable sun and sky, sky atmosphere, thin height fog, dynamic Lumen GI and reflections. Use virtual shadow maps for the sun. Trial MegaLights for local sources on the hardware ray tracing tier, with limited ray lengths and narrow cones. Match ray tracing proxies to broken bays. Treat support as a platform test. Avoid shadowing the same lamp twice. Keep a conventional deferred local-light path with eight nearby shadowed spots and reflection captures for lower tiers. Bake far emission masks only. There is no static lightmap tied to an intact wall or time of day. The [MegaLights guide](https://dev.epicgames.com/documentation/unreal-engine/megalights-in-unreal-engine?lang=en-US) and [Lumen performance guide](https://dev.epicgames.com/documentation/unreal-engine/lumen-performance-guide-for-unreal-engine?lang=en-US) inform the targets below.

* Start with 60 Hz at 1080p internal, 16.67 ms per frame. Reserve 4 ms for Lumen, 2 ms for local lighting and 1.5 ms for the sun and shadow updates. Measure the wet market, a power cut and a tall facade collapsing. These are allocation targets, with no engine benchmark implied.
* Limit one game camera to 96 local light proxies inside 120 m, of which 24 may cast shadows, including four reserved for moving actors. Aim for at most four overlapping shadow cones per pixel. Rank by projected solid angle times flux and gameplay priority. Retain an incumbent within 15 percent of a challenger. Blend handovers for 0.4 s. Beyond this range keep lenses, signs, lanterns and windows emissive. Group a whole floor behind a single dim diffuser if it needs to illuminate a street. Avoid asking tiny hot pixels to supply GI.
* Expose for the pavement and faces. Keep paper lanterns below clipping, give the maglev a cooler edge, taper height fog toward the coast. Use Lumen reflections over a wet road layer, a planar or screen-space fallback for broad harbour water and a local capture under the deck. Break the highlight at kerbs and one-metre joints.

## Surface and life

Read tint as sRGB and convert once for shading. The city's material families are the original UR paving, coral stone, paint, dark metal, glazing and foliage. The Palace gets ivory marble, metal leaf on rims and deep blue fabric. Lattice covers discoloured porcelain and stripped ribs. Reach takes cooler aggregate with painted balcony edges. Fray uses patched iron and faded render. Choose the colour from the district at parcel scale. Use the stored UV seed for panel and repair masks, independent of time and camera. Preserve 1024 texels per metre in the close layer with tiling detail normals and a second continuous 9–17 m low-frequency dirt field.

1. Use the exported grime, mould, runoff and fade percentages as gains. Multiply grime by contact occlusion and a height falloff, full near wheels and down to a quarter above 12 m. Keep plant rooms and drains dirty at all heights. Add vertical runoff from scuppers, tie holes and joints. Use shade and the first 1.6 m of wall for damp growth. Expose west and equator-facing paint to more bleaching. Use salt at the spray line and behind metal clips. Put finger polish on the door edge.
2. Project separate address-seeded decals at the lamp foot, the kerb low point and the rear of the arcade. Use posters and graffiti in the high-wear zones, keeping civic stone and pedestrian openings clear. Use short cracks along joints, with a darker sublayer below the edge. No branded signs. Use market inventory, pumps, cooling pipes, grilles, tarps and planters in service gaps. Put creepers on abandoned crowns and leaf litter below the lowest garden. Reserve ventilation, sightlines and stair landings first.
3. Wetness is dynamic. Multiply rain by the wet response in the plot, local sky visibility and upward normal, with a separate wind-driven wall term. Use 100 percent for exposed stone, 8 percent coastal damp under cover and zero on interior and glass surfaces. Darken porous diffuse up to 35 percent and drive roughness toward 0.09 in low points. Keep a micro-normal. Drain steep faces first, then pavers, with standing water last. A destroyed canopy changes the cover mask on the next update.

## Streaming, damage and cost

* Keep the survey resident. Resolve a 1 km tile on a worker, prefetch a one-tile ring and keep the shared lines of the outgoing tile until its successor is ready. Target under 100 ms for layout on one core. Schedule block recipes independently. Cap game-thread upload work at 2 ms per frame, split large arrays and pool components. No actor per bay.
* Inside 80 m stream the relevant occupied floors and finished exterior. Instance meshes by material, mesh and damage state in cell-sized batches, with per-instance tint, phase, wear and power. Use Nanite on rigid railings, crowns, stone and opaque structure where supported. Keep separate translucent panes, animated foliage and fabric. Collision uses cells and the shell solid. Between 80 and 350 m use stack sections with parallax glass and simplified terraces. Keep silhouette ribs, deck supports, road lamps and the top garden.
* From 350 m to the next tile use merged block HLODs, sorted into 125 m cells. Beyond 1.5 km keep the entire city as low-detail tile meshes with separate tower, dome and transit silhouettes and addressable night atlases. Include a reduced terrain collar past the boundary. Keep all seven crowns and all bridge spans at the horizon. Fade between matching bases over 20 m. Invalidate a damaged cell, swap its damaged variant, then rebuild that cell off-thread. Target a 128 MiB far set and 512 MiB of streamed city geometry and masks in the inner neighbourhood, subject to profiling.
* Save survey revision, rules, seed, operations and frozen snapshots, plus sparse remaining HP by plot and stable recipe index. Replay the recipe before applying damage. Keep an old recipe available through a migration. When changing a built plot's programme, explicitly retire its old damage or map surviving parts by socket. Never assign the old index to a new building silently. Damage applies to a local hit target and then recursively to supported parts on loss. The UR table carries the original per-mesh values, including 300 for a slab or shop wall and 600 for a Spire bay. ShopRow supplies its own maxima. Shell fire factors are 0.2 for spires and hospitals, 0.4 for glass offices and 0.5 for walkups. Swap a lost bay to burnt, melted or ruined geometry. Remove ordinary zero-HP instances from collision, lighting and rendering.

## Reproducing the plates

After the C++ build, export all 25 tiles. Run `blender -b -P tools/cache.py` once, then `bash tools/final.sh`. The scripts use headless Blender 5.3 Cycles, OIDN and Python with Pillow. The cache links one assembled mesh per kit part with the external texture paths resolved. Each plate starts a fresh scene from the JSON, with a separate camera and deterministic dressing. The market loads the C++ ShopRow piece list. The linked cache contains 116 source meshes. Pivots are preserved in asset space when each source hierarchy is joined for rendering. Gameplay must import the original GLBs to retain the movable subparts. City-distance buildings use envelope, band and facade meshes. The pictures illustrate material and lighting intent with grouped window shaders, exposed paving and art-directed sources. The renderer does not simulate engine streaming or ray budgets. The sheet builder reads the individual PNGs. The shell script skips completed plates, so move affected plates aside before changing a camera or the generator.

### Acceptance and engine handoff

Run `python tools/accept.py --data-only` to exercise the C++ tests, two independent exports, bad and locked edits, a local search, piece order, support indices, damage persistence, kit names and job graph. Drop the switch to include the rendered plates and logs. The isolated CLI proof is in [tools/proof.py](tools/proof.py). The three-light views and close-ups are in [inspection](inspection). The paired comparisons are in the [review log](critique.md).

The JSON is the interface to the engine. A fixture or light is a requested placement. Ground fitting, trimming a curved span, corner furniture conflicts, door path navmesh baking, cable routing, escalation of a service marker into a working sim object, collision, flood and fire propagation are integration work. A walk in the survey establishes a geometric connection to the named curb. The engine still needs a pathfinding test after furnishing. Every layout owns two service slots, even in a water tile with no yard to receive them.

The main spire expands to 86,176 records in the test build. Its occupied cells dominate that count. Never spawn that many components. Cache the room plan separately, draw all storeys above 40 as a single proxy with the crown and preserve the bay indices for damage. The Night Market expands to 15,894 pieces. The Commons dispatches 11 records including the existing town-hall preset. The renderer constructs a marble clock hall on that reservation. The actual town-hall preset and sim interiors must be resolved by the host.
