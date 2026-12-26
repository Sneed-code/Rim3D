# Thalassa • The river approach

**One 95 m avenue block on the Crown Centre edge.** The tower belongs on this side of the Kessa. Across the water Harbourside would rarely clear sixteen floors. Here a surviving Lattice tower can fill half the view from a market stall, while the people trying to make a living off it occupy just its lowest twelve metres. The district grid turns twenty degrees at city placement. The exported block stays in its own straight coordinate system.

[Six views of the block](preview/contact_sheet.jpg) · [Field notes](refs.md) · [Review log](critique.md) · [Production order](jobs/jobs.json)

## A walk through the block

Cross at the west end. A run of small signs and amber lights leads under the shop shades, with enough space to pass a queue at the counters. The back of each stall faces the traffic, so trade faces the footpath. At the next crossing the street opens onto a deeper pavement beneath a pale bank of ribs. The tower's lobby has the battered doors of a dead lift along the back wall. Take either stair to the third floor. The glazed facade still catches the sky up there. Above the ceiling is an entirely different city, dark behind the porcelain, slowly filling up with plants.

The generator builds the route, openings and stock locations. Population, vendor inventories, live weather and traffic belong to the host simulation. This package contains the street generator and future production specifications. Its images are Cycles box studies of actual output, with the stepped outline of an L corner represented by its bounding box.

## Metric grammar

X goes along the street from 0 to 95. The centre seam is Y = 0. Looking along +X, +Y is left. Ground datum is the walking surface, Z = 0. All building cells centre on half-integers. Rotate the entire southern plot 180° about Z, keeping the local front at −Y. JSON positions are absolute metres. Each row below gives one half of the symmetric section.

| Distance from centre (m) | Use | Top Z |
|---|---|---|
| 0–3.50 | one of two opposing asphalt lanes | −.15 |
| 3.50–4 | open storm channel with inset catch basins | −.15 lip |
| 4–5 | raised kerb and stone verge or dropped warning strip | 0 at back |
| 5–8 | utility covers, shade palms, lighting and trading apron | 0 |
| 8–10 | continuous pedestrian aisle, free of ground furniture | 0 |
| 10 to 10 + setback | additional paved apron, 0–2 cells | 0 |
| first building cell | wall centred .5 in from plot line | 0 |

**Drainage and traffic.** Lay two lane modules per metre, a darker repair on roughly one in twelve, and inspection covers on alternating offset 23 m runs. Drains replace channel segments every eight metres outside crossings. Broken ochre median stripes repeat every six metres away from the crossings. White edge paint stops for three-metre zebra crossings centred at x = 2.5, 44.5 and 92.5. Each has opposed hold bars, two dropped verges, a pair of posts on each bank and signed approaches. Paint is a 3 mm sacrificial layer. Height interpolation on Drop belongs to its solid. Its preview envelope has a flat top.

**Utilities.** Start at 5.5 and repeat six 14 m spans along each kerb. The last mast terminates each run. Every other pair carries a cross-street bundle and pendant. The clamp line is 6.12 high. Alternate light and tree positions across the road to keep sight lines open. A grate holds a ringed trunk and two crossed fan modules. Leave an interruption near the middle crossing. Each vending position takes a counter with four supports, a fly, a globe, pots and crates, or a bench with a failed public terminal. Two bays always trade on both sides. The remainder have a three-in-four chance. Keep inventory sockets empty until the sim fills them.

### Plots and rooms

