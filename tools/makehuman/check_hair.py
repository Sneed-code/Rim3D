"""Final check shared by both generators and the cached Alembic audit. Metres, front is -Y."""
import numpy as np


def face_box(body):
    if body.eyes is None:
        raise ValueError("hair needs the FBX eye mesh to certify face clearance")
    eye, top = body.eyes
    # Outer eyeball plus a temple margin. Include the space in FRONT of the nose, without a near cutoff.
    return np.array([eye[0] - .055, -np.inf, body.heights["chin"]]), np.array([eye[0] + .055, eye[1] + .035, top + .014])


def guards(body):
    lo, _ = face_box(body)
    eye = body.eyes[0]
    for side in (-1, 1):
        a = eye + [side * .029, -.002, -.003]
        b = a.copy()
        b[2] = lo[2] + .029
        yield ("capsule", "head", a, b, .029, np.zeros(3))


def hits(p, offsets, box):
    # Slab intersection on polyline segments, including those with both ends outside.
    lo, hi = box
    inside = np.all((p >= lo) & (p <= hi), axis=1)
    near = np.flatnonzero(np.all((np.maximum(p[1:], p[:-1]) >= lo) &
                                (np.minimum(p[1:], p[:-1]) <= hi), axis=1))
    ids = np.searchsorted(offsets, near, side="right") - 1
    a = p[near].astype(float)
    d = p[near + 1] - a
    d[d == 0] = 1.e-20
    u, v = (lo - a) / d, (hi - a) / d
    cross = np.maximum(0, np.minimum(u, v).max(1)) <= np.minimum(1, np.maximum(u, v).min(1))
    return np.unique(ids[cross & (near + 1 < offsets[ids + 1])]), int(inside.sum())


def skin_grid(body):
    """Cache 2 mm vertical slices. Opposing rays cheaply reject points outside the body."""
    from mathutils import Vector
    z0 = body.top - .90
    grid = np.empty((201, 463, 2), np.float32)
    for ix in range(len(grid)):
        for iz in range(grid.shape[1]):
            start = Vector((ix*.002-.2, -.35, z0+iz*.002))
            a = body.bvh.ray_cast(start, (0, 1, 0))[0]
            start.y = .35
            b = body.bvh.ray_cast(start, (0, -1, 0))[0]
            grid[ix, iz] = (a.y, b.y) if a and b else (1, -1)
    return z0, grid


def clear_skin(body, p):
    from mathutils import Vector
    if not hasattr(body, "_hair_grid"):
        body._hair_grid = skin_grid(body)
    z0, grid = body._hair_grid
    x = np.rint((p[:, 0]+.2)*500).astype(int)
    z = np.rint((p[:, 2]-z0)*500).astype(int)
    near = np.flatnonzero((x >= 0) & (x < len(grid)) & (z >= 0) & (z < grid.shape[1]))
    limits = grid[x[near], z[near]]
    y = p[near, 1]
    moved = 0
    for i in near[(y > limits[:, 0]) & (y < limits[:, 1])]:
        v = Vector(p[i])
        loc, normal, _, dist = body.bvh.find_nearest(v)
        if (v-loc).dot(normal) < 0 and dist > .0001:
            # A concavity (especially the ears) can be open on one side.
            hit, outward, _, _ = body.bvh.ray_cast(v, normal)
            if hit and outward.dot(normal) > 0:
                p[i] = loc + normal*.001
                moved += 1
    return moved


