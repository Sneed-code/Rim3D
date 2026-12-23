# The muscles' fine lines for the skin (docs/design/body-builds.md): muscle_normal.png on the body's own UVs, made from the
# same list of muscles that shapes the big builds (mh_builds.py writes it to assets/mh_builds/muscles.json), so a groove in the
# map lies in the groove of the body. The shape itself carries the large relief; this adds what its points are too coarse
# for: the sharp edge where two muscles meet, their fibres and the tendons at their ends. The skin material scales it by
# "MuscleDefinition". Unreal's kind of normal map (green down); flat where there is no muscle.
import json
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
MUSCLES = os.path.join(HERE, "..", "..", "assets", "mh_builds", "muscles.json")
FIBRE = 0.00045     # metres: the height of a fibre bundle
EDGE = 0.80         # share of the sharp edge that goes in the map (the body's shape has some of it)


def raster(uv, points, normals, size):
    """Position, normal and mask of every texel the body's triangles cover (rows from the top, as an image)."""
    pos, nor = np.zeros((size, size, 3), np.float32), np.zeros((size, size, 3), np.float32)
    mask = np.zeros((size, size), bool)
    px = uv.astype(np.float64).copy()
    px[..., 0] *= size
    px[..., 1] = (1.0 - px[..., 1]) * size
    for t, p, n in zip(px, points, normals):
        x0, y0 = np.maximum(np.floor(t.min(0)).astype(int) - 1, 0)
        x1, y1 = np.minimum(np.ceil(t.max(0)).astype(int) + 1, size)
        if x1 <= x0 or y1 <= y0 or x1 - x0 > size // 2:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
        (ax, ay), (bx, by), (cx, cy) = t
        den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(den) < 1e-9:
            continue
        a = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / den
        b = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / den
        c = 1 - a - b
        inside = (a >= -0.02) & (b >= -0.02) & (c >= -0.02)
        w = np.stack([a, b, c], -1)[inside]
        yy, xx = gy[inside].astype(int), gx[inside].astype(int)
        pos[yy, xx], nor[yy, xx], mask[yy, xx] = w @ p, w @ n, True
    nor /= np.maximum(np.linalg.norm(nor, axis=2, keepdims=True), 1e-9)
    return pos, nor, mask


def blur(h, mask, r, rounds=3):
    """A blur that leaves the bare texture out of it."""
    def box(a, axis):
        c = np.cumsum(np.pad(a, [(r + 1, r) if i == axis else (0, 0) for i in range(2)]), axis=axis, dtype=np.float64)
        n = a.shape[axis]
        return np.take(c, np.arange(2 * r + 1, 2 * r + 1 + n), axis=axis) - np.take(c, np.arange(n), axis=axis)
    top, low = h * mask, mask.astype(np.float64)
    for _ in range(rounds):
        top, low = box(box(top, 0), 1), box(box(low, 0), 1)
        k = max(low.max(), 1e-9)
        top, low = top / k, low / k
    return np.where(mask, top / np.maximum(low, 1e-6), 0)