1. Pick the tower bank with a coin flip. Shuffle widths 18, 14, 18 and 34 m there, moving 34 into one of the two internal slots. Start at x = 1. Across the road shuffle three 18s and two 14s, starting at 0. Leave three cells between neighbours. Pave the flanks and one cell beyond the rear door. Unclaimed outer ground belongs to the adjoining city tile.
2. The 34 × 30 tower always sets back 2 m. Other plots choose depth 14 or 18 and a setback from 0 to 2. A Reach office anchors each western end and may bookend the row. It rises 7–11 floors. A four-storey Concord frontage occupies the middle plot opposite the tower bank. Fray shops with flats above take the balance, 3–7 floors. Only the tower exceeds 11.
3. For each occupied level lay a metre deck under each cell except the three-cell stair wells over the previous flights. Floor tops are 3l. Walls and single-cell door or window replacements span 2.8 m to the next soffit. The .20 m deck completes the storey. The base sits flush with the pavement for monsoon access. Corner turns close both .25 m centre lines to the neighbouring cells. The four perimeter centres of rotation take yaw 0, 90, 180 and 270 in order around the building. Each cell has at most one wall, door, column or stair reservation. Terrain, floors and fittings have independent layers.
4. Leave front and rear cross passages around two partition lines five cells in from either end. In the tower add two more lines eleven cells in. Fire doors interrupt them at local rows 4 and depth − 8, plus the tower midpoint. The wider rooms have a central column rhythm of five cells. Two parallel stair systems occupy opposite ends. In each, alternate the flight axis between offsets 2 and 4 from the side. The low landing is on row depth − 7, the high landing on depth − 3 of the next level. Rail the three void edges. No stair crosses the seal at level 4. Floors and cells within this ring are ordinary destructible construction. Interior bays remain available to refit. The clerk counter, shelf and sealed elevator are discrete dressing.
5. Start each elevation with a corner and repeat pier, light, light, light. Ground frontages receive shop glazing and awnings. Open the middle light of the first and last triplets, plus two internal tower doors. Put a service door at the back. The Concord keeps gold trim and a ring of seven stars. Lower-cost shops choose roller doors, pastel block, plugged repairs, condenser trays, downpipes, drying galleries and cloth. Group shades by shop pair and give the upper floors a different cadence. Limit glazing on rendered upper walls. The tower's warm ceramics stand clear against blue-grey Reach curtain walls.

### The high stack

Draw one non-enterable stack per building over four storeys. The storey count includes the occupied part. This block uses the brief's landmark range, **25–36 total floors**, below the seven exceptional city-core spires. Each stack begins on a full transfer slab at Z = 12. No walkable cell exists above level 3.

| Tower levels | Outer footprint | Silhouette |
|---|---|---|
| 0–3 | 34 × 30 | four occupied floors, four public doors and a sealed lift |
| 4–5 | 34 × 30 | two-storey shoulder over the podium |
| 6–9 | 26 × 22 | first ledge with 3.60, 2.30, 1.25 then .68 m projections |
| 10 to top | 18 × 14 | second ledge, narrow shaft, reverse flare over the last three floors |
| roof | 18 × 14 | vented rim, four horns, cistern, wind scrub and a dead relay |

The two insets each consume one 4 m bay per end of each face. A full cassette measures 4 × 1 × 3, and one square corner closes each turn. The horizontal closure of the lower bay and the three remaining metres of terrace meet the next ring. Each bay carries two ivory ribs 1.39 either side of centre. Deepen the outermost ones at the transitions, and occasionally bridge the pair with a lintel. Above the second ledge roughly two fifths of the panes have been stripped. Figs grow in clusters at catchment lips. Mid-rise shells retain their footprint. Offices have a single fin and sill, walkups a rendered screen and occasional belt. Only the exposed ledges, transfer slab and roof need deck cells. Treat the volume enclosed by each ring as opaque to path, sight and shot queries, including behind ruptured bays.

### Seed, damage and integration

