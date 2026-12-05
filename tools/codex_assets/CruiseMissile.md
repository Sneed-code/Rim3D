# CruiseMissile (budget 60k tris, 2048 textures + emissive, at most 3 materials). DETAIL IS THE PRIORITY.
Game use: the **cruise missile**, a huge long-range strike missile. It stands upright on a small launch platform
(another asset holds it), blasts off vertically on a booster, tips over into level flight, unfolds its wings and flies
in from a great distance to its target, where it makes a MASSIVE explosion. It is an object, not a creature. ORIGINAL
design (no real missile copied, no national markings or text other than small generic stencils and hazard stripes).
## Size and shape (real metres)
- **10.0 m long overall** standing on its tail: a **solid-fuel booster** (bottom 2.4 m, 1.05 m diameter, with a
  bell nozzle, 4 small booster fins, a separation ring with explosive bolts) under the **missile body** (7.6 m,
  0.9 m diameter, slightly squared-off "stealthy" cross-section with chines), an ogive **nose** with a dark sensor
  window, a flush **air intake** scoop on the underside (the side facing -Y), a dorsal spine with cable runs, access
  panels with screw heads, lifting lugs, an umbilical connector plate near the top of the booster.
- **Folding wings** (span 3.2 m when open), folded flat into slots along the body (they swing out 90 degrees after
  launch), and **four tail fins** at the bottom of the missile body (span 1.6 m, they flip out too).
- Paint: weathered **matte off-white / pale grey** body with a faded olive-drab band, a black-and-yellow hazard band at
  the warhead section, scorch and soot streaks on the booster from test burns, grime in seams, chipped paint at panel
  edges, a few hand-painted maintenance marks. Tropical: a little mildew in panel seams, humidity stains.
## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned)
- `Body` (missile body + nose + fixed parts), `Booster` (the whole booster stage; origin at the separation plane; it
  drops away after launch), `WingL`, `WingR` (pivot on each wing's hinge pin; rotate about Blender Z to open),
  `FinN`, `FinE`, `FinS`, `FinW` (tail fins, pivot at the hinge; flip out), `BoosterFin1..4` (fixed to Booster is fine,
  join them into `Booster`).
- Empties: `EXHAUST_BOOSTER` (centre of the booster nozzle exit, pointing -Z), `EXHAUST` (the sustainer jet's nozzle at
  the tail of `Body`, revealed when the booster drops), `MOUNT` (centre of the bottom of the booster, where it stands on
  the launcher), `NOSE` (tip).
- Emissive: a small red/white strobe lamp near the tail, the sensor window's faint glow.
- glTF actions (30 fps, for preview and for the game to play): `Deploy` 1.5 s (wings and fins swing open),
  `Stage` 1 s (the booster drops back 1 m and tumbles slightly, for checking only).
## Axis
Standing on its tail: `MOUNT` at the origin, the missile's long axis along **+Z** (nose up), the intake/belly towards
-Y. Write `rig.json` with every part's pivot and hinge axis and every empty (metres, Blender axes).
## Extra previews
`preview_deployed.png` (wings and fins open, booster removed, seen side-on as in flight), `preview_scale.png` with the
1.8 m human beside the full 10 m missile.
