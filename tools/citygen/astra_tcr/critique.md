# Thalassa review

Each comparison uses the original survey cameras. The left column is A1, A2 and A3, and the right column is the corresponding render. Changes here apply to city assembly. Source GLBs and gameplay actor populations are outside the edit set.

## A • Form and placement

[Initial build](compare_A.png)

* A1 has a much larger palace and tall spires spanning the sky. In the survey, the headland sits farther away, the coast dominates, the towers overlap and the distant ridge floats in bright haze. Keep the locked cameras and the 5 km plan. Increase definition at the crown bearings, draw the ribs continuously and break up the coast roofs and open water with real roofs, ridges, piers and boats.
* The field over the palace breaks up into black dots, and the preview hall mass hides the drum foot. Use the actual shield geometry with an optical rim, recess the hall lid and expose its terrace.
* A2 shows a longer viaduct, more open sky and a crowded square. The supplied western walk ends abruptly before the camera. Its service line hangs out past the stone. The close vendors run into the arcade supports. Continue the covered approach along the street, tuck the cable against the edge, pull tables clear and strengthen the entrance lighting. Seat the bell over the tower.
* A3 shows flared towers. The market cull retained disconnected floor rings. Preserve distant ribs and crowns. The straight bands of identical lamps and bright blank signs make the lane too ordered. Vary the lamp height and elevation of stalls, keep the real blade and fit it to projecting brackets. The nearest fish is cut off, bring out additional stock at the row ends without blocking the aisle. Maintain the surveyed six metres of walking space.
* C3 has a flat wall behind a curved drum, projecting above the occupied floors at both sides, and a transformer on the arrival path. Curve the shopfront around the drum and suppress bulky services on access spurs. Raise the soffit light so the service gallery and dark entry read separately.

## B • Surface and light

[Form corrections](compare_B.png)

* A1 still has a pale grainy dome. The stochastic shader samples the field several times. Use continuous additive grazing emission and remove scattering at normal incidence. The Ring disappears against the buildings, the ribs read like the brown cores and the water is too flat beyond the huts. Restore interrupted deck-edge light, add reflected luminance to the ceramic strips and increase the swell normals. Retain the supplied maps. Cool the distance haze, darken the cloud base and warm the gap at sunset.
* A2 has too little blue light on the upper stone. The windows are bright relative to the clock, the glazing ground reflection is blurred and the foreground stalls lack the detail of the trading lane. Bring stock onto those counters. Give the square a cooler sky fill and tighter highlights in puddles, with the coat interrupted by the paver joints.
* A3 now has complete towers, but all blades are green, lamp cables are too uniform, and the reflected light stops short of the far doorway. Use the blade face's instance tint with amber, jade and vermilion. Lower diffuser glare and add cooler light to the threshold. Desaturate the deep sky. Restore contact between raised paving, joints and the scanned surface.
* C3 now has a clear entrance. At this distance the bearing sector is still switching to the clustered mesh based on tower-centre distance, causing faceted metal bands. Include its 51 m radial extent when selecting full geometry.

## C • Inspection

[Inspection comparison](compare_C.png) uses the warm low sun with a neutral sky rig for the right column. [Three lights](inspection/lights.jpg) are hard noon, soft overcast and warm dusk from left to right. The inspection unit is the assembled city, with the two detail cameras and the original pedestrian views for checking the fit of the kits.

* A1. The field now has a clean edge and the bearings and crowns read separately. The inspection dusk is dark across the lagoon and the higher floors stand out more than their feet. Keep the higher sky fill and cloud bank on the production camera. Strengthen the deck trim and refine the tonal separation of the submerged towers from the shore.
* A2. The clock and rail are legible. Smooth foreground reflection patches dominate the broken stone joints. Tie the water roughness to the scanned height and break the pools near the arcade. The towers conceal the far skyline from this locked viewpoint. Keep their addresses.
* A3. The generated blades are still predominantly green. Multiplying the saturated atlas channels loses the red. Drive lens colour with the atlas luminance and the per-instance palette, preserve the actual printed mask and use cooler light at the back of the lane. The market cables appear too regularly spaced. Move individual service spans to clear the lit bands.
* Tile inspection. B3 shows a blank rectangular garrison roof in the park. Give it a perimeter parapet with corner shelters, raised plant and a sheltered central roof garden, retaining its four occupied floors. C3 and C4 show a dark ribbon of road with little edge contrast, and haze obscures the western crowns from C4. Light the exposed rail, keep shadow at the soffit, thin the C4 distance veil and separate warm and cool lamps at block scale. Roof colour across Harbourside is too even. Vary its sheeting by parcel.
* C3 street. The full sector now shows individual dark gallery openings in all lights. The right planter reads as a thin slab extending from off frame. Give each projecting farm cassette a return beam and outriggers back to the recessed core, keeping its soil and existing weep outlets visible.
* C4 street and [counter at native size](build/C/counter_before.png). Blue and white speckles under the first lantern track a steam volume. Sample its integrated warm source, with soft falloff in the plume, to avoid point-source scatter noise. The counter shows the **back** of the shop, and a parked scooter crosses the next food cart. The original two-bank transform reversed the frontage normal. Use opposing true quarter turns, filter ShopRow verge clutter on the vendor reservation, and keep the neighbouring sign and shop glass. Retain v1 indexing on legacy recipes. Recheck this camera after the correction.
* [Entrance at native size](build/C/entry_before.png). The dark door glass has pinhole noise, and the gold rings still show their polygon edges. Keep the UR image and tint, use opaque reflective glass in front of the unlit interior, remove the reflected point-light discs, increase the radial tessellation and profile both ring shoulders. Verify against the same soft light.

