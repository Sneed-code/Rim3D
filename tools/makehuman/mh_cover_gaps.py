# Skin given back where a garment opens (docs/design/no-clipping.md). The cover mask (mh_common.bake_garment_cover) cuts the
# skin under each garment away, measured on the standing average body. A coat or a loose blouse hangs open wider on the
# biggest bodies, or when somebody runs or sits, and then the cut shows as a hole. One rule for every garment, and no
# garment changes: a piece of skin that comes into view on any body in any pose is drawn again, unless it would then poke
# through the cloth: on the ordinary bodies in any pose at all, on the big ones more than now and then.
#   blender -b --python tools/makehuman/mh_cover_gaps.py -- <CreatorMale.npz>     (a build_check.py fit; changes its cover.png)
import json
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mh_work  # noqa: E402
from mh_build_poses import BODIES, cover_bits, seen, tri_normals, uses, uses_all  # noqa: E402

ORDINARY = ("average", "petite")    # bodies as they were before the builds: nothing new may poke through on these
SUM_FILES = ("mh_cover_gaps.py", "mh_build_poses.py")      # the Python this is worked out by
WORTH = 3    # a piece of skin has to close a hole this many times as often as it would poke through

ACROSS = 0.15    # of the skin map; the widest honest triangle is 0.062


def at_seam(corners):
    """Is this triangle (its corners on the skin map, 0 to 1) a sliver at a seam? On the map it lies across everything between."""
    return float(np.ptp(np.asarray(corners), axis=0).max()) > ACROSS


def is_gap(cloth, flesh, spot, way):
    """Hidden skin with no cloth over it that can be seen from outside."""
    return cloth.ray_cast(spot - way * 0.035, way, 0.20)[0] is None and seen(spot, way, (cloth, flesh))


def pokes(cloth, cloth_normals, flesh, spot, way):
    """Drawn skin just outside the cloth it lies on, in view (as build_check.py counts it)."""
    hit = cloth.ray_cast(spot - way * 0.0007, -way, 0.02)
    return (hit[0] is not None and float(np.dot(cloth_normals[hit[2]], way)) > 0.5
            and cloth.ray_cast(spot + way * 0.0003, way, 0.02)[0] is None and seen(spot, way, (cloth, flesh)))


def looks_inside(cloth, cloth_normals, drawn, drawn_normals, flesh, spot, way):
    """Hidden skin through whose place one looks at the inside of the cloth or of the body. (Where the cloth or drawn skin lies
    right behind it, or nothing but the world, as behind the genitals, there is no hole.)"""
    side = way.orthogonal().normalized()
    other = way.cross(side)
    for out, turns in ((1.0, 1), (0.8, 6), (0.45, 8)):
        for k in range(turns):
            a = 2 * math.pi * k / turns
            to = way * out + (side * math.cos(a) + other * math.sin(a)) * (1 - out * out) ** 0.5
            if any(t.ray_cast(spot + way * 0.0015, to, 0.5)[0] is not None for t in (cloth, flesh)):
                continue
            behind = [(hit[3], float(np.dot(normals[hit[2]], to))) for t, normals in ((cloth, cloth_normals), (drawn, drawn_normals))
                      for hit in [t.ray_cast(spot - to * 0.0005, -to, 0.6)] if hit[0] is not None]
            if behind and min(behind)[1] < 0:
                return True
    return False


def shown(fit, bits, bodies=BODIES):
    """{garment: {body: (which triangles, how often each is a gap, how often it would poke through if it were drawn)}}"""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    tris = fit.d["body/tris"].astype(np.int64)
    cover = fit.meta["cover"]
    under = {g: np.where((bits >> b) & 1)[0] for g, b in cover.items() if "g/" + g + "/tris" in fit.d}
    gaps = {g: {b: np.zeros(len(t), dtype=int) for b in bodies} for g, t in under.items()}
    out = {g: {b: np.zeros(len(t), dtype=int) for b in bodies} for g, t in under.items()}
    # A garment that is the same on the same body shows the same gaps as the last time (mh_work.py).
    names, shared = uses_all(fit)
    shared = mh_work.key(SUM_FILES, shared, bodies)
    sums = {g: mh_work.key(SUM_FILES, shared, uses(fit, "g/" + g, names), t) for g, t in under.items()}
    todo = {}
    for g, those in under.items():
        with mh_work.Box("gaps", g) as box:
            was = box.find(sums[g])
        if was is None:
            todo[g] = those
        else:
            for k, b in enumerate(bodies):
                gaps[g][b], out[g][b] = was["gaps"][k], was["pokes"][k]
    for body, morphs in bodies.items() if todo else ():
        for pose in fit.meta["poses"]:
            p = fit.posed("body", morphs, pose)
            n, _ = tri_normals(p, tris)
            mid = p[tris].mean(axis=1)
            flesh = BVHTree.FromPolygons(p.tolist(), tris.tolist(), all_triangles=True)
            for g, those in todo.items():
                points = fit.posed("g/" + g, morphs, pose)
                faces = fit.d["g/" + g + "/tris"].astype(np.int64)
                normals, _ = tri_normals(points, faces)
                cloth = BVHTree.FromPolygons(points.tolist(), faces.tolist(), all_triangles=True)
                for k, i in enumerate(those):
                    spot, way = Vector(mid[i]), Vector(n[i])
                    if is_gap(cloth, flesh, spot, way):
                        gaps[g][body][k] += 1
                    elif pokes(cloth, normals, flesh, spot, way):
                        out[g][body][k] += 1
    for g in todo:
        with mh_work.Box("gaps", g) as box:
            box.put(sums[g], {"gaps": np.stack([gaps[g][b] for b in bodies]), "pokes": np.stack([out[g][b] for b in bodies])})
    return {g: {b: (under[g], gaps[g][b], out[g][b]) for b in bodies} for g in under}