def heights(pos, nor, line_points, line_normals, spec, scale):
    """One muscle at these points: its height (metres at the fullest build) and the fibres along it."""
    d, s = np.full(len(pos), 9.0), np.zeros(len(pos))
    side, across = np.zeros(len(pos)), np.zeros(len(pos))
    seg = np.linalg.norm(np.diff(line_points, axis=0), axis=1)
    run = np.r_[0, np.cumsum(seg)]
    for i in range(len(seg)):
        a, b = line_points[i], line_points[i + 1]
        ab = b - a
        t = np.clip(((pos - a) @ ab) / (ab @ ab), 0, 1)
        off = pos - (a + ab * t[:, None])
        di = np.linalg.norm(off, axis=1)
        near = di < d
        n = line_normals[i] * (1 - t[near, None]) + line_normals[i + 1] * t[near, None]
        d[near], s[near] = di[near], (run[i] + t[near] * seg[i]) / run[-1]
        side[near] = (off[near] * np.cross(ab / seg[i], n)).sum(1)
        across[near] = (nor[near] * n).sum(1)
    w = spec["w"] * scale
    belly = np.ones(len(pos)) if spec["even"] else np.clip(np.sin(np.pi * (0.10 + 0.80 * s)), 0, 1) ** 0.7
    face = np.clip((across + 0.1) / 0.6, 0, 1)
    h = spec["h"] * scale * (1 - np.clip(d / w, 0, 1) ** 2.5) ** 1.2 * belly * face
    # Fibres: bundles about 5 mm wide that run with the muscle and draw together towards its ends.
    lane = side / np.maximum(0.35 + 0.65 * np.sin(np.pi * np.clip(s, 0.05, 0.95)), 0.3) / 0.0052
    fibre = np.sin(lane * 2 * np.pi + 2.1 * np.sin(s * 9 + lane * 0.37)) * (0.6 + 0.4 * np.sin(lane * 1.7 + s * 5))
    return h, fibre * np.clip(1 - d / w, 0, 1) ** 0.5 * face * (0.0 if spec["even"] else 1.0)


def make_map(uv, points, normals, lines, size=2048):
    """The map (size x size x 3, 0 .. 1, rows from the top). uv, points, normals: per triangle corner, metres, z up.
    lines: {muscle: (points, normals, spec)} of both sides."""
    pos, nor, mask = raster(uv, points, normals, size)
    at = np.where(mask)
    p, n = pos[at], nor[at]
    best, fibre = np.zeros(len(p)), np.zeros(len(p))
    for lp, ln, spec, scale in lines:
        reach = spec["w"] * scale + 0.005
        lo, hi = lp.min(0) - reach, lp.max(0) + reach
        near = np.where(((p > lo) & (p < hi)).all(1))[0]
        if not len(near):
            continue
        h, f = heights(p[near], n[near], lp, ln, spec, scale)
        top = h > best[near]
        best[near[top]], fibre[near[top]] = h[top], f[top]
    # No muscle between the legs: the anatomy there has a surface of its own.
    low, tall = p[:, 2].min(), p[:, 2].max() - p[:, 2].min()
    bare = (np.abs(p[:, 0]) < 0.033 * tall) & (p[:, 2] > low + 0.40 * tall) & (p[:, 2] < low + 0.535 * tall)
    best[bare] = fibre[bare] = 0.0
    whole = np.zeros((size, size))
    whole[at] = best
    # Only what the body's own points cannot carry: the difference from the relief blurred to about their spacing (2 cm).
    texel = np.median(np.linalg.norm(pos[:, 1:][mask[:, 1:] & mask[:, :-1]] - pos[:, :-1][mask[:, 1:] & mask[:, :-1]], axis=1))
    fine = np.clip(whole - blur(whole, mask, max(2, int(0.011 / texel))), -0.005, 0.0025) * EDGE
    lines_ = np.zeros((size, size))
    lines_[at] = fibre * FIBRE * np.clip(best / 0.012, 0, 1)
    fine = np.where(mask, blur(fine + lines_, mask, max(1, int(0.0008 / texel)), rounds=2), 0)

    def slope(axis):
        """Metres of height per metre of skin along the image's axis."""
        ok = np.zeros_like(mask)
        dh, dl = np.zeros((size, size)), np.ones((size, size))
        a = [slice(None)] * 2
        b = [slice(None)] * 2
        mid = [slice(None)] * 2
        a[axis], b[axis], mid[axis] = slice(2, None), slice(None, -2), slice(1, -1)
        a, b, mid = tuple(a), tuple(b), tuple(mid)
        length = np.linalg.norm(pos[a] - pos[b], axis=2)
        both = mask[a] & mask[b] & mask[mid] & (length < 12 * texel) & (length > 1e-7)
        ok[mid] = both
        dh[mid] = np.where(both, fine[a] - fine[b], 0)
        dl[mid] = np.where(both, length, 1)
        return np.where(ok, dh / dl, 0)
    x, y = -slope(1), -slope(0)     # right, and down (Unreal's green)
    z = np.ones_like(x)
    k = np.sqrt(x * x + y * y + 1)
    return np.stack([x / k, y / k, z / k], -1) * 0.5 + 0.5, mask, texel