- `generate(uint64_t)` returns a street. First comes the public way, then the +Y row and −Y row west to east. One PCG stream from splitMix64(seed) dresses the road, another from splitMix64(seed + 1) lays out the plots. Each plot takes splitMix64(seed + ordinal + 1) with ordinals starting at one. Profile and detail use separate streams. Geometry uses exact grid arithmetic. The seed selects bank, widths, depths, roofline, finish, wear, stock fixtures, glazing, plant growth and market density. Building grime is .09 for civic work, .35 for Reach and .55–.90 elsewhere. It darkens the foot of the building and drives local masks in the art pass.
- `Layer::Cell` is the exclusive build layer. Reserve all three cells of `Flight`. `Floor` and `Site` supply surfaces, `Dressing` uses its measured solid, `Roof` caps the building and `Shell` is a damageable bay. Import the structure from the C++ data. JSON is the drawing interchange. A level on a roof or bay is an elevation index, never an extra path layer.
- Piece indices are zero-based in the concatenation of all piece arrays. A JSON parent of −1 is independent. The first support always precedes its child. The sim also regenerates secondary anchors for two-ended cables and all four fly posts. `hit` removes HP, clamps at zero and propagates through the ordered dependency graph in one pass. A broken lamp post takes its arm and bulb. A lost anchor drops its cable and any pendant. Free-standing props and the structural ring keep their own HP. The game's normal building support rules handle floor loss and subsequent structural failure.
- Block walls including sash and partition use 300 × .8 = 240. Other structural Wall cells have the base 300. Door cells use 160. Steel dressing is 150, timber 100, glass, cloth and plastic 60. For artwork without a separate def, rigid mineral construction uses the 300 structural baseline, plant fibre uses timber and thermoplastic paint uses plastic. Values in the list refer to the primary break group. A glass wall cell is a wall, distinct from a glass light fitting.
- Concrete and rendered shell bays have 600, office glass 300. Destroying one leaves its part identity and index intact, changes the mesh to Burnt, Melt or Ruin and removes dependent trim. The charred floor and baffle are inside the gutted model. Ruin retains the source corner's HP class. Zero-HP ordinary pieces are hidden. Send the old part to the chunk system on the transition. Keep stacks standing. `burntOut` requests the smoke and blackened exterior at 60% gutted including corners. `flammability` returns .2 for tower, .4 office, .5 tenement. `fireTargets` yields intact neighbours above first, then lateral and lower neighbours. The host fire clock owns ignition and spread. Route blast falloff to nearby indices through `hit`. The game owns blast physics, debris injury, roof collapse on ordinary buildings and town repairs. Shells have no beds, jobs or player construction.
- `save` stores only the root seed and ascending (global piece index, remaining HP) pairs for changed pieces, including broken attachments. `restore` regenerates first, validates sparse entries, replays the gutted swaps and propagates dependencies before committing. A bad index, duplicate, unsorted entry or invalid HP fails without overwriting the street. Freeze the generation order with the game's save version. Migrate old saves before changing it.

## Shared surface contract

One library, nine surface sets. Author each set once with the prefix `T_UR_<Set>_`. Use sRGB BaseColor, linear OpenGL Normal, ORM with tint in alpha, and a greyscale WetMask source. Keep source maps editable. In the cooked BC7 normal texture use RG for tangent XY, reconstruct positive Z, store fine grime in B and wet response in A. This packing happens after GLB import. The GLB uses regular normals. Preserve the loose WetMask and the packing recipe beside the GLB. Use a shared linear 2048 `T_UR_Macro.png` with independent channels for broad stain, runoff, edge breakup and rain noise, plus one 2048 `T_UR_Light_Emissive.png` strip atlas for lenses and occupied panes. Restrict light to actual lamps, sign inserts and selected lower windows. Dead glass stays dark.

| Set | Size | Layout and use |
|---|---:|---|
| Road | 4096 | 4 m tile of aggregate, tar, repairs. Local paint chips use Trim |
| Mineral | 4096 | 4 m tile of board cast concrete. Vary sand, pinholes and trowel finish by mask |
| Lime | 4096 | 4 m tile of painted stucco and limewash over repair ghosts |
| Porcelain | 4096 | 4 m tile of pale fired slip. Use the honed roughness range for civic stone |
| Trim | 4096 | Eight 512 px horizontal runs, 4 m by .5 m each. In order from bottom, dark steel, zinc, painted metal, bronze, gold, gasket, chipped enamel, polymer |
| Glass | 2048 | 2 m smoke glass, grit, fingerprints at grips, seal bloom |
| Fibre | 2048 | 2 m weave for canvas, tarpaulin and laundry, alternate yarns and sun fade |
| Grain | 2048 | 2 m longitudinal tropical timber tile with end-grain quarter strip |
| Green | 2048 | Four .5 m horizontal plant strips over 2 m for bark, frond, broadleaf and weeds |