def chosen(rows):
    """Which triangles to draw again under one garment, from `shown`."""
    those = next(iter(rows.values()))[0]
    gap = sum(r[1] for r in rows.values())
    poke = sum(r[2] for b, r in rows.items() if b not in ORDINARY)
    ordinary = sum((r[2] for b, r in rows.items() if b in ORDINARY), np.zeros(len(those), dtype=int))
    return those[(gap > 0) & (ordinary == 0) & (gap >= WORTH * poke)]


def clear(bits, uv, which, bit):
    """Takes `bit` out of the mask's texels inside these triangles (uv: triangles x 3 x 2), half a texel round them too.
    Slivers at a seam are left out, as they are when the mask is made: they lie across everything in between."""
    size = bits.shape[0]
    for corners in uv[which]:
        if at_seam(corners):
            continue
        t = corners * size - 0.5
        lo = np.maximum(np.floor(t.min(axis=0)).astype(int), 0)
        hi = np.minimum(np.ceil(t.max(axis=0)).astype(int), size - 1)
        x, y = np.meshgrid(np.arange(lo[0], hi[0] + 1), np.arange(lo[1], hi[1] + 1))
        inside = np.ones(x.shape, dtype=bool)
        a, b, c = t
        turn = np.sign((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) or 1.0
        for p, q in ((a, b), (b, c), (c, a)):
            e = q - p
            inside &= turn * (e[0] * (y - p[1]) - e[1] * (x - p[0])) >= -0.5 * max(float(np.hypot(*e)), 1e-9)
        bits[y[inside], x[inside]] &= ~np.uint32(1 << bit)


def read(path):
    import bpy
    im = bpy.data.images.load(path, check_existing=False)
    im.colorspace_settings.name = "Non-Color"
    im.alpha_mode = "CHANNEL_PACKED"
    px = np.empty(im.size[0] * im.size[1] * 4, dtype=np.float32)
    im.pixels.foreach_get(px)
    size = im.size[0]
    bpy.data.images.remove(im)
    px = np.round(px.reshape(size, size, 4) * 255).astype(np.uint32)
    return px[..., 0] | (px[..., 1] << 8) | (px[..., 2] << 16) | (px[..., 3] << 24)


def write(path, bits):
    import bpy
    rgba = np.stack([(bits >> s) & 0xFF for s in (0, 8, 16, 24)], axis=-1).astype(np.float32) / 255.0
    im = bpy.data.images.new("GarmentCover", bits.shape[1], bits.shape[0], alpha=True, float_buffer=False)
    im.colorspace_settings.name = "Non-Color"
    im.alpha_mode = "STRAIGHT"
    im.pixels.foreach_set(rgba.ravel())
    im.filepath_raw, im.file_format = path, "PNG"
    im.save()
    bpy.data.images.remove(im)


def give_back(fit, cover_png, rows=None, log=print):
    """Opens the cover mask where it would show as a hole. Returns {garment: triangles drawn again}."""
    rows = rows or shown(fit, cover_bits(cover_png, fit.d["body/tri_uv"]))
    bits = read(cover_png)
    out = {}
    for g, by_body in rows.items():
        which = chosen(by_body)
        if len(which):
            clear(bits, fit.d["body/tri_uv"], which, fit.meta["cover"][g])
            out[g] = which
    write(cover_png, bits)
    log("garment cover: skin drawn again where cloth opens:", {g: len(t) for g, t in out.items()})
    return out


if __name__ == "__main__":
    from build_check import load
    args = sys.argv[sys.argv.index("--") + 1:]
    base = os.path.splitext(args[0])[0]
    png = os.path.join(base + "_garments", "cover.png")
    data = load(args[0])
    if len(args) > 1 and args[1] == "part":     # one body's rows into a file, for runs side by side: part <body> <file>
        got = shown(data, cover_bits(png, data.d["body/tri_uv"]), {args[2]: BODIES[args[2]]})
        json.dump({g: {b: [x.tolist() for x in r] for b, r in v.items()} for g, v in got.items()}, open(args[3], "w", encoding="utf-8"))
    else:
        rows = {}
        for part in args[1:]:
            for g, v in json.load(open(part, encoding="utf-8")).items():
                rows.setdefault(g, {}).update({b: tuple(np.array(x) for x in r) for b, r in v.items()})
        give_back(data, png, rows or None)
