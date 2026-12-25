# Thalassa 2 integration

Work in `out`. The shared reference and job directories point back to TC_0. Keep the surrounding TC_R links intact. Scans are read from `/work/scans/polyhaven`. Supplied GLBs, atlas files and mesh hierarchies remain authoritative for movable parts and destruction. See [module index](data/cities/modules.json) for the source paths, declared bounds, intact triangle counts and local socket data.

## Reproduce

```bash
mkdir -p build
bash tools/check_build.sh > build/validation.log 2>&1
python tools/export.py > build/usage.log
blender -b -P tools/base_cache.py > build/base.log
blender -b -P tools/cache.py > build/cache.log
python tools/mips.py
blender -b -P tools/verify_cache.py > build/verify_cache.log
bash tools/plates.sh
python tools/accept.py
```

Rebuild caches into a clean build directory after changing source assets. The renderer skips existing plates. Supply a fresh output name to repeat a single shot, for example `tools/run market night 1600 10 build/repeat`. The comparison sheets are records of the specific passes. The inspection and presentation plates use fresh Blender processes. The engine needs the original GLBs and kit textures. The Blender cache contains only the assembled intact state, joined in asset space for instancing.

## Coordinate system

All positions are metres, Z up, with positive angles counterclockwise seen from above. GLB import converts from Y up. A plot's local origin is its left front corner. Subtract half of its surveyed width and depth, rotate by its yaw, then add the pad position and elevation. The facade fronts toward local −Y. All axes and adjustment fields refer to this converted space.

The 25 two-character JSON files remain the full layout. Run `build/city pieces C4 C4.HA.L15` to expand the market, including supports, hit points and damage. The matching `.layers.json` files are disposable compact drawing lists. They carry the mesh ID, x, y, z and yaw followed by any deformation data. Regenerate them after layout or damage changes. They omit invisible interiors and subpixel details. The current snapshot migration changes only installation metadata and fixture mounting on the damage-free Palatine sample. Keep the v1 recipe for preexisting damage saves. New buildings use recipe 2.

### Placement extensions

* An installed linear fixture lists mesh, station x and y, base elevation, tangent yaw, chainage, running elevation, left offset, along offset, extra yaw, pitch, transverse scale, vertical scale and rise correction per local metre. Apply offsets in the original tangent frame and rotate the object by tangent plus extra yaw after local pitch. Legacy street fixtures omit the extension, which defaults to identity. The 24 m deck contracts transversely to match surveyed 18 m reservations. The North Bridge and storm deck bearings are at 14 m, the asphalt at 15.85 m. The station platform and canopy share the same base. Use the maglev pier height to adjust its straight stem at runtime.
* A block piece keeps mesh, x, y, z, yaw, hit points, parent, maximum hit points and shell fire multiplier. A rib's appended pair gives the lower and upper ring radii. Its pivot is already translated to the lower radius. Drive Ring1 by their difference in local X. The drawing layer applies the equivalent height-dependent shear. For sector mounts, apply radialShift in horizontal polar coordinates before yaw. Keep the pivot fixed at the tower centre.
* Apply the optional scaleY to a lantern cable before rotating it. Its origin is at tassel level. Shift the Weeps insert and its descendants by weepsX in the tray frame when instantiating the live garden. The static preview retains the joined fittings. The host controls power, water, cover, inventory, rain, traffic and actors. Exposed ground receives the wet coat. The existing wet parameters remain on every plot.
