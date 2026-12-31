"""The Ordo Historia's hair: some six thousand strands combed back from the hairline into a coiled knot, thick enough to be drawn as
real threads (Nanite), with one small sheet for their tone from root to tip. Everything is in ordo.py's frame."""
import math
import os

import bpy
import numpy as np
from mathutils import Vector
from PIL import Image

LINE = [(.052, -.075, 1.262), (.070, -.077, 1.314), (.106, -.073, 1.316), (.119, -.068, 1.330), (.136, -.060, 1.344), (.156, -.044, 1.358), (.169, -.022, 1.367), (.172, 0, 1.364)]
NAPE = [(.030, .073, 1.256), (.002, .062, 1.250), (-.022, .038, 1.246), (-.032, 0, 1.244)]


class Comb:
    """Her scalp by numbers: u goes once round the hairline, t from there to the knot."""

    def __init__(self, solid):
        self.solid = solid
        self.mid = Vector((.055, 0, 1.325))
        self.knot = self.on(Vector((-.046, 0, 1.388)), .004)
        self.out = (self.knot - self.mid).normalized()
        self.side = Vector((0, 1, 0))
        self.up = self.out.cross(self.side).normalized() * -1
        flip = lambda v: (v[0], -v[1], v[2])
        ring = LINE + [flip(v) for v in LINE[-2::-1]] + NAPE + [flip(v) for v in NAPE[-2::-1]]
        A = np.array(ring + ring[:1], float)
        for _ in range(3):  # round the corners off
            A = np.concatenate([np.stack([.75 * A[:-1] + .25 * A[1:], .25 * A[:-1] + .75 * A[1:]], 1).reshape(-1, 3)])
            A = np.vstack([A, A[:1]])
        d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(A, axis=0), axis=1))]
        self.A, self.d = A, d / d[-1]

    def on(self, v, lift):
        d = (v - self.mid).normalized()
        hit = self.solid.ray_cast(self.mid + d * .3, -d)
        return hit[0] + hit[1] * lift if hit[0] is not None else self.mid + d * .09

    def spot(self, u, t, lift=0.0):
        a = Vector([float(np.interp(u % 1, self.d, self.A[:, i])) for i in range(3)])
        w = a - self.knot
        w = Vector((0, w.dot(self.side), w.dot(self.up))).normalized()
        end = self.knot + (self.side * w.y + self.up * w.z) * .013
        return self.on(a.lerp(end, t), lift)

    def grid(self, nu=220, nt=40):
        """The scalp under the comb and which way is up from it."""
        P = np.array([[self.spot(u, t)[:] for t in np.linspace(0, 1, nt)] for u in np.arange(nu) / nu])
        du = np.roll(P, -1, 0) - np.roll(P, 1, 0)
        dt = np.gradient(P, axis=1)
        N = np.cross(du, dt)
        N /= np.linalg.norm(N, axis=2, keepdims=True) + 1e-9
        N *= np.sign((N * (P - np.array(self.mid))).sum(2, keepdims=True))
        return P, N


def look_up(G, u, t):
    """Between the points of a grid that closes on itself in u."""
    nu, nt = G.shape[:2]
    a, b = (u % 1) * nu, np.clip(t, 0, 1) * (nt - 1.001)
    i, j = a.astype(int), b.astype(int)
    f, k = (a - i)[..., None], (b - j)[..., None]
    i0, i1 = i % nu, (i + 1) % nu
    return (G[i0, j] * (1 - f) + G[i1, j] * f) * (1 - k) + (G[i0, j + 1] * (1 - f) + G[i1, j + 1] * f) * k


def threads(P, r, g, sides=3):
    """Strands (n, m, 3) with radii (n, m) as thin tubes: points, triangles, and a sheet place for each point."""
    n, m = P.shape[:2]
    D = np.gradient(P, axis=1)
    D /= np.linalg.norm(D, axis=2, keepdims=True) + 1e-12
    a = np.cross(D, np.array((.31, .17, .93)))
    a /= np.linalg.norm(a, axis=2, keepdims=True) + 1e-12
    b = np.cross(D, a)
    w = 2 * math.pi * np.arange(sides) / sides
    V = P[:, :, None] + r[:, :, None, None] * (np.cos(w)[None, None, :, None] * a[:, :, None] + np.sin(w)[None, None, :, None] * b[:, :, None])
    at = lambda i, j, k: (i * m + j) * sides + k % sides
    i, j, k = np.meshgrid(np.arange(n), np.arange(m - 1), np.arange(sides), indexing="ij")
    F = np.stack([at(i, j, k), at(i, j, k + 1), at(i, j + 1, k + 1), at(i, j + 1, k)], -1).reshape(-1, 4)
    u = np.broadcast_to(g.random(n)[:, None, None], (n, m, sides))
    v = np.broadcast_to(np.linspace(0, 1, m)[None, :, None], (n, m, sides))
    return V.reshape(-1, 3), F, np.stack([u, v], -1).reshape(-1, 2)


