"""Grows the tropical tree models named in forests/NEW_PIECES.md from real bark, twig and leaf scans.

Trunks are one swept surface with plank buttresses, branches grow by space colonisation (so they reach for the
light like real ones), and foliage is real scanned twigs set on the branch tips. Each build_* returns one mesh.
"""
import math
import random

import bpy
import numpy as np
from mathutils import Matrix, Vector, kdtree

import assetlib as A


class Builder:
    """Collects quads/tris with UVs and material slots, then makes one mesh."""

    def __init__(self):
        self.v, self.f, self.uv, self.m, self.mats, self.n, self.smooth = [], [], [], [], [], 0, []

    def slot(self, mat):
        if mat not in self.mats:
            self.mats.append(mat)
        return self.mats.index(mat)

    def grid(self, pts, uvs, mat, wrap=True, smooth=True):
        """pts [rows][cols][3]; wrap closes the columns (tube)."""
        pts = np.asarray(pts, dtype=np.float32)
        r, c, _ = pts.shape
        idx = np.arange(r * c).reshape(r, c) + self.n
        self.v.append(pts.reshape(-1, 3))
        self.n += r * c
        nxt = np.roll(idx, -1, axis=1) if wrap else None
        cc = c if wrap else c - 1
        a, b = idx[:-1, :cc], (nxt[:-1] if wrap else idx[:-1, 1:])
        d, e = idx[1:, :cc], (nxt[1:] if wrap else idx[1:, 1:])
        q = np.stack([a, b, e, d], -1).reshape(-1, 4)
        u = np.asarray(uvs[0], dtype=np.float32)  # cols+1
        w = np.asarray(uvs[1], dtype=np.float32)  # rows
        ua, ub = np.tile(u[:cc], (r - 1, 1)), np.tile(u[1:cc + 1], (r - 1, 1))
        va, vb = np.tile(w[:-1, None], (1, cc)), np.tile(w[1:, None], (1, cc))
        uv = np.stack([np.stack([ua, va], -1), np.stack([ub, va], -1), np.stack([ub, vb], -1), np.stack([ua, vb], -1)], 2)
        self.f.append((np.full(len(q), 4), q.reshape(-1)))
        self.uv.append(uv.reshape(-1, 2))
        self.m.append(np.full(len(q), self.slot(mat)))
        self.smooth.append(np.full(len(q), smooth))

    def stamp(self, proto, mats4):
        """Copies a prepared mesh (see proto()) at every 4x4 matrix."""
        k = len(mats4)
        if not k:
            return
        M = np.asarray(mats4, dtype=np.float32)
        v = np.einsum("kij,nj->kni", M[:, :3, :3], proto["v"]) + M[:, None, :3, 3]
        nv = len(proto["v"])
        off = (np.arange(k) * nv + self.n)[:, None]
        self.v.append(v.reshape(-1, 3))
        self.n += nv * k
        self.f.append((np.tile(proto["ls"], k), (proto["li"][None] + off).reshape(-1)))
        self.uv.append(np.tile(proto["uv"], (k, 1)))
        remap = np.array([self.slot(m) for m in proto["mats"]])
        self.m.append(np.tile(remap[proto["mi"]], k))
        self.smooth.append(np.full(len(proto["ls"]) * k, True))

    def mesh(self, name):
        me = bpy.data.meshes.new(name)
        v = np.concatenate(self.v)
        ls = np.concatenate([f[0] for f in self.f]).astype(np.int32)
        li = np.concatenate([f[1] for f in self.f]).astype(np.int32)
        me.vertices.add(len(v))
        me.vertices.foreach_set("co", v.reshape(-1))
        me.loops.add(len(li))
        me.loops.foreach_set("vertex_index", li)
        me.polygons.add(len(ls))
        me.polygons.foreach_set("loop_start", np.concatenate([[0], np.cumsum(ls)[:-1]]).astype(np.int32))
        me.polygons.foreach_set("material_index", np.concatenate(self.m).astype(np.int32))
        me.polygons.foreach_set("use_smooth", np.concatenate(self.smooth))
        uvl = me.uv_layers.new(name="UVMap")
        uvl.data.foreach_set("uv", np.concatenate(self.uv).reshape(-1))
        for m in self.mats:
            me.materials.append(m)
        me.update(calc_edges=True)
        me.validate()
        return me


