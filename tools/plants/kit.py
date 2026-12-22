"""Mesh kit for the plant library: plain numpy, no Blender needed to build.

Units are metres, Z up, the plant's foot at the origin. Everything a plant is made of is one of three things:
  leaf()  a real scanned leaf, frond or twig (atlas.py pieces) bent into 3D on a grid cut close to its outline
  tube()  a trunk, branch, stem or root swept along a path, with bark or with a scanned stem piece wrapped round it
  stamp() many copies of a prepared Builder (twigs on a crown)
Every call takes its detail from builder.lod, so the same recipe and seed gives the same plant at each distance.
Trunk growing by space colonisation and the buttress sweep began in the forest generator's tools/procgen/render/treegen.py.
"""
import json
import math
import random
import struct

import numpy as np

UP = np.array([0.0, 0.0, 1.0])


class Lod:
    """rows/segs: share of the full grid; cols: points across a leaf; keep: share of leaves kept (the rest grow to fill in)."""

    def __init__(self, n):
        self.n = n
        self.rows, self.cols, self.segs, self.keep = [(1.0, 5, 1.0, 1.0), (0.55, 3, 0.6, 0.72), (0.32, 2, 0.4, 0.38), (0.15, 2, 0.3, 0.13)][n]
        self.grow = self.keep ** -0.42


class Atlas:
    """The scanned pieces atlas.py measured."""

    def __init__(self, folder):
        self.db = json.load(open(f"{folder}/pieces.json"))

    def piece(self, atlas, k):
        return self.db[atlas]["pieces"][k]


ATLAS = None  # set by build.py


def v3(*a):
    return np.array(a, dtype=np.float64)


def unit(v):
    n = np.linalg.norm(v)
    return v / n if n > 1e-9 else UP.copy()


def spin(v, axis, a):
    """Rodrigues rotation of v about a unit axis."""
    return v * math.cos(a) + np.cross(axis, v) * math.sin(a) + axis * np.dot(axis, v) * (1 - math.cos(a))


def polar(a, el):
    return v3(math.cos(a) * math.cos(el), math.sin(a) * math.cos(el), math.sin(el))