def taper(m, root=.55, tip=.25):
    t = np.linspace(0, 1, m)
    return np.minimum(1, np.minimum(root + t * 6, tip + (1 - t) * 6))


def combed(comb, g, box):
    P, N = comb.grid()
    n, m = 6400, 15
    grown = g.random(n)
    t0 = np.where(grown < .42, g.uniform(-.012, .016, n).clip(0), g.uniform(.01, .80, n))
    s = np.linspace(0, 1, m)[None]
    t = t0[:, None] + (1 - t0[:, None]) * s
    u0 = g.permutation((np.arange(n) + g.random(n)) / n)  # evenly round, so no scalp shows
    locks = (np.arange(120) + g.uniform(.15, .85, 120)) / 120
    near = locks[np.abs((u0[:, None] - locks[None] + .5) % 1 - .5).argmin(1)]
    pull = ((near - u0 + .5) % 1 - .5)[:, None]
    # strands of a lock draw together on the way, and each wanders a little of its own
    wave = .0016 * np.sin(2 * math.pi * (t * g.uniform(.6, 1.6, (n, 1)) + g.random((n, 1)))) * np.sin(math.pi * s)
    lean = .010 * np.sin(2 * math.pi * (3 * near + .2))[:, None] * np.sin(math.pi * t)
    u = u0[:, None] + pull * .45 * np.clip(t * 2.2, 0, 1) + wave + lean
    full = .0012 + .0070 * np.sin(math.pi * np.minimum(1, t * 1.02)) ** .8 + .0050 * t ** 3
    height = g.random((n, 1)) ** .55 * (.80 + .20 * np.sin(40 * near + 1))[:, None]
    grow = np.clip((t - t0[:, None]) / .16, 0, 1)
    lift = .0005 + (full * height) * np.where(t0[:, None] < .02, np.clip(t / .10, 0, 1) ** .7, grow)
    Q = look_up(P, u, t) + look_up(N, u, t) * lift[..., None]
    r = np.full((n, m), 1.0) * g.uniform(.00019, .00030, (n, 1)) * taper(m)
    (x0, x1), (z0, z1) = box
    hole = (Q[..., 1] > .03) & (Q[..., 0] > x0 - .004) & (Q[..., 0] < x1 + .003) & (Q[..., 2] > z0 - .003) & (Q[..., 2] < z1 + .003)
    hit = hole.any(1)
    keep = ~hole[:, 0]
    first = np.where(hit, hole.argmax(1), m)
    out = [(Q[keep & ~hit], r[keep & ~hit])]
    # those that meet the hatch were cut at its rim when it was opened
    for c in range(3, m):
        w = keep & hit & (first == c)
        if w.any():
            q, rr = Q[w][:, :c].copy(), r[w][:, :c].copy()
            idx = np.linspace(0, c - 1, m)
            a, f = np.minimum(idx.astype(int), c - 2), (idx - np.minimum(idx.astype(int), c - 2))[None, :, None]
            out.append((q[:, a] * (1 - f) + q[:, a + 1] * f, rr[:, a]))
    # the short soft ones along the hairline
    k, mm = 900, 7
    bu, bs = g.random(k), np.linspace(0, 1, mm)[None]
    bt = g.uniform(-.02, .004, (k, 1)).clip(0) + bs * g.uniform(.05, .15, (k, 1))
    front = g.uniform(0, .0028, (k, 1)) * (1 - bs)
    q = look_up(P, bu[:, None] + .012 * g.normal(size=(k, 1)) * bs, bt)
    ahead = look_up(P, np.repeat(bu[:, None], mm, 1), np.zeros((k, mm))) - look_up(P, np.repeat(bu[:, None], mm, 1), np.full((k, mm), .03))
    ahead /= np.linalg.norm(ahead, axis=2, keepdims=True)
    q = q + ahead * front[..., None] + look_up(N, np.repeat(bu[:, None], mm, 1), bt) * (.0003 + .0009 * bs)[..., None]
    ok = ~((q[..., 1] > .03) & (q[..., 0] > x0 - .004) & (q[..., 0] < x1 + .003) & (q[..., 2] > z0 - .003) & (q[..., 2] < z1 + .003)).any(1)
    out.append((q[ok], np.full((ok.sum(), mm), .00011) * taper(mm, .6, .1)))
    # and what has come loose
    k, mm = 70, 13
    lu, ls = g.random((k, 1)), np.linspace(0, 1, mm)[None]
    lt = g.uniform(.0, .5, (k, 1)) + ls * g.uniform(.15, .45, (k, 1))
    q = look_up(P, lu + ls * g.normal(size=(k, 1)) * .05, lt) + look_up(N, np.repeat(lu, mm, 1), lt) * (.006 + g.uniform(.002, .010, (k, 1)) * np.sin(math.pi * ls * g.uniform(.5, .9, (k, 1))))[..., None]
    ok = ~((q[..., 1] > .02) & (q[..., 0] > x0 - .02) & (q[..., 0] < x1 + .02) & (q[..., 2] > z0 - .02) & (q[..., 2] < z1 + .02)).any(1)
    out.append((q[ok], np.full((ok.sum(), mm), .00010) * taper(mm, .6, .1)))
    return out


