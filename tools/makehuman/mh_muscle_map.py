# The muscles' fine lines for the skin (docs/design/body-builds.md): muscle_normal.png on the body's own UVs, made from the
# same list of muscles that shapes the big builds (mh_muscles.py; mh_builds.py writes them laid out to assets/mh_builds/
# muscles.npz), so a groove in the map lies in the groove of the body. The shape carries the large relief as far as its points
# reach; the map is what is missing between them: the sharp edge where two muscles meet, and their fibres. The skin material
# scales it by "MuscleDefinition". Unreal's kind of normal map (green down); flat where there is no muscle. No veins in it: they
# are the skin rules' own (SkinVeins).
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mh_muscles as muscles

MUSCLES = os.path.join(HERE, "..", "..", "assets", "mh_builds", "muscles.npz")
FIBRE = 0.00012     # metres: the height of a fibre bundle
EDGE = 0.75         # share of the missing edge that goes in the map


def raster(uv, points, more, size):
    """Position, the other values (corners x channels) and mask of every texel the body's triangles cover (rows from the top, as an image)."""
    pos, rest = np.zeros((size, size, 3), np.float32), np.zeros((size, size, more.shape[2]), np.float32)
    mask = np.zeros((size, size), bool)
    px = uv.astype(np.float64).copy()
    px[..., 0] *= size
    px[..., 1] = (1.0 - px[..., 1]) * size
    for t, p, n in zip(px, points, more):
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
        pos[yy, xx], rest[yy, xx], mask[yy, xx] = w @ p, w @ n, True
    return pos, rest, mask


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


def make_map(uv, points, spots, coarse, figure, size=2048):
    """The map (size x size x 3, 0 .. 1, rows from the top). Per triangle corner: uv, points (metres, z up), spots (the same
    skin on the muscles' figure) and coarse (the relief the body's points carry there, metres)."""
    pos, rest, mask = raster(uv, points, np.concatenate([spots, coarse[..., None]], axis=2), size)
    at = np.where(mask)
    p, spot, has = pos[at], rest[at][:, :3].astype(np.float64), rest[at][:, 3]
    high, s, across, block = muscles.relief(figure, spot, fibres=True) if figure else (np.zeros(len(p)),) * 4
    # Fibres: bundles about 5 mm wide that run with the muscle and draw together towards its ends.
    lane = across / np.maximum(0.35 + 0.65 * np.sin(np.pi * np.clip(s, 0.05, 0.95)), 0.3) / 0.0052
    fibre = np.sin(lane * 2 * np.pi + 2.1 * np.sin(s * 9 + lane * 0.37)) * (0.6 + 0.4 * np.sin(lane * 1.7 + s * 5)) * (1.0 - block)
    # No muscle between the legs: the anatomy there has a surface of its own.
    low, tall = p[:, 2].min(), p[:, 2].max() - p[:, 2].min()
    bare = (np.abs(p[:, 0]) < 0.033 * tall) & (p[:, 2] > low + 0.40 * tall) & (p[:, 2] < low + 0.535 * tall)
    texel = np.median(np.linalg.norm(pos[:, 1:][mask[:, 1:] & mask[:, :-1]] - pos[:, :-1][mask[:, 1:] & mask[:, :-1]], axis=1))
    flat = np.zeros((size, size))
    flat[at] = has              # straight between the body's points; its shading isn't, so the kinks go
    has = blur(flat, mask, max(1, int(0.004 / texel)))[at]
    # A cut lies between two muscles; where one runs out over bare skin there is no edge to see.
    flat[at] = high > 0.001
    among = np.clip((blur(flat, mask, max(1, int(0.007 / texel)))[at] - 0.60) / 0.25, 0, 1)
    missing = among * np.clip((high - has) * muscles.CUT, -0.006, 0.003) * EDGE
    missing[bare] = fibre[bare] = 0.0
    fine = np.zeros((size, size))
    fine[at] = missing + fibre * FIBRE * np.clip(high / 0.012, 0, 1)
    fine = np.where(mask, blur(fine, mask, max(1, int(0.0010 / texel)), rounds=2), 0)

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
    """Blender: the map of this body (`basemesh`: MakeHuman's own, whose points the muscles are laid out on)."""
    import bpy
    figure = muscles.Figure.load(MUSCLES)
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
    spot = same_skin(v, base[:len(figure.p)], figure.p)
    coarse = muscles.relief(figure, spot)
    out, mask, texel = make_map(uv, v[tris], spot[tris], coarse[tris], figure, size)
    image = bpy.data.images.new("MuscleNormal", size, size, alpha=False, float_buffer=False)
    image.colorspace_settings.name = "Non-Color"
    rgba = np.ones((size, size, 4), dtype=np.float32)
    rgba[..., :3] = out[::-1]
    image.pixels.foreach_set(rgba.ravel())
    image.filepath_raw = path
    image.file_format = "PNG"
    image.save()
    log("muscle lines in", path, "%.2f mm a texel" % (texel * 1000))


def same_skin(points, base, figure):
    """Where on the figure these points of the body are: both are MakeHuman's own skin, point for point."""
    out = np.zeros_like(points)
    for lo in range(0, len(points), 1000):
        d = ((points[lo:lo + 1000, None] - base[None]) ** 2).sum(-1)
        near = np.argpartition(d, 4, axis=1)[:, :4]
        w = 1.0 / (np.take_along_axis(d, near, axis=1) + 1e-9) ** 2
        out[lo:lo + 1000] = (figure[near] * (w / w.sum(1, keepdims=True))[..., None]).sum(1)
    return out