All strips include edge gutters with mip dilation. Keep world density at least 1024 px/m by shortening the mapped repeat to the usable pixels after gutters. Long runs use metre-scaled UV1 with continuous tangent orientation. Give each part unique non-overlapping UV0 charts. Leave tint out of fixed fasteners. Preserve linear vertex RGBA for local grime accumulation, edge polish, exposure to rain and paint coverage. Multiply the two tint masks. Vertex blue is zero on glass, inside and under shelter. Multiply it by wet response and rain, darken diffuse and narrow the roughness lobe. Start dry at roughness .72 for render, .55 for enamel, .33 for worn metal and .17 for glass, with local variation. Keep bare metals metallic, their oxide and paint dielectric. Use the macro channels in world space at 9 and 31 m with a different offset per plot. Seed fine UV origins from the building seed and piece index with splitMix64, preserving direction on grain, road joints and trims. Never offset a strip across its width. Use construction and exposure masks on top of this noise to direct water down from sills and fasteners. In the preview each tint is a representative whole-box colour in linear RGB. In game apply that tint only to masked zones.

At 16 bytes per 4×4 BC7 block including a complete mip chain, one 4096 image costs about 21.333 MiB and a 2048 image 5.333 MiB. Five large sets × three maps give 320 MiB. Four small sets × three plus the two shared maps give 74.667 MiB. Budget **394.67 MiB** of unique cooked texture payload before package overhead or container compression. Deduplicate shared images on import. This excludes mesh data, source PNGs and GLB copies. No unique four-map set per prop or per fracture.

## Piece register

**90 distinct meshes in ten jobs.** The three damaged replacements count. B means centre of the footprint at bottom Z. T is the bottom intersection of the corner wall axes. Local X is width, Y depth and Z height. Front is −Y. Each row is one GLB and one independent break group with 4–12 fitted chunks. The mesh name is also its intact part name. Production instructions in [jobs](jobs/) include assembly trials, fracture direction, storage slots, moving nodes and the library contract.

### UR_1 • Paving and monsoon drainage

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Lane | 1 × 3.5 × .18 | B | concrete | 300 | Rolled basalt asphalt over a sawn base. Scuff wheel tracks at ±0.85 from centre, feather tar at joins. |
| UR_Patch | 1 × 3.5 × .18 | B | concrete | 300 | Same lane with a ragged transverse utility cut, roller seams and a darker cold patch. Keep edges continuous. |
| UR_Access | 1 × 3.5 × .18 | B | steel | 150 | Lane insert with central 660 mm ductile iron inspection lid, paired lifting keys, gasket and tar halo. Seat Lid flush. |
| UR_Channel | 1 × .5 × .18 | B | concrete | 300 | Half-metre cast gutter with 20 mm dished invert returning to grade at edges. Silt collects beside the kerb on +Y. |
| UR_Inlet | 1 × .5 × .18 | B | steel | 150 | Match Channel ends. Hinged flush grated catch basin, deep dark basket, diagonal web and trapped leaves. |
| UR_Kerb | 1 × 1 × .33 | B | concrete | 300 | 250 mm bullnose kerb on −Y, 750 mm paved verge behind. Nose rises 150 mm from lane, formwork freckles. |
| UR_Drop | 1 × 1 × .33 | B | concrete | 300 | Crossing replaces Kerb. Walking plane rises from z .18 at −Y to .33 at +Y. Integrate ochre warning studs within height. |
| UR_Paver | 1 × 1 × .2 | B | concrete | 300 | Four honed aggregate flags, tight sand seams, red grit, clipped corners and interrupted rain sheen. |
| UR_Duct | 1 × 1 × .2 | B | steel | 150 | Paver with two inset telecom trench plates. Non-slip diamonds, captive screws, wet perimeter. |