def knot(comb, g):
    """One rope of hair twisted and wound round itself, its end tucked under."""
    X, Y, Z = (np.array(v[:]) for v in (comb.side, comb.up, comb.out))
    O = np.array(comb.knot[:])
    n, m = 1500, 72
    s = np.linspace(0, 1, m)

    def rope(q):
        a = 2 * math.pi * 2.05 * q
        r = .0205 - .0150 * q ** 1.1
        h = .0045 + .0125 * q ** 1.2 - .010 * np.clip((q - .93) / .07, 0, 1)
        return O + (np.cos(a) * r)[:, None] * X + (np.sin(a) * r)[:, None] * Y + h[:, None] * Z, .0092 - .0022 * q - .003 * np.clip((q - .9) / .1, 0, 1)
    C, thick = rope(s)
    D = np.gradient(C, axis=0)
    D /= np.linalg.norm(D, axis=1, keepdims=True)
    A = np.cross(D, Z)
    A /= np.linalg.norm(A, axis=1, keepdims=True)
    B = np.cross(D, A)
    # two plies twisted together, each strand near the outside of its ply
    ply = g.integers(0, 2, n)[:, None] * math.pi
    turn = 2 * math.pi * 3.2 * s[None] + ply
    a, rad = g.uniform(0, 2 * math.pi, (n, 1)), .60 * np.sqrt(g.uniform(.45, 1, (n, 1)))
    wob = .035 * np.sin(2 * math.pi * (s[None] * g.uniform(1, 4, (n, 1)) + g.random((n, 1))))
    ca = .42 * np.cos(turn) + (rad + wob) * np.cos(a + turn)
    cb = .42 * np.sin(turn) + (rad + wob) * np.sin(a + turn)
    Q = C[None] + (ca * thick[None])[..., None] * A[None] + (cb * thick[None])[..., None] * B[None]
    return [(Q, np.full((n, m), .00025) * taper(m))], (C, thick * .60)


def brows(comb, g):
    out = []
    for s in (-1, 1):
        Q = []
        for _ in range(190):
            t = g.random() ** .9 * .93
            y = .0120 + .037 * t
            z = 1.3225 + .0105 * math.sin(min(1, t * 1.25) * 1.9) - .006 * t + g.uniform(-.0024, .0024) * (1 - .75 * t)
            hit = comb.solid.ray_cast(Vector((.30, s * y, z)), Vector((-1, 0, 0)))
            if hit[0] is None:
                continue
            d = Vector((-.10 - .5 * t, s, (.70 - 1.2 * t) + g.uniform(-.15, .15))).normalized() * g.uniform(.0055, .0088)
            row = []
            for f in np.linspace(0, 1, 5):
                e = comb.solid.find_nearest(hit[0] + d * f)
                row.append((e[0] + e[1] * (.0002 + .0009 * math.sin(math.pi * f * .8)))[:])
            Q.append(row)
        Q = np.array(Q)
        out.append((Q, np.full(Q.shape[:2], .00014) * taper(5, .8, .1)))
    return out


