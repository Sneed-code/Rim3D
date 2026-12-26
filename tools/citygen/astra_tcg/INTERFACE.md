# Thalassa 3 · planted skyline and Sunhouse

Work in `out`. The shared reference and job directories point back to TC_0. Keep the TC_G sibling links intact, including the TC_R baseline and completed TC_11. Scans are read from `/work/scans/polyhaven`. Supplied GLBs, atlas files and mesh hierarchies remain authoritative for movable parts and destruction. See [module index](data/cities/modules.json) for the source paths, declared bounds, intact triangle counts and local socket data.

## Reproduce

```bash
mkdir -p build tiles pieces textures inspection previews passes
python tools/cooling.py
python tools/catalog.py
python tools/validate_cell.py
bash tools/check_build.sh > build/validation.log 2>&1
python tools/validate_layout.py > build/regression.log
blender -b -P tools/base_cache.py > build/base.log
blender -b -P tools/cache.py > build/cache.log
python tools/mips.py
blender -b -P tools/verify_cache.py > build/verify_cache.log
bash tools/plates.sh
python tools/accept.py
```

Rebuild caches into a clean build directory after changing source assets. The renderer skips existing plates. The review comparisons are historical and remain in the output. Supply a fresh output name to repeat a single shot, for example `tools/run market night 1600 10 build/repeat`. The inspection and presentation plates use fresh Blender processes. The engine needs the original GLBs and kit textures. The Blender cache contains only the assembled intact state, joined in asset space for instancing.

## Coordinate system

All positions are metres, Z up, with positive angles counterclockwise seen from above. GLB import converts from Y up. A plot's local origin is its left front corner. Subtract half of its surveyed width and depth, rotate by its yaw, then add the pad position and elevation. The facade fronts toward local −Y. All axes and adjustment fields refer to this converted space.

The build check also writes the drawing layers using tools/export.py and compares them against Clang. Keep code/ShopRow.cpp in the build. Its explicit draw order preserves GCC signs and AC units across both compilers. The 25 two-character JSON files remain the full layout. Run `build/city pieces C4 C4.HA.L15` to expand the market, including supports, hit points and damage. The matching `.layers.json` files are disposable compact drawing lists. They carry the mesh ID, x, y, z and yaw followed by any deformation data. Regenerate them after layout or damage changes. They omit invisible interiors and subpixel details. The Palatine lock remains at recipe 2. New buildings use recipe 3. Preserve the original recipe alongside any saved damage indices.

### Placement extensions

* An installed linear fixture lists mesh, station x and y, base elevation, tangent yaw, chainage, running elevation, left offset, along offset, extra yaw, pitch, transverse scale, vertical scale and rise correction per local metre. Apply offsets in the original tangent frame and rotate the object by tangent plus extra yaw after local pitch. Legacy street fixtures omit the extension, which defaults to identity. The 24 m deck contracts transversely to match surveyed 18 m reservations. The North Bridge and storm deck bearings are at 14 m, the asphalt at 15.85 m. The station platform and canopy share the same base. Use the maglev pier height to adjust its straight stem at runtime.
* A block piece keeps mesh, x, y, z, yaw, hit points, parent, maximum hit points and shell fire multiplier. A rib's appended pair gives the lower and upper ring radii. Its pivot is already translated to the lower radius. Drive Ring1 by their difference in local X. The drawing layer applies the equivalent height-dependent shear. For sector mounts, apply radialShift in horizontal polar coordinates before yaw. Keep the pivot fixed at the tower centre.
* Apply the optional scaleY to a lantern cable before rotating it. Its origin is at tassel level. Shift the Weeps insert and its descendants by weepsX in the tray frame when instantiating the live garden. The static preview retains the joined fittings. The host controls power, water, cover, inventory, rain, traffic and actors. Exposed ground receives the wet coat. The existing wet parameters remain on every plot.

### Recipe 3

Use `build/city drawing C3` for the installed drawing layer, or `build/city pieces D1 D1.FU.L36` for the indexed live Sunhouse. Use the same CITY_SEED for layout and drawing. Drawing rows retain optional fields after yaw. For object metadata apply scaleX, scaleY and scaleZ in local axes before rotation. Missing scales equal one. Read all names in the module index plus UR and SR from the base kits.

* Each high rib row carries [bottom radius, top radius, relative yaw in degrees]. At normalized course height t, rotate the local section through t × relative yaw. Translate it along the chord from (bottom radius, 0) to (top radius × cos(turn), top radius × sin(turn)), subtracting the first endpoint because the pivot is already translated. Then apply the row yaw. The two ends agree with the adjacent courses. The bearing height is 18 m and the final rim has a 34 m radius. Sector repetition is 30°. The crown has its own yaw. The radially displaced nurseries sit on local transfer plates that extend to the outer edge of each sector.
* A planted storey includes full trays, two root seats, low companions and top-pivoted trailing plants. Successive groups of four bays climb in 3 m steps. This provides four storeys of clearance between plantings on the same vertical line. Shoulder and roof planting use the actual setback profile. Linear fixtures on the two elevated routes retain the original station frames and use the 14-field format.
* Each reactor and skirt pair shares an online flag. Disable the Throat emitter in the four standby units. Keep obstruction lights on. For active outlets, apply the instance scale to the Flue or Mist socket before spawning steam. The preview builds a bounded volume with height-dependent wind and dilution. Service light offsets in the plot are relative to the yard centre.
* The new GLB is a static intact cell. All 751 construction ranges in pieces.json are triangle offsets and counts local to the indicated glTF primitive. POSITION is in glTF Y-up metres. UV0 drives the scanned colour, OpenGL normal and ARM sets. Use the embedded wet texture or the loose identical mask times COLOR_1 blue, rain and the plot wet rule. UV seams follow the poured courses and structural joints. The CC0 source sets are concrete_wall_005 and green_metal_rust under /work/scans/polyhaven. Shared kit geometry and textures remain external.
* `city` uses the illustration staging in tools/lagoon.py. `survey`, B3, C3, C4 and all close cameras read true metre coordinates. Staging moves the seven landmarks, the court and Sunhouse, raises the Ring, widens the skyline silhouettes and dresses the reef for the painted composition. It never writes to the survey. Linked assets use clustered distant meshes, canopy clusters and elevation proxies when their details project below leaf or pane resolution.