class Builder:
    def __init__(self, lod=0):
        self.lod = Lod(lod)
        self.v, self.n, self.uv, self.f, self.m, self.mats, self.count = [], [], [], [], [], [], 0
        self.thin = random.Random(77)

    def slot(self, mat):
        if mat not in self.mats:
            self.mats.append(mat)
        return self.mats.index(mat)

    def kept(self):
        """Whether this leaf survives at this distance."""
        return self.thin.random() < self.lod.keep

    def add(self, v, uv, tri, mat, n=None):
        v = np.asarray(v, np.float64).reshape(-1, 3)
        tri = np.asarray(tri, np.int64).reshape(-1, 3)
        if n is None:
            fn = np.cross(v[tri[:, 1]] - v[tri[:, 0]], v[tri[:, 2]] - v[tri[:, 0]])
            n = np.zeros_like(v)
            for k in range(3):
                np.add.at(n, tri[:, k], fn)
            n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        self.v.append(v)
        self.n.append(n)
        self.uv.append(np.asarray(uv, np.float64).reshape(-1, 2))
        self.f.append(tri + self.count)
        self.m.append(np.full(len(tri), self.slot(mat)))
        self.count += len(v)

    def grid(self, pts, uv, mat):
        pts = np.asarray(pts, np.float64)
        r, c = pts.shape[:2]
        i = np.arange(r * c).reshape(r, c)
        a, b, d, e = i[:-1, :-1], i[:-1, 1:], i[1:, :-1], i[1:, 1:]
        tri = np.concatenate([np.stack([a, b, e], -1).reshape(-1, 3), np.stack([a, e, d], -1).reshape(-1, 3)])
        self.add(pts, uv, tri, mat)

    # ---- pieces

    def leaf(self, atlas, k, pos, direction, length, droop=0.5, fold=0.2, roll=0.0, rows=8, curl=0.0, petiole=0.0,
             pet_r=0.006, pet_piece=None, tint="", wave=0.0, width=1.0, sag=0.0, always=False, facing=None):
        """
        One scanned piece. length: from its stalk to its tip. droop: radians it bends down over its length. fold: how far the
        halves lift like a book. roll: turned about its midrib. petiole: length of the stalk that carries it from pos.
        facing: which way the upper side looks (default: up). Returns where the blade begins.
        """
        if not always and not self.kept():
            return None
        L = self.lod
        length = length * (1 if always else L.grow)
        d = unit(np.asarray(direction, float))
        p = np.asarray(pos, float).copy()
        mat = "leaf:" + atlas + (":" + tint if tint else "")
        q = ATLAS.piece(atlas, k)
        if petiole > 0:
            n = 5 if L.n == 0 else 3
            path = [p.copy()]
            for _ in range(n):
                p = p + d * petiole / n
                path.append(p.copy())
                d = unit(d - UP * sag / n)
            if L.n < 2 or pet_r > 0.012:
                self.tube(path, np.linspace(pet_r * 1.35, pet_r * 0.8, n + 1), pet_piece or mat + "#stalk", 6, piece=pet_piece or (atlas, k))
        ref = UP if facing is None else np.asarray(facing, float)
        side = np.cross(d, ref)
        side = unit(side) if np.linalg.norm(side) > 0.05 else unit(np.cross(d, v3(1, 0.3, 0)))
        side = spin(side, d, roll)
        r = max(2, int(round(rows * L.rows))) + 1
        cols = L.cols
        lo, hi = np.array(q["lo"]), np.array(q["hi"])
        joint = q.get("joint", 0.0)
        scale = length / (q["len"] * (1 - joint))
        n = len(lo)
        ts = np.linspace(0, 1, r)
        pts, uvs = [], []
        blade = q["len"] * scale
        step = blade / (r - 1)
        # Walk from the stalk outwards both ways, so lobes behind the stalk hang down naturally.
        rows_at = np.empty((r, 3))
        dirs = np.empty((r, 3))
        for sign in (1, -1):
            pp, dd = p.copy(), d.copy()
            t0 = joint
            idx = [i for i in (range(r) if sign > 0 else range(r - 1, -1, -1)) if (ts[i] >= joint if sign > 0 else ts[i] < joint)]
            for i in idx:
                go = abs(ts[i] - t0) * blade
                bend = droop * abs(ts[i] - t0)
                ax = unit(np.cross(dd, -UP)) if abs(dd[2]) < 0.985 else side
                if np.dot(np.cross(ax, dd), -UP) < 0:
                    ax = -ax
                dd = unit(spin(dd, ax, bend)) if sign > 0 else unit(dd + UP * droop * 0.7 * abs(ts[i] - t0))
                pp = pp + dd * go * sign
                rows_at[i], dirs[i] = pp, dd
                t0 = ts[i]
        base, axis, sid = np.array(q["base"]), np.array(q["axis"]), np.array(q["side"])
        for i in range(r):
            t = ts[i]
            # The outline between two rows is as wide as the widest sample in between, so nothing is cut off.
            c0, c1 = max(0, int((t - 0.5 / (r - 1)) * n)), min(n, int(math.ceil((t + 0.5 / (r - 1)) * n)))
            a, b = min(0.0, lo[c0:c1].min()), max(0.0, hi[c0:c1].max())
            s2 = unit(side - dirs[i] * np.dot(side, dirs[i]))
            nrm = unit(np.cross(s2, dirs[i]))
            if np.dot(nrm, ref) < 0 and roll == 0:
                nrm = -nrm
            es = {5: [a, a * 0.5, 0, b * 0.5, b], 3: [a, 0, b], 2: [a, b]}[cols]
            half = max(-a, b) * scale
            row, uvr = [], []
            for e in es:
                w = e * scale * width
                f = abs(w) / max(half, 1e-6)
                lift = fold * abs(w) * (1 - curl * f) + wave * half * math.sin(t * 17 + (3 if e > 0 else 0)) * f
                row.append(rows_at[i] + s2 * w * math.sqrt(max(0.05, 1 - min(0.9, fold * fold * 0.8))) + nrm * lift)
                uvr.append(base + axis * q["len"] * t + sid * e)
            pts.append(row)
            uvs.append(uvr)
        pts = np.array(pts)
        # Triangles face the leaf's upper side.
        if np.dot(np.cross(pts[1, 0] - pts[0, 0], pts[0, -1] - pts[0, 0]), ref) > 0:
            pts, uvs = pts[:, ::-1], np.array(uvs)[:, ::-1]
        self.grid(pts, uvs, mat)
        return p

    def tube(self, path, radii, mat, segs=8, uv_m=1.0, piece=None, lobes=None, bump=0.0, rnd=None, cap=False, twist=0.0):
        """
        A swept tube. With piece=(atlas, k) the scanned stem is wrapped round it (up one side, down the other), and the
        tube shares the leaves' material. lobes=[(angle, reach, height, width)]: plank buttresses round a trunk's foot.
        """
        path = np.asarray(path, float)
        radii = np.broadcast_to(np.asarray(radii, float), (len(path),))
        L = self.lod
        segs = max(3, int(round(segs * L.segs)))
        if L.n and len(path) > 6 and not lobes:
            keep = sorted(set(np.linspace(0, len(path) - 1, max(3, int(round(len(path) * ((1, 0.6, 0.35, 0.2)[L.n]))))).astype(int)))
            path, radii = path[keep], radii[keep]
        n = len(path)
        ang = np.linspace(0, 2 * math.pi, segs + 1)
        tan = np.gradient(path, axis=0)
        t = unit(tan[0])
        s = unit(np.cross(t, v3(0.3, 1, 0.1)))
        ph = [rnd.uniform(0, 6.28) for _ in range(5)] if rnd else [0] * 5
        dist, rows, uvs = 0.0, [], []
        ref = max(radii[len(radii) // 2], 1e-4)
        around = max(1, round(2 * math.pi * ref / uv_m))
        if lobes:
            around = max(2, around)
        for i in range(n):
            t = unit(tan[i])
            s = unit(s - t * np.dot(s, t))
            u = np.cross(t, s)
            if i:
                dist += np.linalg.norm(path[i] - path[i - 1])
            r = np.full(segs + 1, radii[i])
            a = ang + twist * dist
            if bump:
                r = r * (1 + bump * (0.6 * np.sin(2 * ang + ph[0] + dist * 0.35 / ref * 0.3) + 0.45 * np.sin(3 * ang + ph[1] - dist * 0.5)
                                     + 0.3 * np.sin(5 * ang + ph[2] + dist * 0.9) + 0.2 * np.sin(8 * ang + ph[3] + dist * 1.7)))
            if lobes:
                z = max(path[i][2], 0)
                for la, reach, height, width in lobes:
                    if z < height * 1.5:
                        dd = (ang - la - 0.1 * math.sin(z * 1.3 + la) + math.pi) % (2 * math.pi) - math.pi
                        r = r + reach * max(0.0, 1 - z / (height * 1.5)) ** 2.4 * np.exp(-(dd / (width * (1 + 1.4 * z / height))) ** 2)
                r[-1] = r[0]
            rows.append(path[i] + np.outer(np.cos(a) * r, s) + np.outer(np.sin(a) * r, u))
            if piece:
                q = ATLAS.piece(*piece)
                f = 0.06 + 0.88 * min(1.0, i / (n - 1))
                k = min(len(q["lo"]) - 1, int(f * len(q["lo"])))
                w = (1 - np.abs(np.linspace(-1, 1, segs + 1))) * 0.5 + 0.25
                if mat.endswith("#stalk"):  # only the leaf's own midrib to hand: use its strip near the stalk
                    f, w = q.get("joint", 0) + 0.10 + 0.25 * i / (n - 1), None
                    e = np.linspace(-0.004, 0.004, segs + 1)
                else:
                    e = q["lo"][k] + (q["hi"][k] - q["lo"][k]) * w
                b, ax, sd = np.array(q["base"]), np.array(q["axis"]), np.array(q["side"])
                uvs.append(b + ax * q["len"] * f + np.outer(e, sd))
            else:
                uvs.append(np.stack([np.linspace(0, around, segs + 1), np.full(segs + 1, dist / uv_m)], -1))
        if piece and isinstance(mat, tuple):
            mat = "leaf:" + mat[0]
        self.grid(np.array(rows), np.array(uvs), mat.replace("#stalk", ""))
        if cap:
            for end, o in ((0, 1), (n - 1, -1)):
                c = path[end]
                ring = np.array(rows[end])
                vv = np.concatenate([[c], ring])
                tri = [(0, k + 1, k + 2)[::o] for k in range(segs)]
                uu = np.concatenate([[[0.5, 0.5]], np.stack([0.5 + 0.5 * np.cos(ang), 0.5 + 0.5 * np.sin(ang)], -1)])
                self.add(vv, uu * min(1.0, radii[end] * 2 / uv_m + 0.2), tri, cap if isinstance(cap, str) else mat)

    def stamp(self, proto, mats4, puff=None):
        """Copies of another Builder. puff=(centre, share): normals lean away from the crown's middle, so a crown shades as a mass."""
        M = np.asarray(mats4, float)
        if not len(M) or not proto.count:
            return
        pv, pn, puv = np.concatenate(proto.v), np.concatenate(proto.n), np.concatenate(proto.uv)
        pf, pm = np.concatenate(proto.f), np.concatenate(proto.m)
        k, nv = len(M), len(pv)
        v = np.einsum("kij,nj->kni", M[:, :3, :3], pv) + M[:, None, :3, 3]
        n = np.einsum("kij,nj->kni", M[:, :3, :3], pn)
        n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
        if puff is not None:
            out = v - np.asarray(puff[0], float)
            out /= np.maximum(np.linalg.norm(out, axis=2, keepdims=True), 1e-9)
            flip = np.sign(np.sum(n * out, axis=2, keepdims=True))
            n = n * np.where(flip == 0, 1, flip) * (1 - puff[1]) + out * puff[1]
            n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
        off = (np.arange(k) * nv + self.count)[:, None, None]
        self.v.append(v.reshape(-1, 3))
        self.n.append(n.reshape(-1, 3))
        self.uv.append(np.tile(puv, (k, 1)))
        self.f.append((pf[None] + off).reshape(-1, 3))
        remap = np.array([self.slot(m) for m in proto.mats])
        self.m.append(np.tile(remap[pm], k))
        self.count += nv * k

    # ---- out

    def arrays(self):
        return (np.concatenate(self.v), np.concatenate(self.n), np.concatenate(self.uv), np.concatenate(self.f), np.concatenate(self.m))

    def tris(self):
        return sum(len(f) for f in self.f)

    def scaled(self, s):
        self.v = [v * s for v in self.v]
        return self

    def glb(self, path):
        """glTF binary: one primitive per material, materials by name only (the game's PlantArt commandlet makes them)."""
        v, n, uv, f, m = self.arrays()
        out, views, acc, prims = bytearray(), [], [], []

        def push(a, target, kind, comp, lohi=False):
            while len(out) % 4:
                out.append(0)
            views.append({"buffer": 0, "byteOffset": len(out), "byteLength": a.nbytes, "target": target})
            out.extend(a.tobytes())
            d = {"bufferView": len(views) - 1, "componentType": comp, "count": len(a) if a.ndim > 1 else a.size, "type": kind}
            if lohi:
                d["min"], d["max"] = a.min(0).tolist(), a.max(0).tolist()
            acc.append(d)
            return len(acc) - 1

        for k in range(len(self.mats)):
            t = f[m == k]
            if not len(t):
                continue
            used, inv = np.unique(t, return_inverse=True)
            yup = lambda a: np.stack([a[:, 0], a[:, 2], -a[:, 1]], -1).astype(np.float32)
            at = {"POSITION": push(yup(v[used]), 34962, "VEC3", 5126, True), "NORMAL": push(yup(n[used]), 34962, "VEC3", 5126),
                  "TEXCOORD_0": push(np.stack([uv[used, 0], 1 - uv[used, 1]], -1).astype(np.float32), 34962, "VEC2", 5126)}
            prims.append({"attributes": at, "indices": push(inv.astype(np.uint32).reshape(-1), 34963, "SCALAR", 5125), "material": k})
        safe = [mat_name(x) for x in self.mats]
        js = {"asset": {"version": "2.0", "generator": "Rim3D tools/plants"}, "scene": 0, "scenes": [{"nodes": [0]}],
              "nodes": [{"mesh": 0, "name": "plant"}], "meshes": [{"primitives": prims, "name": "plant"}],
              "materials": [{"name": s, "doubleSided": True, "alphaMode": "MASK" if x.startswith("leaf") else "OPAQUE"} for s, x in zip(safe, self.mats)],
              "buffers": [{"byteLength": len(out)}], "bufferViews": views, "accessors": acc}
        j = json.dumps(js, separators=(",", ":")).encode()
        j += b" " * (-len(j) % 4)
        out += b"\0" * (-len(out) % 4)
        with open(path, "wb") as fp:
            fp.write(struct.pack("<III", 0x46546C67, 2, 28 + len(j) + len(out)) + struct.pack("<II", len(j), 0x4E4F534A) + j
                     + struct.pack("<II", len(out), 0x004E4942) + bytes(out))


def mat_name(m):
    """leaf:qfahg2:dying -> leaf_qfahg2_dying"""
    return m.replace(":", "_")


def matrix(pos, up, turn, scale, squash=1.0):
    """4x4 whose Z runs along up."""
    z = unit(np.asarray(up, float))
    x = np.cross(z, v3(0.31, 0.95, 0.05))
    x = unit(x) if np.linalg.norm(x) > 1e-3 else v3(1, 0, 0)
    x = spin(x, z, turn)
    y = np.cross(z, x)
    M = np.eye(4)
    M[:3, 0], M[:3, 1], M[:3, 2], M[:3, 3] = x * scale, y * scale, z * scale * squash, pos
    return M


def trunk_path(rnd, height, wobble, n=16, lean=0.0, z0=-0.35):
    a = rnd.uniform(0, 6.28)
    pts, x, y, dx, dy = [], 0.0, 0.0, 0.0, 0.0
    for i in range(n):
        f = i / (n - 1)
        dx, dy = (dx + rnd.uniform(-1, 1) * wobble) * 0.8, (dy + rnd.uniform(-1, 1) * wobble) * 0.8
        x += dx + math.cos(a) * lean * height / n
        y += dy + math.sin(a) * lean * height / n
        k = min(1, f * 5)
        pts.append(v3(x * k, y * k, z0 + (height - z0) * f))
    return np.array(pts)


def resample(path, zs):
    path = np.asarray(path)
    return np.stack([np.interp(zs, path[:, 2], path[:, k]) for k in range(3)], -1)


def crown_points(rnd, centre, rx, rz, count, pads, flat=0.35, shell=0.5):
    """Attraction points in clumps on a dome, so a crown reads as billowing pads with gaps between."""
    out = []
    for _ in range(pads):
        a, u = rnd.uniform(0, 2 * math.pi), rnd.random() ** 0.6
        el = math.acos(1 - u * (1 - math.cos(math.radians(105 - 45 * flat))))
        r = rnd.uniform(shell, 1.0)
        c = centre + v3(math.sin(el) * math.cos(a) * rx * r, math.sin(el) * math.sin(a) * rx * r, math.cos(el) * rz * r)
        s = rx * rnd.uniform(0.16, 0.30)
        for _ in range(max(1, count // pads)):
            d = v3(rnd.gauss(0, 1), rnd.gauss(0, 1), rnd.gauss(0, 1) * 0.45)
            out.append(c + unit(d) * s * rnd.uniform(0.2, 1) ** 0.5)
    return np.array(out)


def colonise(rnd, start, points, step, reach, kill, max_iter=200, tropism=0.05):
    """Space colonisation: branches grow toward free light. Returns nodes and each one's parent."""
    from scipy.spatial import cKDTree
    nodes, parent = [np.array(p) for p in start], [i - 1 for i in range(len(start))]
    pts = np.asarray(points)
    for _ in range(max_iter):
        if not len(pts):
            break
        d, i = cKDTree(np.array(nodes)).query(pts)
        pts, d, i = pts[d >= kill], d[d >= kill], i[d >= kill]
        pull = {}
        for p, dd, ii in zip(pts, d, i):
            if dd < reach:
                pull.setdefault(int(ii), []).append((p - nodes[ii]) / dd)
        if not pull:
            break
        grew = False
        for ii in sorted(pull):
            prev = unit(nodes[ii] - nodes[parent[ii]]) if parent[ii] >= 0 else UP
            q = unit(np.mean(pull[ii], 0) + prev * 0.45 + UP * tropism + v3(*(rnd.uniform(-1, 1) for _ in range(3))) * 0.18)
            q = nodes[ii] + q * step
            if min((np.linalg.norm(q - nodes[c]) for c in range(max(0, len(nodes) - 40), len(nodes))), default=9) < step * 0.35:
                continue
            nodes.append(q)
            parent.append(ii)
            grew = True
        if not grew:
            break
    return np.array(nodes), parent


def limbs(b, nodes, parent, r_tip, r_base, trunk_n, mat, rnd, segs=12, power=2.4, bump=0.03, least=(0.012, 0.03, 0.09, 0.16), uv_m=1.1):
    """Branch thickness by the pipe model, then one tube per unbranched run. Returns the tips."""
    n = len(nodes)
    kids = [[] for _ in range(n)]
    for i, p in enumerate(parent):
        if p >= 0:
            kids[p].append(i)
    load = np.zeros(n)
    for i in range(n - 1, -1, -1):
        load[i] = (sum(load[k] for k in kids[i]) if kids[i] else 0) + r_tip ** power * (1 if not kids[i] else 0.02)
    rad = load ** (1 / power)
    top = rad[trunk_n - 1]
    rad = r_tip + (rad - r_tip) * max(0.05, (r_base - r_tip) / max(top - r_tip, 1e-6))
    done = set()
    for root in sorted(range(trunk_n - 1, n), key=lambda i: -rad[i]):
        for k in kids[root]:
            if k in done:
                continue
            run, cur = [root, k], k
            done.add(k)
            while kids[cur]:
                c = max(kids[cur], key=lambda c: rad[c])
                if c in done:
                    break
                run.append(c)
                done.add(c)
                cur = c
            rr = rad[run].copy()
            rr[0] = min(rr[0], rr[1] * 1.2)
            if rr[0] > least[b.lod.n]:
                b.tube(nodes[run], rr, mat, min(segs, int(5 + rr[0] * 26)), uv_m, bump=bump, rnd=random.Random(k))
    return [i for i in range(n) if not kids[i]], rad, kids


def twigs(b, rnd, nodes, parent, tips, centre, protos, size, per_tip, spread, up=0.55, puff=0.55, back=4):
    """Twig sprays at the branch tips and a little way back along them, facing the light."""
    centre = np.asarray(centre, float)
    groups = [[] for _ in protos]
    for t in tips:
        chain, cur = [t], t
        for _ in range(back - 1):
            if parent[cur] < 0:
                break
            cur = parent[cur]
            chain.append(cur)
        for _ in range(per_tip):
            r = [rnd.random() for _ in range(12)]
            i = chain[min(len(chain) - 1, int(r[0] ** 1.6 * len(chain)))]
            out = unit(nodes[i] - centre)
            d = out * (0.3 + 0.7 * r[1]) + UP * up + (v3(r[2], r[3], r[4]) - 0.5) * 1.5
            q = nodes[i] + (v3(r[5], r[6], r[7]) - 0.5) * 2 * spread
            if b.kept():
                groups[int(r[8] * len(protos))].append(matrix(q, d, r[9] * 6.28, size * (0.7 + 0.55 * r[10]) * b.lod.grow))
    for pr, ms in zip(protos, groups):
        b.stamp(pr, ms, (centre, puff))


# How far a leaf has dried out: share of the way there, and the colour its brightness is painted with.
TINTS = {
    "yellow": (0.45, (2.3, 1.9, 0.45)),
    "dying": (0.62, (2.1, 1.45, 0.5)),
    "dead": (0.9, (1.35, 0.92, 0.55)),
    "young": (0.25, (1.7, 2.3, 0.7)),
    "red": (0.7, (2.6, 0.55, 0.42)),
    "orange": (0.75, (3.4, 1.35, 0.25)),
    "lichen": (0.8, (1.5, 1.75, 1.15)),
    "pink": (0.3, (2.6, 0.9, 1.2)),
}
