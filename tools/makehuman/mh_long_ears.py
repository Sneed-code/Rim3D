"""Draws any head's own ears out into a harpy's long points (docs/design/harpies.md). Works from the shape alone, so it
fits every head, face and build; the creator's HarpyEars morph (creator.json "long_ears", mh_export.py)."""
import numpy as np


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def long_ears(pts, head, length=0.165, up=27.0, back=70.0, slim=0.74):
    """pts: skin points (metres, z up, facing -y), head: the head joint. Returns the moved points.
    length: how far the tip goes out; up, back: its direction in degrees from straight out; slim: how thin the point is."""
    pts = np.asarray(pts, float)
    out = pts.copy()
    hx, hz = head[0], head[2]
    face = pts[(pts[:, 2] > hz - 0.02) & (pts[:, 2] < hz + 0.12)]
    width = np.abs(face[:, 0] - hx).max()
    for sx in (1.0, -1.0):
        ear = face[(face[:, 0] - hx) * sx > width * 0.82]
        if len(ear) < 8:
            continue
        y0, y1, z0, z1 = ear[:, 1].min(), ear[:, 1].max(), ear[:, 2].min(), ear[:, 2].max()
        lat = (pts[:, 0] - hx) * sx
        # The skull's side at the ear: what lies just in front of it.
        ring = (pts[:, 1] > y0 - 0.020) & (pts[:, 1] < y0 - 0.004) & (pts[:, 2] > z0) & (pts[:, 2] < z1) & (lat > 0.02)
        skull = np.median(lat[ring]) if ring.any() else width * 0.8
        box = (pts[:, 1] > y0 - 0.012) & (pts[:, 1] < y1 + 0.012) & (pts[:, 2] > z0 - 0.014) & (pts[:, 2] < z1 + 0.016)
        stand = smooth(skull + 0.001, skull + 0.010, lat) * box
        tall = np.clip((pts[:, 2] - z0) / (z1 - z0), 0, 1.1)
        # The rim of the upper ear makes the tip; the bowl and the lobe stay where they are.
        rim = np.clip(smooth(0.30, 1.0, tall) * 0.6 + 0.55 * smooth(y0 + 0.4 * (y1 - y0), y1, pts[:, 1]) * smooth(0.25, 0.7, tall), 0, 1)
        t = stand * rim
        if t.max() <= 0:
            continue
        t = t / t.max()
        u, b = np.radians(up), np.radians(back)
        d = np.array([sx * np.cos(u) * np.cos(b), np.cos(u) * np.sin(b), np.sin(u)])
        tip = pts[np.argmax(t)]
        axis = np.array([tip[0], (y0 + y1) * 0.5 + 0.004, z0 + 0.66 * (z1 - z0)])
        rel = pts - axis
        across = rel - (rel @ d)[:, None] * d
        out += -across * (slim * t ** 0.8)[:, None] + d * (length * t ** 1.5)[:, None]
    return out


def draw_out_ears(rig, body, log=print, **how):
    """long_ears on a body in Blender, before anything is hung on it."""
    m = np.array(body.matrix_world)
    p = np.empty(len(body.data.vertices) * 3, dtype=np.float64)
    body.data.vertices.foreach_get("co", p)
    world = p.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3]
    head = rig.data.bones.get("head")
    if head is None:
        return
    moved = long_ears(world, np.array(rig.matrix_world @ head.head_local), **how) - world
    body.data.vertices.foreach_set("co", (p.reshape(-1, 3) + moved @ np.linalg.inv(m[:3, :3]).T).astype(np.float32).ravel())
    body.data.update()
    far = np.linalg.norm(moved, axis=1)
    log("long ears: %d points, up to %.1f cm" % ((far > 1e-4).sum(), far.max() * 100))