### UR_2 • Road paint and kerb furniture

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Dash | 2.6 × .12 × .003 | B | plastic | 60 | Worn amber thermoplastic centre dash, aggregate shows through wheel cuts. No backing plate. |
| UR_Edge | 1 × .09 × .003 | B | plastic | 60 | Faded ivory lane margin, square seamless ends and torn edges along length. |
| UR_Stripe | 3 × .48 × .003 | B | plastic | 60 | Ivory zebra bar. Tiny reflective beads and channels worn into paint, no square asphalt decal. |
| UR_StopBar | 0.32 × 3.16 × 0.003 | B | plastic | 60 | Transverse white hold line, braking scars and broken beads. |
| UR_Bollard | .32 × .32 × .94 | B | steel | 150 | Galvanised post, ochre sleeve and twin charcoal rings, four resin anchors on rounded cast base. |
| UR_Bin | .62 × .66 × 1.08 | B | plastic | 60 | Moulded two-wheel refuse bin with raised ribs, split axle caps, hinged Lid and tiny worn digits. Empty cavity. |
| UR_Skip | 1.46 × .85 × 1.35 | B | steel | 150 | Dented blue steel trade dumpster on locking castors. Ribbed split Lids, greasy grab rail and chipped welds. |
| UR_Marker | .14 × .14 × 2.65 | B | steel | 150 | Galvanised square signpost with base shoe. Head socket centred at top. Mud at anchors. |
| UR_Sign | .74 × .09 × .72 | B | steel | 150 | Folded enamel crossing sign with cream walking glyph, corner bolts, retroreflective band and lower coupling to Marker. |

### UR_3 • Power, shade trees and lamps

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Pole | .24 × .24 × 6.2 | B | steel | 150 | Hollow salt-pitted mast, service hatch, conduit and cast foot. Cable pads on ±X and −Y at z 6.12. |
| UR_Wire | 13.76 × 0.12 × 0.16 | B | plastic | 60 | Parallel power and phone bundles with unequal sag. Outer clamps meet both X ends at z .08, lashing and one loose return. |
| UR_CrossWire | 0.12 × 10.76 × 0.22 | B | plastic | 60 | Across-road loom. Both Y clamps at z .14, central low saddle at z 0 for a lantern. Stay inside width. |
| UR_LampPost | .18 × .18 × 5.1 | B | steel | 150 | Tapered shaft, bolted base and recessed junction plate. Top spigot centred. |
| UR_Arm | .16 × 1.6 × .14 | B | steel | 150 | Tapered outreach with socket on underside .09 from +Y end, head pad .28 from −Y end. |
| UR_Lamp | .38 × .56 × .16 | B | glass | 60 | Warm downward full-cutoff head, cast cooling ribs and microprismatic lens. Pad centred on top. |
| UR_Pit | 1 × 1 × .12 | B | steel | 150 | Raised split tree grate above pavement. Root collar seat in centre at .12, split inward ribs, packed leaf litter. |
| UR_Trunk | .34 × .34 × 3.65 | B | timber | 100 | Ring-scarred salt palm. Basal flare tapers to top leaf boot, restrained lean returning to centre. |
| UR_Palm | 3.2 × 1.05 × 1.06 | B | timber | 100 | One fan tier. Lower fan seats on Trunk, second crosses at right angles on top of first. Rigid hub through centre. Arching pinnate fronds sprung from bottom hub, copper dead ends, torn leaflets with midribs. |