def protect(body, p, offsets):
    lo, hi = face_box(body)
    before, points = hits(p, offsets, (lo, hi))
    clear_skin(body, p)
    candidates, _ = hits(p, offsets, (lo - [.004, 0, .005], hi + [.004, .003, .003]))
    # Sweep long locks continuously to one temple. Lift short bangs above the brow.
    # Work in curve order, so curls cannot change side half way down.
    for strand in candidates:
        q = p[offsets[strand]:offsets[strand + 1]]
        root = q[0].copy()
        z = q[:, 2]
        if z.min() > hi[2] - .045:
            dz = hi[2] + .003 - z
            z += np.maximum(0, dz + .006) ** 2 / (np.maximum(0, dz + .006) + .006)
        else:
            x = q[:, 0] - body.eyes[0][0]
            side = 1 if x[z.argmin()] >= 0 else -1
            weight = np.clip((hi[2] + .045 - z) / .042, 0, 1)
            weight *= weight * (3 - 2 * weight)
            # Release the offset under the chin, before reaching the clothing.
            fade = np.clip((z - lo[2] + .028)/.025, 0, 1)
            weight *= fade * fade * (3 - 2 * fade)
            q[:, 0] += side * weight * np.maximum(0, .066 - side * x)
        # Keep roots above the transition anchored.
        if root[2] > hi[2] + .005:
            q[0] = root
    if len(candidates):
        changed = np.concatenate([np.arange(offsets[i], offsets[i+1]) for i in candidates])
        q = p[changed]
        clear_skin(body, q)
        p[changed] = q
    after, left = hits(p, offsets, (lo, hi))
    # Hat compression can fold a curled lock under itself. The nearest-skin
    # correction above can then nudge it back down over the brow. Constrain
    # both endpoints of each remaining crossing on the same side of one plane.
    if len(after):
        for strand in after:
            q = p[offsets[strand]:offsets[strand + 1]]
            x = q[:, 0] - body.eyes[0][0]
            z = q[:, 2]
            if z.min() > hi[2] - .045:
                np.maximum(z, hi[2] + .002, out=z)
            else:
                side = 1 if x[z.argmin()] >= 0 else -1
                band = (z < hi[2] + .025) & (z > lo[2] - .025)
                q[band, 0] += side * np.maximum(0, .064 - side * x[band])
            # The closest triangle can be inside an eye socket. On this fold
            # keep the constrained X/Z and exit through the outer forehead.
            front = (q[:, 1] < hi[1] + .01) & (abs(x) < .085) & (z > lo[2])
            for i in np.flatnonzero(front):
                loc = body.bvh.ray_cast((q[i, 0], -.4, z[i]), (0, 1, 0))[0]
                if loc:
                    q[i, 1] = min(q[i, 1], loc.y - .0015)
        after, left = hits(p, offsets, (lo, hi))
    if len(after) or left or not np.isfinite(p).all():
        raise ValueError(f"face clearance failed: {len(after)} curves, {left} points")
    return len(before), points


def finish(body, pts, ends):
    valid = np.arange(pts.shape[1])[None, :] <= ends[:, None]
    flat = pts[valid]
    counts = protect(body, flat, np.r_[0, np.cumsum(ends + 1)])
    pts[valid] = flat
    return counts


def face_frame(body, pts, ends):
    """The strands that could fall onto the face: rooted on the front half of the head, across the face and out to the
    temples, and long enough to reach below the brows if they hung straight down. The game simulates them as their own
    group with stiff roots (hair_grooms.json bend "FaceFrame"), so they keep the face-clear shape they were combed into
    instead of swinging forward over the eyes (sneed 2026-12-15; PC 2026-12-21: long hair with bangs curtained the
    face standing still). Returns a bool per strand."""
    lo, hi = face_box(body)
    eye = body.eyes[0]
    roots = pts[:, 0]
    n = np.arange(pts.shape[1])[None, :]
    valid = n <= ends[:, None]
    seg = np.where(valid[:, 1:], np.linalg.norm(np.nan_to_num(np.diff(pts, axis=1)), axis=2), 0.0)
    length = seg.sum(1)
    lowest = np.where(valid, pts[..., 2], np.inf).min(1)
    across = np.abs(roots[:, 0] - eye[0]) < .095
    front = roots[:, 1] < eye[1] + .075
    reach = (length > roots[:, 2] - hi[2] + .005) | (lowest < hi[2] + .01)
    return across & front & reach


