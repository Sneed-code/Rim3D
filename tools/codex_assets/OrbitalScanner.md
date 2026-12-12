# OrbitalScanner (budget 35k tris, 2048 textures + emissive, at most 3 materials)
Game use: the **orbital scanner**, 2x2, an outdoor dish that finds orbital sites the colony can fly to (it does not
work under a roof). Setting note: late-game **skyhull** (a flying colony base: a slab of colony lifted by a lift engine and pushed by thrusters, which can also dock at an orbital platform). Spacer-industrial, heavy, serviceable, colonist-maintained: worn paint, scuffs, heat marks, tropical grime. ORIGINAL design, no real spacecraft or game copied, no text beyond small generic stencils and hazard stripes.
## Size and shape
- Footprint **2 x 2 m**, ~**3.2 m tall** with the dish up. A concrete-and-steel plinth with an equipment box and
  cable runs, an **azimuth turntable**, a yoke holding a **1.8 m parabolic dish** (ribbed back, mesh-panel surface,
  three struts holding a feed horn at the focus), elevation rams, a small secondary horn antenna, an aviation lamp.
- Emissive: equipment box lamps, the aviation lamp (red).
- Materials: weathered white-grey paint, galvanised steel, rust streaks from bolts, tropical mould on the plinth.
## Parts
`Body` (plinth, box), `Turntable` (everything that turns about Z: yoke and dish; pivot on the turntable centre),
`Dish` (child of Turntable: dish, feed and struts; pivot on the elevation axis, tilts about X; at rest pointing 45
degrees up towards -Y).
## Axis
Building convention, centred, bottom at z = 0, the equipment box facing -Y.