### UR_4 • Market apron

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Counter | 2.8 × 1.35 × .92 | B | timber | 100 | Reclaimed timber trestle stall counter, six empty trade sockets Slot01–06 in two rows on deck, brass balance hook. |
| UR_Tent | 0.065 × 0.065 × 1.38 | B | steel | 150 | One socketed upright, four per stall inset .06 from edges of Counter. Pinned top clevis. |
| UR_Fly | 3 × 1.8 × .32 | B | cloth | 60 | Stretched rain fly seated on Tent, tied corners and crossbars integral to fly, alternating patched gores, bowed valance and low runoff corner. |
| UR_Lantern | 0.28 × 0.28 × 0.31 | B | glass | 60 | Caged amber globe with wire guard and top eye at z .31, hung from low saddle or shop bracket. |
| UR_Crates | .66 × .54 × .81 | B | plastic | 60 | Scuffed stack of empty vented fish crates, nesting lips and broken handles. Salt crystals in hollows. |
| UR_Pots | .78 × .63 × .92 | B | concrete | 300 | Terracotta herb pots in a cement trough, chipped drain feet, wet soil and glossy curled leaves. |
| UR_Bags | .81 × .65 × .58 | B | plastic | 60 | Knotted refuse bags slumped into each other on damp folded carton. Stretch pale stress lines at knots. |
| UR_Bench | 1.8 × .65 × .88 | B | timber | 100 | Three reclaimed seat slats with scooped back, two cast shoes, patched mortise and polished front edge. |
| UR_Pillar | .66 × .46 × 2.45 | B | steel | 150 | Dead public terminal with ceramic shroud, cracked smoked touch plate, coin slot and torn paper backing. |

### UR_5 • Habitable envelope

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Deck | 1 × 1 × .2 | B | concrete | 300 | Precast floor cell with narrow soffit reveal, terrazzo wear and a sealed perimeter. Top walk plane at .20. |
| UR_Turn | .625 × .625 × 2.8 | T | concrete | 300 | L corner with two .25 thick arms on axes from centre to +X and +Y edges. Close central square. Pivot at wall intersection, local bounds −.125 to +.5 on both axes. |
| UR_Render | 1 × .25 × 2.8 | B | block | 240 | Lime render over hollow block with peeling tint and tidemark. Plaster the return indoors. |
| UR_Repair | 1 × .25 × 2.8 | B | block | 240 | Render interrupted by salvaged service patch and plugged holes, recessed junction cover. Keep both faces flush. |
| UR_Window | 1 × .25 × 2.8 | B | block | 240 | Sash between .9 and 2.25 high, inset security bars, sliding Glass and plastered reveals. Outer drip recessed. |
| UR_Pier | 1 × .25 × 2.8 | B | concrete | 300 | Precast wall blade with rebated vertical porcelain slip, brass cramps, weep slot and polished toe. |
| UR_Curtain | 1 × .25 × 2.8 | B | glass | 300 | Bronze mullions, dark recessed unit glass, bookmatched spandrel and backing tray. Half mullions meet at seam. |
| UR_Shop | 1 × .25 × 2.8 | B | glass | 300 | Shop window above tiled .38 riser, rolled slat curtain in head box. Shutter closes vertically over Glass. |
| UR_Ashlar | 1 × .25 × 2.8 | B | stone | 300 | White honed civic facing, thin gold pinstripe 2.1 above sill datum, recessed bronze anchor discs. |
| UR_Partition | 1 × .25 × 2.8 | B | block | 240 | Replastered partition with skirting, flush switch and conduit scar. Finish both ends for free termination. |

### UR_6 • Access and occupied rooms

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Entry | 1 × .25 × 2.8 | B | glass | 160 | Glass lobby leaf with bronze kick, flush pull and fanlight. Inward hinge on −X, clear width .90 and height 2.10. |
| UR_Roller | 1 × .25 × 2.8 | B | steel | 160 | Ribbed galvanised rolling door, guides, drum box and lifting handle. Animate slats into head leaving .90 by 2.1 clear. |
| UR_FireDoor | 1 × .25 × 2.8 | B | steel | 160 | Fire leaf with recessed closer and panic hardware. Inward swing around −X jamb, .9 by 2.1 clear. |
| UR_Stair | 1 × 3 × 3 | B | concrete | 300 | Compact concrete flight rising +Y from −Y with continuous nosing strip. 16 equal rises and steel stringers. Top tread flush. |
| UR_Guard | 1 × .08 × 1.05 | B | steel | 150 | Upper void rail. Expanded infill and flush end stanchions. Side anchors within rail footprint. |
| UR_Column | .55 × .55 × 2.8 | B | concrete | 300 | Square podium post, rounded arris, bolted head and stained impact band. |
| UR_Lift | 1.9 × .18 × 2.46 | B | steel | 150 | Sealed pair of decorative elevator doors, missing buttons, bronze jambs and welded stop. Back meets +Y. |
| UR_Desk | 2.6 × .82 × 1.14 | B | timber | 100 | Empty clerk desk with stone transaction strip, cable well and brass service bell. |
| UR_Rack | 1.7 × .74 × 1.85 | B | steel | 150 | Freestanding shop rack, dented shelf edges, four empty storage sockets Slot01–04 over two shelves. |

