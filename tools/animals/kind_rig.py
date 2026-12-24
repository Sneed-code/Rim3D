"""Skeletons and movements for kind.py, arrays only: the shared four-legged skeleton (the pets' 35 bones), a bird's and a lizard's;
movements carried over from another animal's file, or walked by rule with planted feet; weights by heat; reading and writing GLB.

Every bone of ours lies unturned in the standing pose, so a pose is a turn of the world for each bone and the body's place."""
import json
import struct

import numpy as np

from kind_kit import unit

V3 = np.array

# ---- Skeletons -----------------------------------------------------------------------------------------------------------


def _sided(rows):
    out = []
    for name, up in rows:
        if "*" not in name:
            out.append((name, up))
    for s in (".L", ".R"):
        for name, up in rows:
            if "*" in name:
                out.append((name.replace("*", s), up.replace("*", s)))
    return out


QUAD = _sided([("root", ""), ("cog", "root"), ("pelvis", "cog"), ("spine01", "cog"), ("spine02", "spine01"), ("spine03", "spine02"),
               ("neck01", "spine03"), ("neck02", "neck01"), ("head", "neck02"), ("jaw", "head"), ("tail01", "pelvis"), ("tail02", "tail01"),
               ("tail03", "tail02"), ("tail04", "tail03"), ("tail05", "tail04"), ("ear*", "head"), ("scapula*", "spine03"),
               ("upperarm*", "scapula*"), ("forearm*", "upperarm*"), ("hand*", "forearm*"), ("frontpaw*", "hand*"), ("thigh*", "pelvis"),
               ("shin*", "thigh*"), ("foot*", "shin*"), ("hindpaw*", "foot*")])
BIRD = _sided([("root", ""), ("cog", "root"), ("spine", "cog"), ("neck01", "spine"), ("neck02", "neck01"), ("neck03", "neck02"),
               ("neck04", "neck03"), ("head", "neck04"), ("jaw", "head"), ("tail", "cog"), ("wing*", "spine"), ("thigh*", "cog"),
               ("shin*", "thigh*"), ("foot*", "shin*"), ("paw*", "foot*"), ("toeA*", "paw*"), ("toeAtip*", "toeA*"), ("toeB*", "paw*"),
               ("toeC*", "paw*")])
LIZARD = _sided([("root", ""), ("cog", "root"), ("pelvis", "cog"), ("spine01", "cog"), ("spine02", "spine01"), ("spine03", "spine02"),
                 ("neck", "spine03"), ("head", "neck"), ("jaw", "head"), ("tail01", "pelvis"), ("tail02", "tail01"), ("tail03", "tail02"),
                 ("tail04", "tail03"), ("tail05", "tail04"), ("tail06", "tail05"), ("tail07", "tail06"), ("upperarm*", "spine03"),
                 ("forearm*", "upperarm*"), ("hand*", "forearm*"), ("thigh*", "pelvis"), ("shin*", "thigh*"), ("foot*", "shin*")])


class Skel:
    def __init__(self, rows, joints):
        """`joints`: a place for each bone; a `.L` alone serves both sides."""
        self.names = [r[0] for r in rows]
        self.at = {n: i for i, n in enumerate(self.names)}
        self.up = np.array([self.at.get(r[1], -1) for r in rows])
        J = []
        for n in self.names:
            if n in joints:
                J.append(joints[n])
            elif n.endswith(".R") and n[:-2] + ".L" in joints:
                p = joints[n[:-2] + ".L"]
                J.append((-p[0], p[1], p[2]))
            elif n == "root":
                J.append((0, 0, 0))
            else:
                raise SystemExit("no place for bone " + n)
        self.J = np.array(J, float)

    def __len__(self):
        return len(self.names)

    def kids(self, i):
        return [k for k in range(len(self)) if self.up[k] == i]