def sample_depths(body, garments, sample):
    """Maximum sampled depth in mm. For open garment meshes classify against the outer layer."""
    from mathutils import Vector
    skin = cloth = 0.
    for point in sample:
        v = Vector(point)
        loc, normal, _, dist = body.bvh.find_nearest(v)
        hit, facing, _, _ = body.bvh.ray_cast(v, normal)
        if (v - loc).dot(normal) < 0 and hit and facing.dot(normal) > 0:
            skin = max(skin, dist)
        if point[2] > body.heights["chin"]:
            continue
        side = 1 if point[1] > -.025 else -1
        for tree in garments:
            hit = tree.ray_cast((point[0], side*.4, point[2]), (0, -side, 0))[0]
            if hit and side*(hit.y-point[1]) > 0:
                cloth = max(cloth, tree.find_nearest(v)[3])
    return [round(float(x * 1000), 2) for x in (skin, cloth)]


def audit():
    """Blender -b --python-exit-code 1 --python tools/makehuman/check_hair.py -- BODY.fbx GROOM_DIR [--preview-fix]"""
    import argparse
    import csv
    import json
    from pathlib import Path
    import sys
    import bpy
    from mathutils.bvhtree import BVHTree
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import grow_hair as grow

    parser = argparse.ArgumentParser(description="Audit exported Alembic grooms. Never change the files.")
    parser.add_argument("fbx", type=Path)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--preview-fix", action="store_true", help="apply the final pass to old curves in memory")
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:])
    fbx = args.fbx.resolve()
    verts, tris, head, neck, *_ = grow.load_body(str(fbx), None)
    body = grow.Body(verts, tris, head, neck)
    body.eyes = grow.LAST_EYES
    box = face_box(body)
    garments = []
    for cut in ("ShirtStriped", "TacticalVest"):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(fbx.parent/"Garments"/cut/(cut+".fbx")))
        for obj in bpy.data.objects:
            if obj.type == "MESH":
                obj.data.calc_loop_triangles()
                garments.append(BVHTree.FromPolygons([tuple(obj.matrix_world @ v.co) for v in obj.data.vertices],
                                                      [tuple(t.vertices) for t in obj.data.loop_triangles], all_triangles=True))
    folder = args.folder.resolve()
    writer = csv.writer(sys.stdout)
    writer.writerow(["style", "curves", "points", "skin_mm", "cloth_mm", "curves_after", "points_after",
                     "skin_mm_after", "cloth_mm_after"])
    failures = []
    for name, meta in json.loads((folder/"grooms.json").read_text())["styles"].items():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.wm.alembic_import(filepath=str(folder/meta["file"]))
        curves = next(o.data for o in bpy.data.objects if o.type == "CURVES")
        idx = np.empty(len(curves.curves)+1, np.int32)
        curves.curve_offset_data.foreach_get("value", idx)
        xyz = np.empty((len(curves.position_data), 3), np.float32)
        curves.position_data.foreach_get("vector", xyz.ravel())
        if len(idx) != meta["strands"] + meta.get("guides", 0) + 1:
            raise ValueError(f"{name}: Alembic/manifest count mismatch")
        idx = idx[:meta["strands"]+1]  # guide curves are exact copies appended by make_curves
        p = xyz[:idx[-1]] / 100 + head.astype("f")
        sample = np.concatenate([np.arange(i+1, j) for i, j in zip(idx[:-1:96], idx[1::96])])
        original = sample_depths(body, garments, p[sample])
        if args.preview_fix:
            before, points = protect(body, p, idx)
        else:
            bad, points = hits(p, idx, box)
            before = len(bad)
        after, left = hits(p, idx, box)
        depths = sample_depths(body, garments, p[sample]) if args.preview_fix else original
        writer.writerow([name, before, points, *original, len(after), left, *depths])
        if len(after) or left or depths[0] > 5 or not np.isfinite(p).all():
            failures.append(name)
    if failures:
        raise ValueError("hair geometry failed: " + ", ".join(failures))


if __name__ == "__main__":
    audit()