Reopened the corrected [counter](inspection/stall.png) and [entry](inspection/close.png) at 1600 × 900. The scooter and pinholes are gone, the steam resolves against the mullion, and the profiled bands now turn continuously. The corrected market has both shopfronts facing the lane.

Pass D needed: repeated pale hotel ends read as solid white blocks on the lagoon and B3, local roads vanish between the lights at night, the close C3 ribs show black triangular patches, and the market cable and blade share an attachment line.

## D • Foreground silhouettes, night lighting and fixture clearance

[Pairs after C](compare_D.png). Check only the areas named below.

* A1 and the near edge of [B3](build/D/B3_day.png). In A1 the wrecks have open, dark bays and slanting floors, with rubble and wakes breaking up the surface. The survey hotels have a bright uninterrupted stack of identical slab ends. The roof greenery sits over the centre of the original plot as the roof shifts sideways. Tilt the frame as a unit, expose the structural bays on all four sides, put the planters on the actual surviving roof, weather the bay faces and add low wash around the reef. Break up the flat foreground water with wind bands, hull wakes and changes of depth. Keep the distant representation beyond the lagoon.
* [Night grid](build/D/C3_night.png). Light dots show almost no spill, the ground reads as black between the houses and the windows share one colour. Project pools on the receiving ground from the exported lamp heights, temperatures and outputs. Lift blue ambient light on roofs and alternate window colours by facade. Retain the day lighting.
* A2. Against the clock the planted ledges of the two background buildings have pointed polygon clumps. Use the garden kit's tree and vine instances for these silhouettes and let the upper windows recede in blue haze. Preserve the arcade, clock and fountain.
* [C3](build/D/C3_street.png). The white sleeves of the first rib courses resolve into triangular dark gaps above the spring seats. Compared with the TC_1 assembly the sleeves should be closed and the seams should run along the load path. The closest rib is already farther than the prop cutoff. Keep the full profile and UVs over the whole visible flare.
* A3 and the [C4 approach](build/D/C4_street.png). A line of red crates cuts across the last pitches and leads into an unlit space. Use small separated deliveries beyond the final counter, reduce the glare from the shutters and restore pools of light at the exit. In the exported market the blade supports and string ends share the same station, causing the wires to intersect the blades. Move the blade mounts longitudinally, check clearances in both banks and keep the centre aisle open.

The corrected [C3](previews/C3_street.png) resolves continuous rib cladding. [B3](previews/B3_street.png) has planted ledges against a cooler sky. [A3](previews/market.png) has separate stacks beyond the stalls and a lit exit. The expanded C4 comparison found exactly nine changes, each a sign mount moving 0.8 m. Both compilers passed the new clearance test. Light now reaches local streets in all three night views. The tilted hotel frames and the boat wakes are visible in the [revised aerial](build/E/city.png).

Pass E needed: the foreground stilt settlement in A1 and along the bottom of B3 breaks into repeated squares of four red, blue or white roofs. The deeper bays of the wrecks read almost black in the sunset.

## E • Stilt roofscape and marine exposure

[Paired views after D](compare_E.png). Retain A2, A3, the tower entry, both C3 and C4 tile pairs and the market approach. The street and tile light fixes hold up at presentation size.

* A1 and [the western tile](build/E/B3_day.png). The painting has smaller irregular sheets, rebuilt roofs, working decks and pilings, with exposed gaps between groups of huts. The current hut masses run right up to each other and overhang their parent decks. Partition their own plots into unequal sheds with access alleys, pile lines and railings. Vary roof heights and ridges and break up steel and rust with scanned sheets, repairs, vents, shade roofs, nets and open working areas. Keep the surveyed boardwalks and all plot boundaries.
* A1. Lift the salt concrete on the exposed gallery lips but keep the unlit corridor dark. The wakes in open water are distinct. At the wrecks the edge is still abrupt. Extend broken shallow rubble and foam beside the foundations where it clears the jetty.

The [final aerial](previews/city.png) now shows exposed loggias with a lighter salt edge. The water breaks up around the foundations, and individual work platforms interrupt the roof runs. In the [day](previews/B3_day.png) and [night](previews/B3_night.png) views from the west, small roof repairs, wood and rust replace the four equal patches. Reopened the three assembled comparison sheets after these three renders. The other eight plates carry forward unchanged.

Stop: five passes completed. The original and extended acceptance checks pass. The remaining visible differences are recorded below.

## Left for a follow-up

* A1 has a much closer foreground, taller headland, denser interlocking shanties, more irregular forest and a larger palace relative to the city. The Sunhouse and bridge are more prominent and the high road rides across a larger group of towers in the picture. The locked viewpoint sees the actual distances and deck heights. The survey grid is still visible around the lagoon. Tree crowns, the port cranes, boats, hills and eastern industrial masses read more geometrically than the painting. The coast, vessels and plant here use generated geometry pending the corresponding kits.
* A2 shows sky between the spires, a curving viaduct and a taller occupied civic hall. The surveyed southern approach looks into a wall of towers. The arcade follows its actual prescribed line. The clock hall stands in for the host preset. The higher facades still repeat at this angle, and the square is quieter and cleaner than the reference.
* A3 has a darker, busier centre with people overlapping the stalls, thicker cooking vapour, more irregular lamps and less exposed pavement. The clear lane and unoccupied interiors make the repeated evening stock and a few blank light boxes obvious. The pale reflections extend farther down the centre than in the painting. The survey exports fixture locations. Actors, changing inventory and vehicle movement belong to the host.
* [NEXT](NEXT.md) identifies specific kit and rule changes for each comparison. The three-light images are the pass C inspection record. The presentation sheets use the latest accepted renders from fresh imports.