def bake_muscles(basemesh, body, path, size=2048, log=print):
    """Blender: the map of this body (`basemesh`: MakeHuman's own, whose points the muscles are listed by)."""
    import bpy
    spec = json.load(open(MUSCLES, encoding="utf-8"))
    mw = np.array(basemesh.matrix_world)
    keys = basemesh.data.shape_keys
    count = len(basemesh.data.vertices)
    co = np.empty(count * 3, dtype=np.float32)
    basemesh.data.vertices.foreach_get("co", co)
    base = co.reshape(-1, 3).astype(np.float64)
    if keys:       # the macro and detail targets are shape keys on it
        rest = np.empty(count * 3, dtype=np.float32)
        keys.key_blocks[0].data.foreach_get("co", rest)
        base = rest.reshape(-1, 3).astype(np.float64)
        for k in keys.key_blocks[1:]:
            if k.value and not k.mute:
                k.data.foreach_get("co", co)
                base = base + (co - rest).reshape(-1, 3) * k.value
    base = base @ mw[:3, :3].T + mw[:3, 3]
    me = body.data
    me.calc_loop_triangles()
    m = np.array(body.matrix_world)
    block = me.shape_keys.key_blocks[0].data if me.shape_keys else me.vertices
    v = np.empty(len(me.vertices) * 3, dtype=np.float32)
    block.foreach_get("co", v)
    v = v.reshape(-1, 3).astype(np.float64) @ m[:3, :3].T + m[:3, 3]
    tris = np.empty(len(me.loop_triangles) * 3, dtype=np.int64)
    me.loop_triangles.foreach_get("vertices", tris)
    loops = np.empty_like(tris)
    me.loop_triangles.foreach_get("loops", loops)
    uv = np.empty(len(me.loops) * 2, dtype=np.float64)
    me.uv_layers.active.data.foreach_get("uv", uv)
    tris, uv = tris.reshape(-1, 3), uv.reshape(-1, 2)[loops].reshape(-1, 3, 2)
    n = np.cross(v[tris[:, 1]] - v[tris[:, 0]], v[tris[:, 2]] - v[tris[:, 0]])
    vn = np.zeros_like(v)
    for i in range(3):
        np.add.at(vn, tris[:, i], n)
    vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-12)
    out, mask, texel = make_map(uv, v[tris], vn[tris], both_sides(spec, base, v, vn), size)
    image = bpy.data.images.new("MuscleNormal", size, size, alpha=False, float_buffer=False)
    image.colorspace_settings.name = "Non-Color"
    rgba = np.ones((size, size, 4), dtype=np.float32)
    rgba[..., :3] = out[::-1]
    image.pixels.foreach_set(rgba.ravel())
    image.filepath_raw = path
    image.file_format = "PNG"
    image.save()
    log("muscle lines in", path, "%.2f mm a texel" % (texel * 1000))


def both_sides(spec, base, skin, skin_normals):
    """Each muscle's line on the skin, left and right (points, normals, spec, scale)."""
    tall = skin[:, 2].max() - skin[:, 2].min()
    scale = tall / 1.72
    out = []
    for m in spec.values():
        for mirror in (1.0, -1.0):
            p = base[m["verts"]] * [mirror, 1.0, 1.0]
            at = [int(((skin - q) ** 2).sum(1).argmin()) for q in p]
            out.append((skin[at], skin_normals[at], m, scale))
    return out