def turn(axis, degrees):
    a = unit(axis)
    t = np.radians(np.asarray(degrees, float))
    c, s = np.cos(t), np.sin(t)
    x, y, z = a
    K = V3([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    c, s = c[..., None, None], s[..., None, None]
    return np.eye(3) + s * K + (1 - c) * (K @ K)


def between(a, b):
    """The least turn from direction a to direction b, arrays (n,3)."""
    a, b = unit(a), unit(b)
    v = np.cross(a, b)
    c = np.sum(a * b, -1)
    K = np.zeros(a.shape[:-1] + (3, 3))
    K[..., 0, 1], K[..., 0, 2], K[..., 1, 0] = -v[..., 2], v[..., 1], v[..., 2]
    K[..., 1, 2], K[..., 2, 0], K[..., 2, 1] = -v[..., 0], -v[..., 1], v[..., 0]
    return np.eye(3) + K + K @ K / np.maximum(1 + c, 1e-6)[..., None, None]


class Clip:
    """R: each bone's turn of the world since standing (frames, bones, 3, 3); T: how far the body has moved."""

    def __init__(self, sk, frames, fps=30):
        self.sk, self.fps, self.n = sk, fps, frames
        self.R = np.tile(np.eye(3), (frames, len(sk), 1, 1))
        self.T = np.zeros((frames, 3))
        self.speed = 0.0

    def places(self):
        sk = self.sk
        P = np.zeros((self.n, len(sk), 3))
        for i in range(len(sk)):
            u = sk.up[i]
            if u < 0:
                P[:, i] = sk.J[i]
            else:
                P[:, i] = P[:, u] + np.einsum("fab,b->fa", self.R[:, u], sk.J[i] - sk.J[u])
                if sk.names[i] == "cog":
                    P[:, i] += self.T
        return P

    def tree(self, name):
        sk, todo, out = self.sk, [self.sk.at[name]], []
        while todo:
            i = todo.pop()
            out.append(i)
            todo += sk.kids(i)
        return out

    def add(self, name, M):
        """Turn a bone and all that hangs on it, in the world."""
        for i in self.tree(name):
            self.R[:, i] = M @ self.R[:, i]


def skin(clip, V, W, f, P=None):
    """The skin's places in a frame."""
    P = clip.places() if P is None else P
    out = np.zeros((len(V), 3))
    for j in range(len(clip.sk)):
        w = W[:, j]
        k = np.nonzero(w > 0)[0]
        if len(k):
            out[k] += w[k, None] * ((V[k] - clip.sk.J[j]) @ clip.R[f, j].T + P[f, j])
    return out


def reach(clip, chain, goal, pole=None):
    """Two-bone reach: chain = (upper, lower, end); the end comes to `goal` (frames, 3) and the knee keeps to its side. Bones past the
    end keep their own turn. `pole`: a direction the knee points in, else as it stood."""
    sk = clip.sk
    a, b, c = (sk.at[x] for x in chain)
    P = clip.places()
    A, B, C = P[:, a], P[:, b], P[:, c]
    l1, l2 = np.linalg.norm(sk.J[b] - sk.J[a]), np.linalg.norm(sk.J[c] - sk.J[b])
    d = goal - A
    L = np.linalg.norm(d, axis=1)
    far = np.clip(L, abs(l1 - l2) * 1.02 + 1e-6, (l1 + l2) * 0.9985)
    u = d / np.maximum(L, 1e-9)[:, None]
    k = (B - A) if pole is None else np.tile(V3(pole, float), (clip.n, 1))
    side = k - np.sum(k * u, 1)[:, None] * u
    side = unit(side)
    x = (l1 * l1 - l2 * l2 + far * far) / (2 * far)
    h = np.sqrt(np.maximum(l1 * l1 - x * x, 0))
    nb_ = A + u * x[:, None] + side * h[:, None]
    nc = A + u * far[:, None]
    M1 = between(B - A, nb_ - A)
    M2 = between(C - B, nc - nb_)
    clip.R[:, a] = M1 @ clip.R[:, a]
    clip.R[:, b] = M2 @ clip.R[:, b]
    return np.maximum(L - (l1 + l2) * 0.9985, 0)


# ---- Reading a donor's file ----------------------------------------------------------------------------------------------

_T = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
_N = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Donor:
    """A rigged file's nodes and clips, turned to Z up, facing -Y."""

    def __init__(self, path):
        b = open(path, "rb").read()
        n = struct.unpack("<I", b[12:16])[0]
        self.j = json.loads(b[20:20 + n])
        self.bin = b[28 + n:]
        N = self.j["nodes"]
        self.up = [-1] * len(N)
        for i, x in enumerate(N):
            for c in x.get("children", []):
                self.up[c] = i
        self.names = [x.get("name", str(i)) for i, x in enumerate(N)]
        self.order = []
        todo = [i for i in range(len(N)) if self.up[i] < 0]
        while todo:
            i = todo.pop()
            self.order.append(i)
            todo += N[i].get("children", [])

    def array(self, i):
        a = self.j["accessors"][i]
        v = self.j["bufferViews"][a["bufferView"]]
        t, k = _T[a["componentType"]], _N[a["type"]]
        o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        s = v.get("byteStride", 0)
        if s and s != k * np.dtype(t).itemsize:
            raw = np.frombuffer(self.bin, np.uint8, (a["count"] - 1) * s + k * np.dtype(t).itemsize, o)
            return np.lib.stride_tricks.as_strided(raw, (a["count"], k * np.dtype(t).itemsize), (s, 1)).copy().view(t).reshape(-1, k)
        return np.frombuffer(self.bin, t, a["count"] * k, o).reshape(-1, k)

    def clip(self, name, fps=30):
        """World matrices of all nodes (frames, nodes, 4, 4), in our axes."""
        an = next(a for a in self.j["animations"] if a.get("name", "").split("|")[-1] == name)
        N = self.j["nodes"]
        end = max(self.j["accessors"][s["input"]]["max"][0] for s in an["samplers"])
        n = max(2, int(round(end * fps)) + 1)
        t = np.linspace(0, end, n)
        tr = {}
        for c in an["channels"]:
            s = an["samplers"][c["sampler"]]
            x = self.array(s["input"])[:, 0].astype(float)
            y = self.array(s["output"]).astype(float)
            if s.get("interpolation") == "CUBICSPLINE":
                y = y[1::3]
            p = c["target"]["path"]
            if p == "rotation":
                for k in range(1, len(y)):
                    if y[k] @ y[k - 1] < 0:
                        y[k] *= -1
            v = np.stack([np.interp(t, x, y[:, k]) for k in range(y.shape[1])], 1)
            tr[(c["target"]["node"], p)] = v
        G = np.zeros((n, len(N), 4, 4))
        for i in self.order:
            x = N[i]
            M = np.tile(np.eye(4), (n, 1, 1))
            if "matrix" in x and not any((i, p) in tr for p in ("translation", "rotation", "scale")):
                M[:] = V3(x["matrix"], float).reshape(4, 4).T
            else:
                q = tr.get((i, "rotation"), np.tile(V3(x.get("rotation", [0, 0, 0, 1]), float), (n, 1)))
                T = tr.get((i, "translation"), np.tile(V3(x.get("translation", [0, 0, 0]), float), (n, 1)))
                S = tr.get((i, "scale"), np.tile(V3(x.get("scale", [1, 1, 1]), float), (n, 1)))
                M[:, :3, :3] = quat_to(q) * S[:, None, :]
                M[:, :3, 3] = T
            G[:, i] = M if self.up[i] < 0 else G[:, self.up[i]] @ M
        Y = V3([[1, 0, 0, 0], [0, 0, -1, 0], [0, 1, 0, 0], [0, 0, 0, 1.0]])
        return Y @ G


def quat_to(q):
    q = q / np.linalg.norm(q, axis=-1, keepdims=True)
    x, y, z, w = np.moveaxis(q, -1, 0)
    return np.stack([np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], -1),
                     np.stack([2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], -1),
                     np.stack([2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1)], -2)


def to_quat(R):
    """(...,3,3) to xyzw."""
    m = R.reshape(-1, 3, 3)
    t = np.trace(m, axis1=1, axis2=2)
    q = np.stack([1 + 2 * m[:, 0, 0] - t, 1 + 2 * m[:, 1, 1] - t, 1 + 2 * m[:, 2, 2] - t, 1 + t], 1)
    k = q.argmax(1)
    o = np.empty((len(m), 4))
    a = lambda i, j: m[:, i, j]
    c = [np.stack([1 + 2 * a(0, 0) - t, a(0, 1) + a(1, 0), a(0, 2) + a(2, 0), a(2, 1) - a(1, 2)], 1),
         np.stack([a(0, 1) + a(1, 0), 1 + 2 * a(1, 1) - t, a(1, 2) + a(2, 1), a(0, 2) - a(2, 0)], 1),
         np.stack([a(0, 2) + a(2, 0), a(1, 2) + a(2, 1), 1 + 2 * a(2, 2) - t, a(1, 0) - a(0, 1)], 1),
         np.stack([a(2, 1) - a(1, 2), a(0, 2) - a(2, 0), a(1, 0) - a(0, 1), 1 + t], 1)]
    for i in range(4):
        o[k == i] = c[i][k == i]
    o /= np.linalg.norm(o, axis=1, keepdims=True)
    return o.reshape(R.shape[:-2] + (4,))


def ortho(M):
    u, _, v = np.linalg.svd(M)
    return u @ v


FEET = (("frontpaw", "upperarm", "forearm", "hand"), ("hindpaw", "thigh", "shin", "foot"))


def carried(sk, donor, name, bones, stand, fps=30, first=0, last=None, loop=False, lift=1.0, home=False):
    """Another animal's clip on our skeleton: its bones' turns since standing, our own lengths, and the feet brought to where its
    feet went, in our size. `bones`: ours -> its node. `stand`: (clip, frame) in which it stands as our body does. `lift`: how high
    the feet go, of what the donor's do. `home`: it starts where it stands."""
    G = donor.clip(name, fps)
    S = donor.clip(stand[0], fps)[stand[1]]
    if last is not None or first:
        G = G[first:last]
    ix = {k: donor.names.index(v) for k, v in bones.items()}
    c = Clip(sk, len(G), fps)
    for i, b in enumerate(sk.names):
        if b in ix:
            c.R[:, i] = ortho(G[:, ix[b], :3, :3]) @ ortho(S[ix[b], :3, :3]).T
        elif sk.up[i] >= 0:
            c.R[:, i] = c.R[:, sk.up[i]]
    # The root of the clip may run away: in place, as the game moves the animal itself.
    hip = G[:, ix["pelvis"], :3, 3]
    hip0 = S[ix["pelvis"], :3, 3]
    s = (sk.J[sk.at["thigh.L"]][2]) / S[ix["thigh.L"], 2, 3]
    s_front = (sk.J[sk.at["upperarm.L"]][2]) / S[ix["upperarm.L"], 2, 3]
    move = hip - hip0
    drift = np.zeros_like(move)
    if loop:
        d = move[-1] - move[0]
        drift = np.linspace(0, 1, c.n)[:, None] * d * V3([1, 1, 0])
        drift += move[0] * V3([1, 1, 0])
        c.speed = np.linalg.norm(d[:2]) / ((c.n - 1) / fps) * s
    elif home:
        drift = drift + move[0] * V3([1, 1, 0])
    move = move - drift
    c.R[:, sk.at["cog"]] = c.R[:, sk.at["pelvis"]]
    # The pelvis bone sits off the cog: the body's place is taken so that the pelvis lands where the donor's did.
    P = c.places()
    pel = sk.at["pelvis"]
    c.T = c.T + (sk.J[pel] + move * s) - P[:, pel]
    slip = {}
    for paw, up, lo, hand in FEET:
        for side in (".L", ".R"):
            g = G[:, ix[paw + side], :3, 3] - drift
            g0 = S[ix[paw + side], :3, 3]
            q = s_front if paw == "frontpaw" else s
            h, w = sk.at[hand + side], sk.at[paw + side]
            goal = sk.J[w] + (g - g0) * q * V3([1, 1, lift]) - np.einsum("fab,b->fa", c.R[:, h], sk.J[w] - sk.J[h])
            slip[paw + side] = reach(c, (up + side, lo + side, hand + side), goal).max()
    c.slip = slip
    if loop and not c.speed > 0.05:  # a clip that runs on the spot: the ground goes by under the feet that stand on it
        P, v = c.places(), []
        for paw in ("frontpaw", "hindpaw"):
            for side in (".L", ".R"):
                a = P[:, sk.at[paw + side]]
                d = np.diff(a[:, 1]) * fps
                low = a[:-1, 2] < a[:, 2].min() + 0.12 * np.ptp(a[:, 2])
                v.append(np.median(d[low & (d > 0)]) if (low & (d > 0)).any() else 0)
        c.speed = float(np.mean(v))
    return c


# ---- Gaits by rule -------------------------------------------------------------------------------------------------------

def step(t, duty, stride, lift):
    """Where a foot is in its round (t 0..1): on the ground it goes straight back, then swings forward. Returns forward, up, and the
    share of the swing done (0 on the ground)."""
    t = np.mod(t, 1.0)
    on = t < duty
    k = np.where(on, 0, (t - duty) / (1 - duty))
    # Leaves and lands at the speed of the ground, so it neither drags nor slaps.
    back = 0.5 - t / duty
    v = -(1 - duty) / duty
    p0, p1, m0, m1 = -0.5, 0.5, v, v
    sw = (2 * k ** 3 - 3 * k ** 2 + 1) * p0 + (k ** 3 - 2 * k ** 2 + k) * m0 + (-2 * k ** 3 + 3 * k ** 2) * p1 + (k ** 3 - k ** 2) * m1
    return np.where(on, back, sw) * stride, np.where(on, 0, np.sin(np.pi * k) ** 1.3 * lift), k


# ---- Weights -------------------------------------------------------------------------------------------------------------

def heat(V, F, sk, segments, pull=1.0):
    """Weights by heat: each point is warmed by the bones nearest to it, and the warmth spreads along the skin. `segments`:
    bone -> list of (a, b, radius) with an optional test of points that may take it."""
    from scipy.sparse import coo_matrix, diags
    from scipy.sparse.linalg import splu
    q = np.round(V, 6)
    _, first, inv = np.unique(q, axis=0, return_index=True, return_inverse=True)
    inv = inv.ravel()
    U, f = V[first].astype(float), inv[F]
    f = f[(f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])]
    n = len(U)
    D = np.full((n, len(sk)), np.inf)
    for b, segs in segments.items():
        i = sk.at[b]
        for sg in segs:
            a, e, r = V3(sg[0], float), V3(sg[1], float), sg[2]
            d = e - a
            t = np.clip((U - a) @ d / max(d @ d, 1e-12), 0, 1)
            x = np.linalg.norm(U - a - t[:, None] * d, axis=1) / r
            if len(sg) > 3:
                x = np.where(sg[3](U), x, np.inf)
            D[:, i] = np.minimum(D[:, i], x)
    near = D.min(1)
    own = D <= near[:, None] * 1.0001
    I, J, X = [], [], []
    for a, b, c in ((0, 1, 2), (1, 2, 0), (2, 0, 1)):
        p, r = U[f[:, a]] - U[f[:, c]], U[f[:, b]] - U[f[:, c]]
        cot = np.sum(p * r, 1) / np.maximum(np.linalg.norm(np.cross(p, r), axis=1), 1e-12)
        cot = np.clip(cot, 0.02, 20)
        I += [f[:, a], f[:, b]]
        J += [f[:, b], f[:, a]]
        X += [cot / 2, cot / 2]
    A = coo_matrix((np.concatenate(X), (np.concatenate(I), np.concatenate(J))), (n, n)).tocsr()
    area = np.zeros(n)
    g = np.linalg.norm(np.cross(U[f[:, 1]] - U[f[:, 0]], U[f[:, 2]] - U[f[:, 0]]), axis=1) / 6
    for k in range(3):
        np.add.at(area, f[:, k], g)
    size = np.median([s[2] for v in segments.values() for s in v])
    H = area * pull / (np.maximum(near, 0.3) * size) ** 2 + 1e-12
    L = diags(np.asarray(A.sum(1)).ravel() + H) - A
    lu = splu(L.tocsc())
    B = own * H[:, None] / own.sum(1)[:, None]
    W = np.maximum(lu.solve(B), 0)
    W = trim(W)
    return W[inv]


