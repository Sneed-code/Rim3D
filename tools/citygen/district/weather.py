"""One rule that ages every piece of a place: where rain and dust get to, worked out once when a piece is made and kept in its vertex colours.

The game's surfaces multiply their scan by the vertex colour already, so this costs nothing while playing: no texture, no new material, no draw.
What it looks at, for every corner of every face:
  dirt    corners, joints and undersides that wiping and rain never reach (short rays round the face)
  run-off dark water marks that start under a ledge and fade downwards
  moss    level tops that stay wet, and the foot of a wall
  chips   narrow bevels at the edge of a plate, some down to rust, some bare
Glass, lamps, cloth in the hand, goods and people keep their colour. Seeded by position: the same piece always comes out the same.
"""
import hashlib
import math
import os
import pickle

from mathutils import Vector
from mathutils.bvhtree import BVHTree

PAINT = {"VN_WHITE", "VN_GREY", "VN_BONE", "VN_TREAD", "VN_DARKM", "VN_NAVY", "VN_SEAT", "VN_GOLD", "VN_STEEL", "VN_STATUE", "VN_CRIMSON", "SHUTTER", "SHUTTERBOX"}
PALE = {"VN_WHITE", "VN_GREY", "VN_BONE", "VN_TREAD", "VN_SEAT", "VN_NAVY", "SHUTTER"}      # show water marks and chips most
DIRT, RUN, MOSS, RUST, BARE = (.42, .37, .30), (.50, .44, .36), (.52, .57, .34), (.42, .23, .12), (.62, .60, .56)
REACH = .7          # metres: how near a neighbour must be to hold dirt
LEDGE = 1.6         # metres below a ledge a water mark can be seen


def hash01(*k):
    n = 0
    for q in k:
        n = (n * 73856093 + int(math.floor(q * 97 + .5)) * 19349663 + 83492791) & 0xffffffff
        n ^= n >> 13
    return ((n * 1274126177) & 0xffffffff) / 4294967296.0


def rays(n):
    """Six directions over a face: straight out and five leaning ones."""
    t = n.orthogonal().normalized()
    b = n.cross(t)
    out = [n]
    for k in range(5):
        g = 2 * math.pi * k / 5
        out.append((n * .5 + (t * math.cos(g) + b * math.sin(g)) * .87).normalized())
    return out


def soften(a, b, t):
    return tuple(p + (q - p) * t for p, q in zip(a, b))


def key(m):
    h = hashlib.sha1(open(__file__, "rb").read())
    h.update(pickle.dumps((m.v, m.f, m.m, m.mats, m.c), 4))
    return h.hexdigest()


def age(m, base=0.0, amount=1.0):
    """Changes the mesh's colours to one per corner (a list where there was one per face). base: height of the piece's foot over the street."""
    store = os.environ.get("RIM3D_WEATHER")
    path = os.path.join(store, key(m) + ".pkl") if store else None
    if path and os.path.exists(path):
        m.c = pickle.load(open(path, "rb"))
        return m
    v = [Vector(p) for p in m.v]
    tree = BVHTree.FromPolygons(m.v, m.f, all_triangles=False)
    up = Vector((0, 0, 1))
    seen = {}
    done = []
    for f, mat, col in zip(m.f, m.m, m.c):
        name = m.mats[mat]
        if name not in PAINT or len(f) < 3:
            done.append(col)
            continue
        n = Vector((0, 0, 0))
        for i in range(len(f)):
            a, b = v[f[i]], v[f[(i + 1) % len(f)]]
            n += Vector(((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)))
        if n.length < 1e-9:
            done.append(col)
            continue
        area = n.length / 2
        n.normalize()
        mid = sum((v[i] for i in f), Vector()) / len(f)
        longest = max((v[f[i]] - v[f[i - 1]]).length for i in range(len(f)))
        bevel = len(f) == 4 and area / max(longest, 1e-6) < .034 and longest > .12
        chip = hash01(mid.x, mid.y, mid.z) if bevel and name in PALE else 1.0
        corners = []
        for i in f:
            p = v[i]
            k = (i, round(n.x, 1), round(n.y, 1), round(n.z, 1))
            if k not in seen:
                q = p + (mid - p) * .04 + n * .006
                shut = sum(1.0 - h[3] / REACH for h in (tree.ray_cast(q, d, REACH) for d in rays(n)) if h[0] is not None) / 6
                run = 0.0
                if abs(n.z) < .5:
                    h = tree.ray_cast(p + (mid - p) * .02 + n * .035, up, LEDGE)
                    if h[0] is not None:
                        run = (1.0 - h[3] / LEDGE) * (.35 + .65 * hash01(p.x * 3, p.y * 3))
                sky = n.z > .7 and tree.ray_cast(q, up, 6.0)[0] is None
                seen[k] = shut, run, sky
            shut, run, sky = seen[k]
            c = (1.0, 1.0, 1.0)
            c = soften(c, DIRT, min(.75, shut * 1.1) * amount)
            if name in PALE:
                c = tuple(a * b for a, b in zip(c, soften((1, 1, 1), RUN, .75 * run * amount)))
            foot = p.z + base
            if sky:
                c = tuple(a * b for a, b in zip(c, soften((1, 1, 1), MOSS, (.35 + .5 * hash01(p.x, p.y)) * amount)))
            elif abs(n.z) < .5 and foot < .9:
                c = tuple(a * b for a, b in zip(c, soften((1, 1, 1), MOSS, (1 - foot / .9) * .7 * amount)))
            if chip < .30:
                c = tuple(a * b for a, b in zip(c, soften((1, 1, 1), RUST if chip < .13 else BARE, .85 * amount)))
            corners.append(tuple(round(a * b, 3) for a, b in zip(col, c)))
        done.append(corners)
    m.c = done
    if path:
        os.makedirs(store, exist_ok=True)
        pickle.dump(done, open(path, "wb"), 4)
    return m