def proto(me, base="low"):
    """Numpy copy of a mesh for stamping; triangle-heavy scans are fine, they are only stored once here."""
    v = np.empty(len(me.vertices) * 3, dtype=np.float32)
    me.vertices.foreach_get("co", v)
    li = np.empty(len(me.loops), dtype=np.int32)
    me.loops.foreach_get("vertex_index", li)
    ls = np.empty(len(me.polygons), dtype=np.int32)
    me.polygons.foreach_get("loop_total", ls)
    mi = np.empty(len(me.polygons), dtype=np.int32)
    me.polygons.foreach_get("material_index", mi)
    uv = np.empty(len(me.loops) * 2, dtype=np.float32)
    me.uv_layers[0].data.foreach_get("uv", uv)
    return {"v": v.reshape(-1, 3), "li": li, "ls": ls, "mi": mi, "uv": uv.reshape(-1, 2), "mats": list(me.materials)}


def frame_matrix(pos, up, spin, scale, squash=1.0):
    """Matrix whose local Z runs along `up`."""
    z = Vector(up).normalized()
    q = z.to_track_quat("Z", "Y")
    m = Matrix.Translation(pos) @ q.to_matrix().to_4x4() @ Matrix.Rotation(spin, 4, "Z")
    return m @ Matrix.Diagonal((scale, scale, scale * squash, 1))