def trim(W, most=4, least=0.02):
    W = np.where(W < least, 0, W)
    k = np.argsort(-W, 1)[:, most:]
    np.put_along_axis(W, k, 0, 1)
    return W / np.maximum(W.sum(1, keepdims=True), 1e-9)


def gathered(m, sk, chosen):
    """A rigged file's own weights on our bones. `chosen`: function(bone's name, its place) -> our bone's name."""
    W = np.zeros((len(m["V"]), len(sk)), np.float32)
    for i, b in enumerate(m["bones"]):
        k = m["W"][:, i]
        if k.max() > 0:
            W[:, sk.at[chosen(b, m["J"][i])]] += k
    return trim(W)


# ---- Writing -------------------------------------------------------------------------------------------------------------

def write_glb(path, name, sk, parts, mats, clips):
    """parts: list of dicts V, N, UV, F (all per point), W, mat. mats: name, colour/normal/rough image paths, cut. Metres, Z up in,
    Y up out, as the format wants."""
    Y = V3([[1, 0, 0], [0, 0, 1], [0, -1, 0.0]])
    buf, views, acc = [], [], []
    size = [0]

    def put(b, target=None):
        b = bytes(b)
        pad = -len(b) % 4
        v = {"buffer": 0, "byteOffset": size[0], "byteLength": len(b)}
        if target:
            v["target"] = target
        buf.append(b + b"\0" * pad)
        size[0] += len(b) + pad
        views.append(v)
        return len(views) - 1

    def data(a, kind, target=None, lim=False):
        a = np.ascontiguousarray(a)
        t = {np.dtype(np.float32): 5126, np.dtype(np.uint32): 5125, np.dtype(np.uint16): 5123, np.dtype(np.uint8): 5121}[a.dtype]
        d = {"bufferView": put(a.tobytes(), target), "componentType": t, "count": len(a), "type": kind}
        if lim:
            d["min"], d["max"] = np.atleast_1d(a.min(0)).astype(float).tolist(), np.atleast_1d(a.max(0)).astype(float).tolist()
        acc.append(d)
        return len(acc) - 1

    J = sk.J @ Y.T
    nodes = [{"name": n, "translation": (J[i] - (J[sk.up[i]] if sk.up[i] >= 0 else 0)).tolist()} for i, n in enumerate(sk.names)]
    for i in range(len(sk)):
        k = sk.kids(i)
        if k:
            nodes[i]["children"] = k
    ibm = np.tile(np.eye(4, dtype=np.float32), (len(sk), 1, 1))
    ibm[:, :3, 3] = -J
    skin_ = {"joints": list(range(len(sk))), "skeleton": 0, "inverseBindMatrices": data(ibm.transpose(0, 2, 1).reshape(-1, 16), "MAT4"), "name": "AnimalArmature"}
    prims = []
    for p in parts:
        W = trim(p["W"].astype(np.float64))
        o = np.argsort(-W, 1)[:, :4]
        w = np.take_along_axis(W, o, 1).astype(np.float32)
        o = np.where(w > 0, o, 0)
        at = {"POSITION": data((p["V"] @ Y.T).astype(np.float32), "VEC3", 34962, True), "NORMAL": data(unit(p["N"] @ Y.T).astype(np.float32), "VEC3", 34962),
              "TEXCOORD_0": data((p["UV"] * [1, -1] + [0, 1]).astype(np.float32), "VEC2", 34962), "JOINTS_0": data(o.astype(np.uint8), "VEC4", 34962),
              "WEIGHTS_0": data(w, "VEC4", 34962)}
        prims.append({"attributes": at, "indices": data(p["F"].astype(np.uint32).ravel(), "SCALAR", 34963), "material": p["mat"]})
    images, textures, materials = [], [], []

    def pic(f):
        images.append({"bufferView": put(open(f, "rb").read()), "mimeType": "image/jpeg" if f.endswith("jpg") else "image/png", "name": f.split("/")[-1].rsplit(".", 1)[0]})
        textures.append({"source": len(images) - 1, "sampler": 0})
        return {"index": len(textures) - 1}

    for x in mats:
        pb = {"baseColorTexture": pic(x["colour"]), "metallicFactor": 0.0, "roughnessFactor": x.get("gloss", 1.0)}
        if x.get("rough"):
            pb["metallicRoughnessTexture"] = pic(x["rough"])
        d = {"name": x["name"], "pbrMetallicRoughness": pb}
        if x.get("normal"):
            d["normalTexture"] = pic(x["normal"])
        if x.get("cut"):
            d["alphaMode"], d["alphaCutoff"], d["doubleSided"] = "MASK", 0.33, True
        materials.append(d)
    anims = []
    for nm, c in clips.items():
        t = data((np.arange(c.n) / c.fps).astype(np.float32), "SCALAR", None, True)
        smp, ch = [], []
        R = Y @ c.R @ Y.T
        for i in range(len(sk)):
            u = sk.up[i]
            L = R[:, i] if u < 0 else np.swapaxes(R[:, u], 1, 2) @ R[:, i]
            q = to_quat(L)
            s = np.sign(np.sum(q[1:] * q[:-1], 1))
            q[1:] *= np.cumprod(np.where(s == 0, 1, s))[:, None]
            smp.append({"input": t, "output": data(q.astype(np.float32), "VEC4"), "interpolation": "LINEAR"})
            ch.append({"sampler": len(smp) - 1, "target": {"node": i, "path": "rotation"}})
            if sk.names[i] == "cog":
                T = (c.T @ Y.T) + J[i] - J[u]
                smp.append({"input": t, "output": data(T.astype(np.float32), "VEC3"), "interpolation": "LINEAR"})
                ch.append({"sampler": len(smp) - 1, "target": {"node": i, "path": "translation"}})
        anims.append({"name": nm, "samplers": smp, "channels": ch})
    n = len(nodes)
    nodes += [{"name": name, "mesh": 0, "skin": 0}, {"name": "AnimalArmature", "children": [0, n]}]
    js = {"asset": {"version": "2.0", "generator": "Rim3D tools/animals/kind.py"}, "scene": 0, "scenes": [{"nodes": [n + 1]}], "nodes": nodes,
          "meshes": [{"name": name, "primitives": prims}], "skins": [skin_], "materials": materials, "images": images, "textures": textures,
          "samplers": [{"magFilter": 9729, "minFilter": 9987}], "animations": anims, "accessors": acc, "bufferViews": views,
          "buffers": [{"byteLength": size[0]}]}
    h = json.dumps(js, separators=(",", ":")).encode()
    h += b" " * (-len(h) % 4)
    b = b"".join(buf)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 28 + len(h) + len(b)) + struct.pack("<II", len(h), 0x4E4F534A) + h + struct.pack("<II", len(b), 0x4E4942) + b)