### UR_7 • Shop shades and upper galleries

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Shade | 3 × 1.55 × .34 | B | cloth | 60 | Three-bay rain awning with cantilever scissor arms. Head rail at +Y, dripping hem at −Y. |
| UR_Fascia | 3 × .12 × .46 | B | steel | 150 | Blank enamel sign band with exposed rails, paper ghosts and failed lamp trough. Bolt through +Y. |
| UR_Blade | .18 × 1.14 × 1.65 | B | steel | 150 | Projecting cabinet sign with amber translucent inset, hinged access, wall cleats at +Y. No lettering. |
| UR_Banner | .82 × .16 × 2.3 | B | cloth | 60 | Concord blue pennon on gilt bracket. Original sunburst encircled by seven stars, water-weighted fringe. |
| UR_Balcony | 3 × 1.08 × .18 | B | concrete | 300 | Shallow cantilever drying gallery. +Y shear plate, scupper exits at −Y, three recessed edge anchors. |
| UR_Rail | 3 × .1 × 1.05 | B | steel | 150 | Gallery guard with paired end posts and perforated sheet. Bolt line centred on base. |
| UR_Laundry | 2.6 × .5 × 1.54 | B | cloth | 60 | Twin footed uprights with lines and wind-clung wet linen. Feet on slab, slack unequal spans. |
| UR_AC | .85 × .46 × .62 | B | steel | 150 | Split condenser on rusted angle irons, Fan behind guard, hose trapped into +Y mounting face. |
| UR_Pipe | .16 × .23 × 2.8 | B | steel | 150 | Vertical storm leader with rubber coupling and wall clips. Drain via integral deck sleeves, wall at +Y. |

### UR_8 • Dead floors

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Spire | 4 × 1 × 3 | B | concrete | 600 | Porcelain-clad precast bay, inset nearly black glazing, recessed channels and fine stepped edges. Preserve two external fin seats. |
| UR_Stripped | 4 × 1 × 3 | B | concrete | 600 | Spire with missing glass lights, rails, dark opaque back pan and ragged insulation. Same external seats. |
| UR_Office | 4 × 1 × 3 | B | glass | 300 | Blue smoke curtain cassette, slender aluminium caps, blind stopped halfway, dark interior baffle. |
| UR_Walkup | 4 × 1 × 3 | B | block | 600 | Old render bay, two grilled openings, blocked vent, plumbing scars and a narrow integral drying ledge. |
| UR_Joint | 1 × 1 × 3 | B | concrete | 600 | Closed square corner drum with paired vertical gaskets and chipped ceramic wrap. |
| UR_GlassJoint | 1 × 1 × 3 | B | glass | 300 | Wraparound frosted glass corner with concealed backing, aluminium edge caps. |
| UR_Burnt | 4 × 1 × 3 | B | concrete | 600 | Fire-opened concrete bay with jagged jambs, rebar, and inset burnt floor return. Blacken void behind. |
| UR_Melt | 4 × 1 × 3 | B | glass | 300 | Gutted office frame, bent mullions, slumped seals, burnt deck and dark rear baffle. |
| UR_Ruin | 1 × 1 × 3 | B | concrete | 600 | Blasted square corner core, snapped bars, black slab edge and charred internal return for either corner. |