def sweep(b, pts, radii, mat, segs, uv_m=1.6, lobes=None, z0=0.0, rnd=None, bump=0.0):
    """Tube along pts. lobes = [(angle, reach, height, width)] adds plank buttresses near the base."""
    pts = [Vector(p) for p in pts]
    rows, vs, dist = [], [], 0.0
    ang = np.linspace(0, 2 * math.pi, segs, endpoint=False)
    t_prev = (pts[1] - pts[0]).normalized()
    side = Vector((1, 0, 0)) if abs(t_prev.x) < 0.9 else Vector((0, 1, 0))
    side = (side - t_prev * side.dot(t_prev)).normalized()
    ph = [rnd.uniform(0, 6.28) for _ in range(6)] if rnd else [0] * 6
    for i, p in enumerate(pts):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        side = (side - t * side.dot(t))
        side = side.normalized() if side.length > 1e-5 else t.orthogonal().normalized()
        up = t.cross(side)
        if i:
            dist += (p - pts[i - 1]).length
        r = np.full(segs, radii[i], dtype=np.float64)
        if bump:
            r *= 1 + bump * (0.6 * np.sin(2 * ang + ph[0] + dist * 0.35) + 0.45 * np.sin(3 * ang + ph[1] - dist * 0.5)
                             + 0.3 * np.sin(5 * ang + ph[2] + dist * 0.9) + 0.18 * np.sin(9 * ang + ph[3] + dist * 1.7))
        if lobes:
            z = dist + z0
            for a, reach, height, width in lobes:
                if z < height * 1.6:
                    d = (ang - a - 0.10 * math.sin(z * 1.3 + a) + math.pi) % (2 * math.pi) - math.pi
                    k = max(0.0, 1 - z / (height * 1.6))
                    r += reach * k ** 2.6 * np.exp(-(d / (width * (1 + 1.4 * (z / height)))) ** 2)
        cs, sn = np.cos(ang) * r, np.sin(ang) * r
        rows.append(np.outer(cs, side) + np.outer(sn, up) + np.array(p))
        vs.append(dist / uv_m)
    circ = max(1, round(2 * math.pi * max(radii[0], radii[len(radii) // 2]) / uv_m))
    b.grid(rows, (np.linspace(0, circ, segs + 1), vs), mat)


def colonise(rnd, start, points, step, reach, kill, first_dir=(0, 0, 1), max_iter=260, tropism=0.12):
    """Space colonisation: nodes grow toward nearby attraction points. Returns nodes and parents."""
    nodes, parent = [Vector(p) for p in start], [i - 1 for i in range(len(start))]
    pts = [Vector(p) for p in points]
    for _ in range(max_iter):
        if not pts:
            break
        kd = kdtree.KDTree(len(nodes))
        for i, n in enumerate(nodes):
            kd.insert(n, i)
        kd.balance()
        pull, keep = {}, []
        for p in pts:
            co, i, d = kd.find(p)
            if d < kill:
                continue
            keep.append(p)
            if d < reach:
                pull.setdefault(i, []).append((p - co).normalized())
        pts = keep
        if not pull:
            break
        before = len(nodes)
        for i, dirs in pull.items():
            d = sum(dirs, Vector()) / len(dirs)
            prev = (nodes[i] - nodes[parent[i]]).normalized() if parent[i] >= 0 else Vector(first_dir)
            d = (d + prev * 0.45 + Vector((0, 0, tropism)) + Vector([rnd.uniform(-1, 1) for _ in range(3)]) * 0.18).normalized()
            q = nodes[i] + d * step
            if kd.find(q)[2] < step * 0.45:
                continue
            nodes.append(q)
            parent.append(i)
        if len(nodes) == before:
            break
    return nodes, parent


def limb_meshes(b, nodes, parent, r_tip, r_base, trunk_n, mat, seg_big=12, power=2.4, bump=0.03, rnd=None):
    """Pipe-model radii, then one tube per unbranched run."""
    n = len(nodes)
    kids = [[] for _ in range(n)]
    for i, p in enumerate(parent):
        if p >= 0:
            kids[p].append(i)
    load = np.zeros(n)
    for i in range(n - 1, -1, -1):
        load[i] = r_tip ** power if not kids[i] else sum(load[k] for k in kids[i]) + 0.02 * r_tip ** power
    rad = load ** (1 / power)
    if r_base:
        scale = r_base / max(rad[trunk_n - 1], 1e-6)
        rad = r_tip + (rad - r_tip) * scale if scale < 1 else rad * (1 + (scale - 1) * (rad / rad[trunk_n - 1]) ** 0.5)
    tips = [i for i in range(n) if not kids[i]]
    done = set()
    order = sorted(range(trunk_n - 1, n), key=lambda i: -rad[i])
    for root in order:
        for k in kids[root]:
            if k in done:
                continue
            run, cur = [root, k], k
            done.add(k)
            while kids[cur]:
                cur2 = max(kids[cur], key=lambda c: rad[c])
                if cur2 in done:
                    break
                run.append(cur2)
                done.add(cur2)
                cur = cur2
            rr = [float(rad[i]) for i in run]
            rr[0] = min(rr[0], rr[1] * 1.15)
            segs = max(4, min(seg_big, int(5 + rr[0] * 28)))
            if rr[0] > 0.012:
                sweep(b, [nodes[i] for i in run], rr, mat, segs, 1.1, bump=bump, rnd=rnd)
    return tips, rad, kids


def bark(name, tex, tint=(1, 1, 1), val=1.0, moss=0.0, sat=1.0, bump=1.0):
    return A.solid_material(f"Bark_{name}", A.ph_tex_maps(tex), tint=tint, val=val, moss=moss, sat=sat, bump=bump, normal_dx=False)


def twig_protos(names):
    """names: list of (polyhaven model, mesh indices)."""
    out = []
    for model, idx in names:
        ms = A.ph_model(model)
        for i in idx:
            out.append(proto(ms[i]))
    return out


def crown_points(rnd, centre, rx, rz, count, pads, flat=0.35, shell=0.55):
    """Attraction points in clumps on a dome, so the crown reads as billowing pads with gaps between."""
    out = []
    for _ in range(pads):
        a, u = rnd.uniform(0, 2 * math.pi), rnd.uniform(0, 1) ** 0.6
        el = math.acos(1 - u * (1 - math.cos(math.radians(100 - 40 * flat))))
        r = rnd.uniform(shell, 1.0)
        c = Vector((math.sin(el) * math.cos(a) * rx * r, math.sin(el) * math.sin(a) * rx * r, math.cos(el) * rz * r))
        s = rx * rnd.uniform(0.16, 0.30)
        for _ in range(max(1, count // pads)):
            d = Vector([rnd.gauss(0, 1) for _ in range(3)])
            d.z *= 0.45
            out.append(Vector(centre) + c + d.normalized() * s * rnd.uniform(0.2, 1) ** 0.5)
    return out


def add_leaves(b, rnd, nodes, parent, rad, thin, centre, protos, scale, count, spread, up=0.55):
    """Twigs along every thin branch, pointing out and up. count = twigs in the whole crown."""
    c = Vector(centre)
    spots = [i for i in range(len(nodes)) if rad[i] < thin and parent[i] >= 0]
    groups = [[] for _ in protos]
    for _ in range(count if spots else 0):
        p = nodes[spots[rnd.randrange(len(spots))]]
        out = (p - c).normalized()
        d = out * rnd.uniform(0.3, 1.0) + Vector((0, 0, up)) + Vector([rnd.uniform(-1, 1) for _ in range(3)]) * 0.75
        q = p + Vector([rnd.uniform(-1, 1) for _ in range(3)]) * spread
        groups[rnd.randrange(len(protos))].append(frame_matrix(q, d, rnd.uniform(0, 6.28), scale * rnd.uniform(0.7, 1.25)))
    for pr, ms in zip(protos, groups):
        b.stamp(pr, [np.array(m) for m in ms])


def trunk_path(rnd, height, wobble, n=16, lean=0.0):
    a = rnd.uniform(0, 6.28)
    pts, x, y, dx, dy = [], 0.0, 0.0, 0.0, 0.0
    for i in range(n):
        f = i / (n - 1)
        dx += rnd.uniform(-1, 1) * wobble
        dy += rnd.uniform(-1, 1) * wobble
        dx *= 0.8
        dy *= 0.8
        x += dx + math.cos(a) * lean * height / n
        y += dy + math.sin(a) * lean * height / n
        pts.append(Vector((x * min(1, f * 5), y * min(1, f * 5), f * height)))
    return pts


def dense_base(pts, upto, step=0.12):
    """Resamples the low trunk finely, so buttresses are smooth."""
    out, z = [], pts[0].z
    def at(zz):
        for a, c in zip(pts, pts[1:]):
            if a.z <= zz <= c.z:
                return a.lerp(c, (zz - a.z) / max(1e-6, c.z - a.z))
        return pts[-1]
    while z < min(upto, pts[-1].z):
        out.append(at(z).copy())
        z += step * (1 + 3 * z / max(upto, 0.1))
    return out + [p for p in pts if p.z > z]


def broadleaf(seed, name, height, crown_r, crown_h, trunk_r, bark_mat, twigs, twig_scale, pads=26, attract=700,
              buttress=0, but_reach=1.0, but_height=3.0, wobble=0.10, step=0.55, leaves=900, flat=0.35, lean=0.0,
              twig_bark=None, r_tip=0.012, up=0.55):
    """Kapok, teak-like canopy trees, cloud laurel: trunk, limbs, crown."""
    rnd = random.Random(seed)
    b = Builder()
    bole = height - crown_h
    path = trunk_path(rnd, bole, wobble, 14, lean)
    top = path[-1]
    centre = top + Vector((0, 0, crown_h * 0.08))
    pts = crown_points(rnd, centre, crown_r, crown_h * 0.92, attract, pads, flat)
    nodes, parent = colonise(rnd, path, pts, step, crown_r * 1.3, step * 1.15, tropism=0.05)
    tips, rad, _ = limb_meshes(b, nodes, parent, r_tip, trunk_r * 0.62, len(path), twig_bark or bark_mat, rnd=rnd)
    dense = dense_base([p - Vector((0, 0, 0.4)) if i == 0 else p for i, p in enumerate(path)], but_height * 2.0 if buttress else 1.5)
    rr = [trunk_r * (1.0 - 0.36 * max(0, p.z) / bole) * (1 + 0.45 * math.exp(-max(0, p.z) / (0.5 + trunk_r))) for p in dense]
    lobes = []
    a0 = rnd.uniform(0, 6.28)
    for k in range(buttress):
        lobes.append((a0 + 2 * math.pi * k / buttress + rnd.uniform(-0.22, 0.22), but_reach * rnd.uniform(0.6, 1.2),
                      but_height * rnd.uniform(0.7, 1.15), rnd.uniform(0.075, 0.12)))
    lobes = [(((a + math.pi) % (2 * math.pi)) - math.pi, *r) for a, *r in lobes]
    sweep(b, dense, rr, bark_mat, 160 if buttress else 40, 1.8, lobes, z0=0.0, rnd=rnd, bump=0.035)
    add_leaves(b, rnd, nodes, parent, rad, r_tip * 2.6, centre - Vector((0, 0, crown_h * 0.4)), twigs, twig_scale, leaves, step * 0.5, up)
    me = b.mesh(name)
    print("TREE", name, "polys", len(me.polygons), "tips", len(tips), "dims", tuple(round(x, 1) for x in A.dims(me)), flush=True)
    return me


def leaf_card(b, mat, uv, base, direction, length, width, droop=0.5, fold=0.22, rows=7, roll=0.0, stem=0.0, stem_mat=None):
    """Curved, folded leaf. uv = (u0,v0,u1,v1, axis) where the leaf base is at v0 (axis 'v') or u0 ('u')."""
    d = Vector(direction).normalized()
    side = d.cross(Vector((0, 0, 1)))
    side = side.normalized() if side.length > 0.05 else Vector((1, 0, 0))
    side = Matrix.Rotation(roll, 3, d) @ side
    p, pts = Vector(base), []
    if stem:
        q, sp, sr = Vector(base), [Vector(base)], [0.022 * max(0.5, length)]
        for i in range(5):
            q = q + d * stem / 5
            d = (d + Vector((0, 0, -0.10 * droop))).normalized()
            sp.append(q.copy())
            sr.append(sr[-1] * 0.86)
        sweep(b, sp, sr, stem_mat or mat, 5, 1.0)
        p = q
    for i in range(rows):
        f = i / (rows - 1)
        nrm = side.cross(d).normalized()
        lift = fold * width * 0.5
        pts.append([p - side * width / 2 + nrm * lift, p - side * width / 4 + nrm * lift * 0.42, p,
                    p + side * width / 4 + nrm * lift * 0.42, p + side * width / 2 + nrm * lift])
        p = p + d * (length / (rows - 1))
        d = (d + Vector((0, 0, -droop * 1.7 / rows * (0.4 + f * 1.4)))).normalized()
    u0, v0, u1, v1, axis = uv
    r, c = rows, 5
    arr = np.asarray([[list(q) for q in row] for row in pts], dtype=np.float32)
    idx = np.arange(r * c).reshape(r, c) + b.n
    b.v.append(arr.reshape(-1, 3))
    b.n += r * c
    faces, uvs = [], []
    for i in range(r - 1):
        for j in range(c - 1):
            faces += [idx[i, j], idx[i, j + 1], idx[i + 1, j + 1], idx[i + 1, j]]
            for (ii, jj) in ((i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j)):
                fv, fu = ii / (r - 1), jj / (c - 1)
                uvs.append((u0 + (u1 - u0) * fu, v0 + (v1 - v0) * fv) if axis == "v" else (u0 + (u1 - u0) * fv, v0 + (v1 - v0) * fu))
    k = (r - 1) * (c - 1)
    b.f.append((np.full(k, 4), np.array(faces)))
    b.uv.append(np.array(uvs, dtype=np.float32))
    b.m.append(np.full(k, b.slot(mat)))
    b.smooth.append(np.full(k, True))


# Hand-read leaf rectangles in the scan atlases: u0, v0, u1, v1 (v up), base at v0.
FERN_FRONDS = [("pjAh72", (0.02, 0.03, 0.36, 0.99, "v")), ("pjAh72", (0.67, 0.19, 0.98, 0.93, "v")),
               ("pjAhO2", (0.01, 0.32, 0.28, 0.99, "v"))]
BANANA = [("pgend2", (0.05, 0.33, 0.28, 0.91, "v")), ("pgfhf2", (0.42, 0.45, 0.65, 0.99, "v")), ("pgfhf2", (0.74, 0.42, 0.97, 0.99, "v")),
          ("pgend2", (0.32, 0.38, 0.51, 0.86, "v"))]
PHILO = [("qirhD2", (0.12, 0.08, 0.88, 0.93, "v")), ("qirhT2", (0.12, 0.10, 0.86, 0.92, "v")), ("qirhx2", (0.17, 0.10, 0.83, 0.90, "v"))]


def leafmat(i, **kw):
    return A.leaf_material(f"MS_{i}", A.maps_of(A.ms_dir(i)), **kw)


def tree_fern(seed, name, trunk_h=3.2, fronds=22, length=2.1):
    rnd = random.Random(seed)
    b = Builder()
    bk = bark("fern", "palm_bark", tint=(0.45, 0.36, 0.30), val=0.7, moss=0.25)
    path = trunk_path(rnd, trunk_h, 0.03, 12, 0.03)
    path[0].z = -0.3
    sweep(b, path, [0.13 * (1 + 0.8 * math.exp(-max(0, p.z) / 0.3)) for p in path], bk, 18, 0.6, bump=0.07, rnd=rnd)
    top = path[-1]
    for k in range(fronds):
        a = k * 2.399 + rnd.uniform(-0.2, 0.2)
        f = k / fronds
        el = 1.15 - 1.35 * f + rnd.uniform(-0.12, 0.12)
        d = Vector((math.cos(a) * math.cos(el), math.sin(a) * math.cos(el), math.sin(el)))
        i, uv = FERN_FRONDS[k % len(FERN_FRONDS)]
        L = length * rnd.uniform(0.8, 1.12) * (0.75 + 0.5 * min(1, f * 2))
        leaf_card(b, leafmat(i, val=0.62, sat=0.92, translucent=0.5), uv, top + d * 0.05, d, L, L * 0.40, 0.95, 0.25, 9, rnd.uniform(-0.2, 0.2))
    # skirt of old brown fronds hanging down the trunk
    for k in range(7):
        a = rnd.uniform(0, 6.28)
        d = Vector((math.cos(a) * 0.7, math.sin(a) * 0.7, -0.6))
        leaf_card(b, A.leaf_material("fern_dead", A.maps_of(A.ms_dir("pjAh72")), tint=(0.55, 0.28, 0.12), val=0.5, translucent=0.2),
                  FERN_FRONDS[0][1], top + d * 0.08, d, length * 0.8, length * 0.26, 0.9, 0.3, 7)
    return b.mesh(name)


def banana(seed, name, height=2.6, leaves=9):
    rnd = random.Random(seed)
    b = Builder()
    stem = bark("banana", "palm_bark", tint=(0.62, 0.72, 0.36), val=0.9)
    path = trunk_path(rnd, height, 0.02, 9, 0.05)
    path[0].z = -0.2
    sweep(b, path, [0.12 - 0.05 * max(0, p.z) / height for p in path], stem, 16, 0.9, bump=0.03, rnd=rnd)
    for k in range(leaves):
        a = k * 2.399 + rnd.uniform(-0.3, 0.3)
        f = k / leaves
        el = 1.35 - 1.1 * f
        d = Vector((math.cos(a) * math.cos(el), math.sin(a) * math.cos(el), math.sin(el)))
        i, uv = BANANA[rnd.randrange(len(BANANA))]
        L = rnd.uniform(1.5, 2.3)
        leaf_card(b, leafmat(i, val=0.6, sat=0.95, translucent=0.5), uv, path[-1], d, L, L * 0.34, rnd.uniform(0.7, 1.25), 0.35, 9,
                  rnd.uniform(-0.35, 0.35), stem=0.35, stem_mat=stem)
    return b.mesh(name)


def whorl_protos(kind, seed=1, variants=4, leaves=13, tint=(0.55, 0.72, 0.42), val=0.55, length=0.17, ratio=0.36, spray=0.42):
    """Cheap leafy sprays for big crowns: a twig with real scanned drip-tip leaves around it (about 1 unit = 1 m at scale 1)."""
    out = []
    mat = A.leaf_material(f"Whorl_{kind}", A.maps_of(A.ms_dir("pgfhf2")), tint=tint, val=val, translucent=0.42)
    tw = bark("twig", "bark_brown_02", val=0.6)
    for k in range(variants):
        rnd = random.Random(seed * 100 + k)
        b = Builder()
        pts = [Vector((0.03 * math.sin(i * 1.3 + k), 0.03 * math.cos(i * 1.7), spray * i / 5)) for i in range(6)]
        sweep(b, pts, [0.007, 0.006, 0.005, 0.004, 0.003, 0.002], tw, 4, 0.3)
        for i in range(leaves):
            p = pts[1 + int(4.9 * i / leaves)]
            a = i * 2.399 + rnd.uniform(-0.4, 0.4)
            d = Vector((math.cos(a), math.sin(a), rnd.uniform(0.0, 0.9)))
            L = length * rnd.uniform(0.7, 1.25)
            leaf_card(b, mat, rnd.choice(BANANA[1:3])[1], p, d, L, L * ratio, rnd.uniform(0.6, 1.3), 0.25, 4, rnd.uniform(-0.5, 0.5))
        out.append(proto(b.mesh(f"whorl_{kind}_{k}")))
    return out


def climber(seed, name, radius=0.42, height=7.0, leaves=70, small=False):
    """Philodendron climbing a trunk of the given radius: stems on the bark, big cut leaves facing out and up."""
    rnd = random.Random(seed)
    b = Builder()
    stem = bark("climber", "bark_brown_02", tint=(0.6, 0.66, 0.45), val=0.8)
    for s in range(3):
        a, pts = rnd.uniform(-0.8, 0.8), []
        z = 0.0
        while z < height * rnd.uniform(0.75, 1.0):
            pts.append(Vector((math.cos(a) * (radius + 0.02), math.sin(a) * (radius + 0.02), z)))
            z += 0.25
            a += rnd.uniform(-0.14, 0.14)
        sweep(b, pts, [0.022] * len(pts), stem, 6, 0.4)
        for _ in range(leaves // 3):
            p = pts[int(rnd.random() ** 0.8 * (len(pts) - 1))]
            o = Vector((p.x, p.y, 0)).normalized()
            d = (o * rnd.uniform(0.7, 1.2) + Vector((-o.y, o.x, 0)) * rnd.uniform(-1.1, 1.1) + Vector((0, 0, rnd.uniform(0.1, 0.7)))).normalized()
            i, uv = PHILO[rnd.randrange(3)]
            L = rnd.uniform(0.28, 0.62) * (0.5 if small else 1.0)
            leaf_card(b, leafmat(i, val=0.75, translucent=0.35), uv, p, d, L, L * 0.86, rnd.uniform(0.9, 1.7), 0.18, 6, rnd.uniform(-0.3, 0.3),
                      stem=rnd.uniform(0.15, 0.4) * (0.5 if small else 1.0), stem_mat=stem)
    return b.mesh(name)


def liana(seed, name, length=14.0, loop=False):
    """Woody vine: hangs free, or loops from tree to tree."""
    rnd = random.Random(seed)
    b = Builder()
    mats = bark("liana", "japanese_hackberry_bark", tint=(0.75, 0.66, 0.55), val=0.7, moss=0.25)
    for s in range(rnd.choice((1, 2, 2, 3))):
        r = rnd.uniform(0.018, 0.05)
        pts, n = [], 44
        ph, amp = rnd.uniform(0, 6.28), rnd.uniform(0.03, 0.10)
        for i in range(n):
            f = i / (n - 1)
            tw = f * length * 0.9 + ph
            if loop:
                x = (f - 0.5) * length * 0.8
                z = ((f - 0.5) * 2) ** 2 * length * 0.42
            else:
                x, z = 0.25 * math.sin(f * 3 + ph) * f, f * length
            pts.append(Vector((x + math.cos(tw) * amp, math.sin(tw) * amp + 0.15 * math.sin(f * 5 + ph), z)))
        sweep(b, pts, [r * (1 + 0.15 * math.sin(i * 1.7)) for i in range(n)], mats, 9, 0.35, bump=0.10, rnd=rnd)
        for _ in range(int(length * (0.8 if s else 0.2))):
            p = pts[rnd.randrange(4, n - 1)]
            a = rnd.uniform(0, 6.28)
            leaf_card(b, leafmat("sl4mwnn", val=0.8), (0.13, 0.36, 0.86, 0.78, "u"), p, (math.cos(a), math.sin(a), 0.1), 0.45, 0.24, 1.2, 0.1, 5)
    return b.mesh(name)


def mangrove(seed, name, height=6.0, crown_r=3.2, twigs=None, stilts=15):
    """Red mangrove: trunk held up by arching prop roots that fork before the mud."""
    rnd = random.Random(seed)
    b = Builder()
    bk = bark("mangrove", "bark_willow", tint=(0.72, 0.60, 0.52), val=0.75)
    z0 = height * rnd.uniform(0.20, 0.28)
    path = [p + Vector((0, 0, z0)) for p in trunk_path(rnd, height * 0.30, 0.10, 9, 0.12)]
    r0 = 0.13 + 0.012 * height
    centre = path[-1] + Vector((0, 0, height * 0.12))
    pts = crown_points(rnd, centre, crown_r, height * 0.42, 700, 30, 0.1, 0.35)
    nodes, parent = colonise(rnd, path, pts, 0.32, crown_r * 1.3, 0.55, tropism=0.08)
    tips, rad, _ = limb_meshes(b, nodes, parent, 0.010, r0 * 0.75, len(path), bk, rnd=rnd)
    sweep(b, path, [r0 * (1 - 0.25 * i / len(path)) for i in range(len(path))], bk, 18, 0.8, bump=0.06, rnd=rnd)

    def root(p, a, reach, r, depth=0):
        pts2, rad2, n = [], [], 12
        h = p.z
        for i in range(n + 1):
            f = i / n
            x = reach * (1 - (1 - f) ** 1.6)
            z = h * (1 - f ** 2.1) + 0.18 * h * math.sin(f * math.pi) - 0.35 * f ** 6
            w = 0.05 * math.sin(f * 5 + a * 3)
            pts2.append(Vector((p.x + math.cos(a) * x - math.sin(a) * w, p.y + math.sin(a) * x + math.cos(a) * w, z)))
            rad2.append(r * (1 - 0.35 * f))
        sweep(b, pts2, rad2, bk, 9, 0.6, bump=0.07, rnd=rnd)
        if depth < 2 and rnd.random() < 0.75:
            k = rnd.randrange(4, 8)
            root(pts2[k], a + rnd.choice((-1, 1)) * rnd.uniform(0.35, 0.9), reach * rnd.uniform(0.35, 0.6), r * 0.68, depth + 1)

    for k in range(stilts):
        a = 2 * math.pi * k / stilts + rnd.uniform(-0.25, 0.25)
        root(path[min(len(path) - 1, int(rnd.random() ** 1.5 * 5))] , a, rnd.uniform(0.7, 2.0), rnd.uniform(0.028, 0.055))
    add_leaves(b, rnd, nodes, parent, rad, 0.026, centre - Vector((0, 0, height * 0.2)), twigs, 1.25, 2200, 0.22, 0.7)
    me = b.mesh(name)
    print("TREE", name, len(me.polygons), flush=True)
    return me


def pneumatophores(seed, name, count=26, spread=0.9):
    rnd = random.Random(seed)
    b = Builder()
    bk = bark("mangrove", "bark_willow", tint=(0.72, 0.60, 0.52), val=0.75)
    for _ in range(count):
        a, d, h = rnd.uniform(0, 6.28), spread * math.sqrt(rnd.random()), rnd.uniform(0.10, 0.32)
        x, y, lx, ly = math.cos(a) * d, math.sin(a) * d, rnd.uniform(-0.04, 0.04), rnd.uniform(-0.04, 0.04)
        sweep(b, [Vector((x + lx * f, y + ly * f, -0.08 + (h + 0.08) * f)) for f in (0, 0.4, 0.8, 0.95, 1)],
              [0.012, 0.011, 0.009, 0.006, 0.001], bk, 6, 0.3)
    return b.mesh(name)


def bamboo_clump(seed, name, culms=16, height=11.0, spread=0.9):
    """Clumping tropical bamboo: jointed green culms that arch over, leaf sprays in the top half."""
    rnd = random.Random(seed)
    b = Builder()
    if "bamboo_culm" not in A._mats:
        m = bpy.data.materials.new("bamboo_culm")
        n = A.Nodes(m)
        geo = n.new("ShaderNodeNewGeometry")
        c = n.mix(n.noise(1.1, 5, geo.outputs["Position"]), (0.075, 0.12, 0.022), (0.25, 0.24, 0.055))
        c = n.mix(n.ramp(n.noise(9, 6, geo.outputs["Position"]), 0.55, 0.72), c, (0.20, 0.19, 0.13))
        uv = n.new("ShaderNodeUVMap")
        sep = n.new("ShaderNodeSeparateXYZ")
        n.link(uv.outputs[0], sep.inputs[0])
        fr = n.math("FRACT", sep.outputs[1])
        ring = n.math("GREATER_THAN", fr, 0.955)
        c = n.mix(ring, c, (0.30, 0.27, 0.17))
        c = n.mix(n.math("LESS_THAN", fr, 0.045), c, (0.04, 0.045, 0.015))
        p = n.new("ShaderNodeBsdfPrincipled")
        n.link(c, p.inputs["Base Color"])
        p.inputs["Roughness"].default_value = 0.38
        n.link(p.outputs[0], n.out.inputs[0])
        A._mats["bamboo_culm"] = m
    culm = A._mats["bamboo_culm"]
    lm = leafmat("tfxmioh", val=0.75, translucent=0.5)
    for c in range(culms):
        a, d = rnd.uniform(0, 6.28), spread * math.sqrt(rnd.random())
        x, y = math.cos(a) * d, math.sin(a) * d
        h, r = height * rnd.uniform(0.6, 1.1), rnd.uniform(0.028, 0.055)
        out = Vector((x, y, 0)).normalized() if d > 0.05 else Vector((1, 0, 0))
        node, z, pts, rr, joints = 0.32, 0.0, [], [], []
        bend = rnd.uniform(0.10, 0.34)
        n_nodes = int(h / node)
        for i in range(n_nodes + 1):
            f = i / n_nodes
            p = Vector((x, y, -0.1)) + out * (0.03 * h * f + bend * h * f ** 3) + Vector((0, 0, h * (f - 0.22 * bend * 2 * f ** 4)))
            rad = r * (1 - 0.72 * f ** 1.5)
            if i:  # raised ring at every joint
                pts += [p - (p - joints[-1]).normalized() * 0.014, p, p + (p - joints[-1]).normalized() * 0.012]
                rr += [rad, rad * 1.13, rad]
            else:
                pts.append(p)
                rr.append(rad)
            joints.append(p)
        start = b.n
        pv = [Vector(q) for q in pts]
        sweep(b, pv, rr, culm, 9, node)
        for i in range(int(n_nodes * 0.38), n_nodes + 1):
            for _ in range(rnd.choice((1, 2, 2, 3))):
                aa = rnd.uniform(0, 6.28)
                dd = Vector((math.cos(aa), math.sin(aa), rnd.uniform(-0.1, 0.5)))
                u = rnd.choice((0.02, 0.18, 0.62, 0.70))
                L = rnd.uniform(0.7, 1.3)
                leaf_card(b, lm, (u, 0.76, u + 0.26, 0.32, "v"), joints[i], dd, L, L * 0.62, 1.1, 0.2, 5, rnd.uniform(-0.9, 0.9))
    me = b.mesh(name)
    print("TREE", name, len(me.polygons), flush=True)
    return me


def palm(seed, name, height=9.0, crown=None, lean=0.18):
    """Coconut-type palm: curved ringed trunk with a real scanned frond crown."""
    rnd = random.Random(seed)
    b = Builder()
    bk = bark("palm", "palm_tree_bark", val=0.9)
    a = rnd.uniform(0, 6.28)
    pts, rr = [], []
    for i in range(26):
        f = i / 25
        off = lean * height * (f ** 0.6 * 0.4 + 0.6 * f ** 2) 
        pts.append(Vector((math.cos(a) * off, math.sin(a) * off, -0.3 + (height + 0.3) * f)))
        rr.append(0.13 * (1 + 0.9 * math.exp(-f * 14)) * (1 - 0.25 * f))
    sweep(b, pts, rr, bk, 20, 0.9, bump=0.025, rnd=rnd)
    b.stamp(crown, [np.array(frame_matrix(pts[-1] - Vector((0, 0, 0.1)), pts[-1] - pts[-3], rnd.uniform(0, 6.28), rnd.uniform(1.25, 1.6)))])
    return b.mesh(name)
