from pathlib import Path
import json
spec="""The Lattice foot|0|A1 and the buttresses above the left viaduct in A2. Fit twelve 30° sectors centred on local +X. Use the tower axis as bottom pivot. Keep the occupied face clear up to 12 m. Assemble a sector pair at radii 47 and 51 m.
Podium|30° R47–51 H3|Porcelain|Sloping transfer drum with box webs, redundant jacks, cracked precast soffit and two copper scuppers.
Spring|30° R47–51 H3|Porcelain|Bearing block on the drum. Sliding shear pins and access doors. Socket Foot at the rib centre on top.
Rib|4×5×3|Porcelain|Split airfoil around a concrete core. Drive the ends along +X with two ring bones from the emitted radial pair. Flush joint and continuous fine gold chase.
Web|4×1×3|Glass|Recessed dark thermal break behind a rib. Opening for the outer condenser gallery and two missing panes with folded gaskets.
Nursery|30° R24 H3|Green|Wind garden sector. Perforated coping, soil basket and wind-bent dwarf fig with aerial roots outside the glass.
Relay|4×4×23|Trim|Hollow abandoned relay mast with staggered antenna ladders, missing feed, remnant dishes, crown obstruction bulb and Tip socket.

Seven silhouettes|1|A1 from left to right, plus the canopy growth in A2. Each mesh is one 30° sector centred on +X with the pivot on the stack axis, installed twelve times. Use the last Rib bearing at R34. Give each a tip socket, separate outer skin and stripped exposed back.
Lantern|R34 H26|Porcelain|Cylindrical broken lantern with glass galleries stepping up under a long lip and an inward needle.
Needle|R34 H35|Porcelain|Thin paired tusks flaring to different tips with three small maintenance bridges and twisted upper catwalk.
Sail|R34 H22|Porcelain|Concave blade driven sideways by wind, torn away on the inner edge to show cross ribs.
Fork|R34 H28|Porcelain|Bifurcated prong with one chipped horn. Vines hang through the negative space.
Halo|R34 H12|Trim|Projecting railway-like ring and instrument rail, cantilevered triangular frames beneath.
Steps|R34 H30|Porcelain|Five shrinking terraces with brass shoulder flashing. Uppermost garden overflows into the missing riser.
Helix|R34 H20|Porcelain|Twisted vane advancing one sector from base to tip. Match radial seams through a full revolution.

Hanging farms|1|A1 green bands across the middle distance. Test a 32 m run five storeys above a street. Plant trays mount on the positive Y side, facing out to −Y. Offset the drains between bays.
Garden|8×3×1.2|Mineral|Cantilever with hollow irrigation rail, black waterproof lip, roots and weep spouts. Soil sockets at ±2 m.
Tree|3.6×3×6|Green|Split rain tree with asymmetric wind crown, bracing rope, wet undersides and clumped leaf cards with midribs.
Vine|2×.7×7|Green|Hanging philodendron, attached at top centre. Keep woody runners against the wall with loose ends below.
Solar|4×2×1|Glass|Ventilated cell rack with laminated edges, isolated dead cell strings and a pivoting panel.
Cistern|3×2×2|Trim|Closed head tank, screened overflow, bolted split saddle, sediment paint and scale at the flange.
GrowBay|4×1×3|Glass|Stacked aeroponic racks glimpsed through condensation. Separate amber grow strip and pump cassette.

Palatine cap|0|A1 left. Make the gilded sanctuary read even over the harbour. Join 24 radial sectors centred on local +X about the bottom axis, radius 24 m. The finial occurs once. Gold is metal with fine hammering. White stone uses Mineral with mica flecks.
Drum|15° R24 H9|Mineral|Paired clerestory arch with bronze mullions, glazed reveals, ribs seated into a thrust ring.
Dome|15° R24 H20|Trim|Raised gold meridian rib and overlapping curved scales stepped toward the oculus. Leave a 1.8 m central opening.
Finial|4×4×9|Trim|Copper lantern stack with pierced weather hood, star-ring fret and gilded needle, centre seam hidden under flange.
Apse|8×5×9|Mineral|Half-round outer chamber with shallow scallop vault and drain chains. Flat back mates to a marble wall.
PalaceRoof|8×8×2|Mineral|Accessible parapet roof with mosaic sumps and gold coping mitres. Walk surface at zero.
Shield|15° R160 H160|Glass|Shield field sector with smooth tangents, depth fade, subtle grazing interference and independently switchable emitter. No opaque facets.

Commons Square and formal gardens|4|A2 behind the approach stalls. Respect the 30×20 town hall reservation and 70×50 square. Frame the central opening. Keep a 2 m pedestrian lane and a .5 m plinth datum.
Arcade|6×8×10|Mineral|Covered walk with buried footing, flared pier, service seams, recessed rib lights and stained overhead transverse beams. Match 6 m neighbours.
Stair|6×2×.5|Mineral|Four shallow fluted treads to the bronze entry. Provide a recessed central mat and a matched threshold.
Fountain|6×6×2.8|Mineral|Two shallow bowls with brass spouts, worn sitting lip and separate water planes below the overflow.
Hedge|4×1.2×1.5|Green|Box-cut tropical hedge in a fluted stone planter, clipped twigs and ragged new tips breaking the edge.
Canopy|6×3×1|Glass|Clinic entry visor anchored at back centre. Tension rods, bronze edge gutter and opal light diffuser.
Bell|2×2×3|Trim|Open civic bell on bronze trunnions with separate clapper and yoke. Retain the clock cupola clearance.

Headland defence|4|Concord only. Present from the approaches and from a landing shuttle. Make blue enamel and polished brass details. Keep the gate profile compatible with CT_25.
Redoubt|8×5×9|Mineral|Battered revetment, protected embrasures and rain channels. Rear walk at 6 m.
ShieldBase|6×6×12|Trim|Fluted emitter pedestal with split insulator stack and cable vault. Socket on axis above the corona ring.
SkyGun|5×5×4|Trim|Rotating twin sky cannon with recessed recoil sleeves, folding covers and traverse trunnions.
Pad|8×8×.45|Mineral|Shuttle apron tile with folding tie-downs, jet polish and two recessed inset lamps. Top at zero.
VaultGate|6×2×6|Trim|Sleeper gate of interlocking ceramic leaves and counterweight guides. Split at the centre. No symbols.
Mooring|2×2×1.4|Trim|Shuttle restraint winch, retracted tether drum and separate emergency release cover.

Kessa hard edge|0|Atlas river, 70 m navigable width. X follows the bank and −Y faces wet. Origin at top coping centre. Preserve a black waterline 2 m below. Salt should bloom through patched joints.
Quay|8×3×9|Mineral|Sheet pile toe and concrete head with ladder pocket, old tie holes and rubber wear.
Bollard|1×1×.92|Trim|Twin horn bollard with ring pull, bedplate and polished hawser grooves.
Fender|3×3×6|Trim|Dolphin with sacrificial rubber ladder rings, bolted straps and tyre scars.
Drain|4×3×5|Mineral|Outfall with swung flap, headwall and rotating trash grate. Seat in a quay cut.
Pontoon|8×3×1|Grain|Tied floating landing with sealed drums, folded safety ladder and two cleats. Pivot at water.
Gangway|8×2×1.4|Trim|Perforated ramp between quay and pontoon. Hinge at landward end and rollers at foot.

North Bridge and storm barrier|7|A3 over the lane, A1 across the bay. Run +X with bottom pivots. Seat CT_X_Deck on bearing datum. Do not duplicate the deck or highway pier.
Crosshead|4×18×3|Mineral|Paired salt-proof saddle over river bent. Five crush pads and a missing panel exposing tendon ducts.
Bent|5×12×11|Mineral|Twin chamfered marine legs on a rounded pile cap. Tide band wraps both legs.
Turbine|8×18×14|Mineral|Storm wall cell with gated turbine throat, segmented runner, replaceable bulb and boat-side service port. Road seat at local 14 m.
Sluice|8×18×14|Trim|Rising tide door with racks, brass height ticks, separate leaf and raised apron hatch.
PierWalk|8×1.4×1.5|Trim|Maintenance grating and handrail with folding joint clearance, snap sockets at ±4 m.
UnderLight|1×.6×.6|Glass|Bridge work light with ceramic shield, cage, transformer and separate amber lens.

Water transport|7|Harbour craft. X points toward bow. Waterline at zero, helm and engine separate from hull. Taut moorings, anti-fouling band, chipped paint and mismatched deck repairs.
Skiff|5×1.65×1.6|Grain|Shallow lagoon punt with ribbed chines, sculling notch, patched awning and coiled painter.
Taxi|10×3×3|Glass|Low canopy passenger launch with side steps, sliding section and paired duct outlets.
Ferry|22×7×6|Trim|Double-ended commuter ferry with end ramp, window gaskets, roof vents and worn boarding rails.
Trawler|15×5×7|Trim|Net gantry, drum, deck hatch, foam collar, bow winch and hung float chain.
Barge|24×8×3|Trim|Cargo lighter with recessed wells and locking cones for two 20 foot containers side by side.
Net|2×1.3×1.2|Fibre|Tangled net bundle over a draining tray. Vary the corks and splice colours, leave a wet trailing end.

Drowned Coast|7|A1 foreground. Show at 3 m above water and from a boat. Water at −2 m. Keep pile and deck joint exposed beneath huts. Use wet Grain, Trim and Fibre.
Pile|.42×.42×4|Grain|Scarfed mangrove pole with steel shoe, bivalve band and top saddle.
Plank|4×2×.25|Grain|Uneven boards on two bearers, nail splits and one through-gap for drainage. Top at +.25.
Tin|2×.2×3|Trim|Corrugated scrap wall on paired battens, rust holes and soft tar repair ends.
Roof|6×6×1|Trim|Raked patchwork roof with alternating seams and weighted edges. Four corners align tin walls.
Hotel|8×2×3|Mineral|Resort loggia with slumped outer balustrade and salt-spalled sun hoods. Leave rear face open for walkup.
Reef|5×4×3|Mineral|Slipped slab supported by broken columns, exposed corroded rod and oyster colonies.
Breach|8×4×6|Mineral|Torn sea wall end, exposed stepped core, improvised dinghy cleat and toppled post.

Sunhouse|0|A1 front right. Six units, only two hot. Build twelve sectors centred on +X with an axis pivot. Leave the service apron clear. Match 3 m pipe rack height.
Skirt|30° R29 H18|Mineral|Bunkered plinth sector with inspection corridor and a protected intake grille.
Reactor|30° R29 H29|Porcelain|Dull segmented containment dome with welded plates, inspection ring and restrained thermal discolouration.
Stack|5×5×48|Mineral|Tapered exhaust with caged ladder, wind bands, platform, isolated red obstruction lamp and flue socket.
Condenser|8×5×6|Trim|Two enclosed fans, motor housings and pollen-stained cooling fins. Separate rotors.
Rack|8×3×5|Trim|Trestle and insulated steam return, sagging tray, split insulation at the union. Snap pipes across ends.
Turboset|8×4×4|Trim|Enclosed standby turbine, shaft guard, replaceable generator and vented attenuator.

North Arm transfer|7|Atlas North Arm. Use 6.058×2.438 m and 12.192×2.438 m outside plans. Long direction X. Bottom centre locks and top pick sockets on all freight.
Box|6.058×2.438×2.591|Trim|Short ribbed container, door cams, rubber seals and forklift pockets.
LongBox|12.192×2.438×2.591|Trim|Long container with strained side, corner castings and paired locking rods.
Crane|16×12×50|Trim|Rail-mounted quay portal, glazed cab, cantilever and counterweight with separate wheels. Hook travel socket.
Spreader|6.058×2.438×1|Trim|Telescoping spreader with pendant cables, locking pins and four safety flags.
Rail|8×3×.45|Trim|Embedded wharf rail pair with recessed fasteners and worn casting channel.
ColdDoor|4×.5×4|Trim|Insulated double slider with top runner, rubber strips and salt crust around defrost drain.

Fray perimeter and haul line|0|6 m wall road and the separate cable car above the palace. Distinguish patched scrap from Reach replacement terminals. Check the line through a pair of saddles.
Rampart|8×4×6|Mineral|Repaired rampart segment with steel access step, firing slit, parapet and optional torn repair mesh.
WallTower|6×6×10|Mineral|Corner observation post, shutter view slots and rain canopy. Bridge to the 6 m walk.
Haul|8×2×.12|Trim|Twin carrying cable and traveller line, served splice variant with aligned bundle sockets.
Saddle|4×3×18|Trim|Tapered tower with sheave beam and guides, keep cabin swing volume clear below.
Cabin|3×2×3|Glass|Two-bench suspended cabin. Pivot at grip, split side door, isolation buffers and worn boarding step.
Terminal|8×6×5|Trim|Covered terminal with bull wheel, brake and detachable boarding fence. Stop socket on upper tangent.

Harbourside trade|0|A3. These supplement the CT_28 carts. Work at hand distance under hot bulbs. Goods sit on the counter at .92 m. Include inventory sockets. Reuse Fibre, Grain and Trim, add one TC_Catch set for iridescent skin and crushed ice.
Catch|1.2×.68×.23|TC_Catch|Sea fish in chipped ice on a pressed tray. Separate three sale portions and drainage grate.
Stockpot|.55×.55×.48|Trim|Rolled stainless lip, battered lid, bamboo handle and soup surface with steam socket.
Stool|.42×.42×.71|Grain|Worn high stool with splayed legs and foot ring, scuffed ends and pegged seat.
Produce|.72×.48×.33|Fibre|Woven fruit flat with patterned weave, bruised skins and two removable bunches.
Awning|4×2.6×.65|Fibre|Tarpaulin slung from the upper rear edge. Scalloped rain pocket and seam repairs with two low ties.
Umbilical|8×.46×1.2|Trim|Dense sagging cable bundle with clip-on splitters and two draped extensions. End sockets level with top pivot.

Street information and rescue|0|A2 and A3. Generic blank panels, physical shade hoods, localised glow. The blue strip identifies civil service. Keep a 1 m clear route at every doorway.
Shelter|4×1.8×3|Glass|Bus shelter, cantilever glass, isolated route display, rain streaks and narrow perch.
Hoard|8×1×4|Trim|Blank podium display, rear work rail, tied cable and torn billboard backing.
Kiosk|2×2×3|Trim|Fold-out trading hatch with counter, shutter springs, breaker and stool clearance.
Sign|1.5×.2×.75|Glass|Backlit transit arrow panel with masked diffuser, edge clips, paired mounting holes and dim backup row.
FireFlight|2×4×3|Trim|External return flight, guarded landing, wall plates and detachable bottom ladder.
CallBox|.45×.25×1.4|Trim|Watch call station with ceramic intercom, mechanical help paddle and rain cover.

Water and waste|7|Highgarden dam, desalination coast, lagoon and sewage works. Run trunk service through ±X joints. Dirty high-water marks distinguish outfall from potable line.
Dam|8×8×12|Mineral|Buttressed dam segment, spill lip, cut ladder and debris comb. Separate upstream stop.
Pump|4×2×2|Trim|Centrifugal pump on grout plinth with flexible coupling, casing flange and bypass.
Membrane|6×2×3|Trim|Desalination cartridges, pressure headers and sample taps. Replaceable end caps.
Clarifier|12×12×3|Mineral|Settling tank with rotating radial scraper bridge and dark overflow channel.
Outfall|8×2×2|Mineral|Flared pipe with deformable flap valve, inner algae band and anchor blocks.
Crusher|6×4×4|Trim|Salvage compactor throat, chain curtain and trapped scrap. Ram independent of shell.

Furnace workshops|11|Hot sawtooth workshop bays at the south coast. Fit a 4 m frame and continue the process line through two bays. Avoid yellow safety slogans.
Saw|8×8×3|Trim|Sawtooth truss roof with north clerestory and bolted valley gutter.
Silo|6×6×15|Trim|Raised conical hopper on legs with a dust sock, slide gate and side ladder.
Press|4×3×4|Trim|Flywheel stamping press with mesh guard, die table and isolated ram.
Mill|4×2×2.6|Trim|Sliding enclosure mill with flood coolant tray and blank pendant screen.
Conveyor|4×1×1.2|Trim|Cleated belt with curved return, textured roller and tail grille.
Kiln|8×4×4|Mineral|Refractory hearth door, thermal seams and clinker trays. Independent internal emissive.

Clinic, Watch and guild interiors|15|Use the UR inner room grid. Present a 6×6 room at night with the door open. Keep floor clutter within each footprint. Use Slot empties for hand items.
Evidence|2×.65×2.2|Trim|Lockable mesh evidence cabinet with two hinged doors and six trays.
ArmRack|2×.65×2|Trim|Rubber-lined shield cradles and helmet shelf, straps separate from frame.
Exam|2×1×1.4|Fibre|Articulated examination couch, sealed seams, foot actuator and instrument arm.
Dispensary|2×.7×2.4|Glass|Climate cabinet for lumen vials with gasketed door and capsule slots.
Archive|2×.8×2.6|Trim|Secure cartridge wall, ribbed pulls, removable archival drawer and worn index rails.
BenchSeat|2×.6×1.2|Grain|Galleried court bench with brass arm ends, low kneeler and carved seat edge.

Field and fringe|0|Eastern plantation, paddy and roadside encampment. Fit terrace edges to uneven ground. Use the Green set for foliage and show root clumps on the shade side.
Bund|8×1×.55|Mineral|Compacted paddy dyke with grass tuft breaks and a gated notch.
Rice|2×2×1.1|Green|Irregular planted rice clumps, bent seed heads and waterline stalks.
Grove|4×4×5|Green|Fruit tree on forked trunk with uneven fruit clusters and exposed buttress roots.
Polyhouse|4×4×4|Glass|Vaulted glasshouse grid, separate louvre and drip irrigation hose.
Burner|.7×.7×1|Trim|Cut drum heater with curled lips and soot holes, cold and lit insert.
Scrap|4×4×2|Trim|Compacted salvage mass, tangled sheeting and crushed coils. Three removable salvage nodes.
"""
jobs=[];seen=set();catalog=[]
for i,job in enumerate(spec.strip().split('\n\n'),1):
 header,*rows=job.splitlines();name,dep,note=header.split('|')
 k='TC_'+str(i);jobs.append(dict(job=k,needs=['TC_'+dep] if dep!='0' else []))
 assert 5<=len(rows)<=8
 text=f'# {k} · {name}\n\n{note}\n\nDeliver one GLB per row. Use the ID as root and filename stem. Dimensions are metres, X along the run, Z up, −Y toward the street and origin at bottom centre unless stated. R denotes radius. Keep a fixture or articulated insert on its own pivot. Record each interface and moving node in the manifest. Material names below refer to T_UR_ sets unless marked TC. Show the stated assembly in addition to isolated views.\n\n| ID | Envelope | Finish | Construction and interface |\n|---|---|---|---|\n'
 group=[]
 for r in rows:
  id,xyz,m,d=r.split('|');id='TC_'+id;assert id not in seen;seen.add(id);group.append(id)
  text+=f'| `{id}` | {xyz} | {m} | {d} |\n'
 Path('jobs/'+k+'.md').write_text(text)
 catalog.append(f'| [{name}]({k}.md) | {", ".join(group)} |')
Path('jobs/jobs.json').write_text(json.dumps(jobs,indent=2)+'\n')
Path('jobs/README.md').write_text(f'# Remaining city library\n\n{len(seen)} additional meshes in {len(jobs)} batches. Reuse UR and SR directly for the main walls, street and shops. The existing town hall and frontier plans are preset dependencies. CT_20, 21, 24, 25, 26 and 28 stay with their assigned artists.\n\n| Batch | Mesh IDs |\n|---|---|\n'+'\n'.join(catalog)+'\n')