### UR_9 • Ceramic skeleton

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Lintel | 1.9 × .28 × .36 | B | concrete | 300 | Short porcelain spandrel cap between ribs, three brass retainers and rain slots. Heel against +Y. |
| UR_Fin | .42 × .68 × 3 | B | concrete | 300 | Continuous vertical porcelain blade, narrow nose, anchor heel against +Y. Two recessed bolt channels. |
| UR_Haunch | .8 × 3.6 × 3 | B | concrete | 300 | Deep thrust fin with curved weather edge, long ceramic scales and hollow drainage throat. |
| UR_Knee | .8 × 2.3 × 3 | B | concrete | 300 | Middle thrust fin, taper from long foot into narrow head, joint access at inside heel. |
| UR_Spur | .8 × 1.25 × 3 | B | concrete | 300 | Top thrust fin resolving into a thin spine, dark compressible joint against +Y. |
| UR_Belt | 4 × .48 × .36 | B | concrete | 300 | Horizontal ring cornice with brass drip and inset louvres, rear bolts against +Y. |
| UR_Crown | 4 × 1 × 1.4 | B | concrete | 300 | Ventilated crown parapet with slotted ceramic hood and louvred backing. Fit exactly over one bay. |
| UR_Tooth | 1 × 1 × 3.6 | B | concrete | 300 | Raised corner horn with concave rake, ceramic saddle and broken metal cap. Base matches Joint. |
| UR_Weed | 1.6 × .45 × 1.55 | B | timber | 100 | Wall-rooted fig fan and cascading vines, root cleat on +Y, leaves bleaching at tips. |

### UR_10 • Roofscape and service courts

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Cap | 1 × 1 × .2 | B | concrete | 300 | Weather deck with sealed bitumen surface and recessed drain grooves. Visible soffit below. |
| UR_Coping | 1 × 1 × .88 | B | concrete | 300 | Ballasted perimeter planter parapet, capped and finished on all sides. Low roots in joints. |
| UR_Tank | 2 × 2 × 2.55 | B | steel | 150 | Strapped cistern on angle cradle with stained overflow elbow and algae-dark sight tube. |
| UR_Plant | 2.8 × 1.6 × 1.42 | B | steel | 150 | Twin condenser bank, anti-vibration skids, corroded Fan grilles and foam-lagged pipe loop. |
| UR_Mast | 1.4 × 1.4 × 7 | B | steel | 150 | Abandoned lattice relay on ballasted frame. Misaligned receiver forks, broken coax and copper braid. |
| UR_Screen | 4 × .42 × 2.55 | B | steel | 150 | Blank peeling billboard on a narrow trussed curb, one broken corner and folded floodlight. |
| UR_Vent | 1.3 × 1.3 × 1.75 | B | steel | 150 | Louvered exhaust on a square flashed curb with fine bird mesh and missing slat. |
| UR_Thicket | 2.4 × 1.8 × 1.6 | B | timber | 100 | Wind-grown roof scrub on a fibrous mat. Anchored in cracks, overlapping leaf fans and dead central stems. |

## Reproduce and extend

From this folder on Linux run the following commands.

```sh
bash scripts/build.sh
build/street_cli 31 build/31.json
bash scripts/preview.sh
python3 scripts/audit.py
```

The build copies only the two supplied headers into a temporary include tree. The preview script also builds, writes three JSON exports, runs the envelope test, opens a fresh Blender scene per export and makes the six frames and sheet. Use Blender 5.3 with NumPy and Cycles CPU, then Python with Pillow and Inter for the type. The CLI accepts the full unsigned 64-bit decimal range. Use `toJson(seed)` for fresh output or `toJson(street)` after damage.

**Next production step.** Run UR_1 first. Test the actual wet crossing in a third-person camera before releasing the library to UR_2–10. Dry-fit the first real turn, shop door, stair, shell shoulder and cable span against generated positions. Then connect measured solids, empty stock slots, shell fire effects and instancing in the host. Merge distant shell faces for far views while keeping the index map for damage. Playtest a pursuit from the crossing through both stairwells, a broken pole in rain, and a burning crown seen from the opposite market.