def on_door(comb, g, box, side, swing):
    (x0, x1), (z0, z1) = box
    n, m = 620, 9
    xs = np.linspace(x1 - .0006, x0 + .0006, m)
    S = np.array([[side(comb.solid, x, z) for x in xs] for z in np.linspace(z0 - .004, z1 + .004, 30)])
    zz = g.uniform(z0 + .0004, z1 - .0004, (n, 1))
    z = np.clip(zz + (xs[None] - x0) * .06 - .002 + .0006 * np.sin(xs[None] * 90 + 6 * g.random((n, 1))), z0, z1)
    f = (z - (z0 - .004)) / (z1 - z0 + .008) * 29
    i = f.astype(int).clip(0, 28)
    y = S[i, np.arange(m)[None]] * (1 - (f - i)) + S[i + 1, np.arange(m)[None]] * (f - i) + .0003 + .0022 * g.random((n, 1))
    x = np.repeat(xs[None], n, 0) + g.uniform(-.0008, .0008, (n, 1))
    Q = np.stack([x, y, z, np.ones_like(x)], -1) @ np.array(swing).T
    return [(Q[..., :3], np.full((n, m), .00025) * taper(m, .8, .8))]


def sheets(folder):
    """Tone from root to tip, a column a strand: brown going grey, some quite white."""
    os.makedirs(folder, exist_ok=True)
    g = np.random.default_rng(5)
    w, h = 512, 256
    tone = np.array((66, 52, 42)) * (1 + .26 * g.normal(size=(w, 1))).clip(.5, 1.7)
    grey = g.random((w, 1)) < .15
    tone = np.where(grey, np.array((146, 140, 132)) * g.uniform(.75, 1.1, (w, 1)), tone)
    v = np.linspace(0, 1, h)[:, None, None]
    slow = np.cumsum(g.normal(size=(h, w, 1)), 0)
    slow = (slow - slow.mean(0)) / (slow.std(0) + 1e-6)
    c = tone[None] * (.72 + .34 * np.clip(v * 5, 0, 1) + .06 * slow + .05 * g.normal(size=(h, w, 1)))
    rough = (.40 + .05 * slow[..., 0] + .05 * g.normal(size=(1, w))).clip(.25, .65)
    orm = np.stack([.62 + .38 * np.clip(v[..., 0] * 6, 0, 1) * np.ones((1, w)), rough, np.zeros((h, w))], -1)
    k = g.normal(size=(h, w)) * .16
    nrm = np.stack([.5 + .5 * k, .5 + .5 * np.roll(k, 3, 0) * .5, np.full((h, w), .98)], -1)
    for tag, a in (("BaseColor", c / 255), ("ORM", orm), ("Normal", nrm)):
        Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).save(f"{folder}/T_OrdoHair_{tag}.png")


def material(folder):
    m = bpy.data.materials.new("OrdoHair")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]

    def tex(tag):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(f"{folder}/T_OrdoHair_{tag}.png")
        if tag != "BaseColor":
            t.image.colorspace_settings.name = "Non-Color"
        return t.outputs[0]
    nt.links.new(tex("BaseColor"), b.inputs["Base Color"])
    s = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tex("ORM"), s.inputs[0])
    nt.links.new(s.outputs[1], b.inputs["Roughness"])
    nt.links.new(s.outputs[2], b.inputs["Metallic"])
    n = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(tex("Normal"), n.inputs["Color"])
    nt.links.new(n.outputs[0], b.inputs["Normal"])
    return m


def build(out):
    import ordo  # here, since ordo combs its cap with this file
    from human import Human
    solid = ordo.BVHTree.FromBMesh(ordo.skull(Human((.043, 0, .627))))
    g = np.random.default_rng(9)
    comb = Comb(solid)
    bun, (C, thick) = knot(comb, g)
    Vs, Fs, UVs, at = [], [], [], 0
    made = [threads(P, r, g) for P, r in combed(comb, g, ordo.HATCH) + bun + brows(comb, g) + on_door(comb, g, ordo.HATCH, ordo.side, ordo.opened(solid))]
    made.append(threads(C[None], thick[None], g, 14))  # the rope's dark inside
    for V, F, uv in made:
        Vs.append(V)
        Fs.append(F + at)
        UVs.append(uv)
        at += len(V)
    V, F, uv = np.vstack(Vs), np.vstack(Fs), np.vstack(UVs)
    me = bpy.data.meshes.new("Hair")
    me.from_pydata((V[:, (1, 0, 2)] * (1, -1, 1)).tolist(), [], F.tolist())
    lay = me.uv_layers.new(name="UVMap")
    lay.data.foreach_set("uv", uv[F.ravel()].astype(np.float32).ravel())
    me.polygons.foreach_set("use_smooth", np.ones(len(F), bool))
    folder = os.path.join(out, "work")
    sheets(folder)
    me.materials.append(material(folder))
    o = bpy.data.objects.new("Hair", me)
    bpy.context.scene.collection.objects.link(o)
    print("HAIR", len(F) * 2, "tris", flush=True)
    return o
