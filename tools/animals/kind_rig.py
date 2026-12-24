"""Skeletons and movements for kind.py, arrays only: the shared four-legged skeleton (the pets' 35 bones), a bird's and a lizard's;
movements carried over from another animal's file, or walked by rule with planted feet; weights by heat; reading and writing GLB.

Every bone of ours lies unturned in the standing pose, so a pose is a turn of the world for each bone and the body's place."""
import json
import struct

import numpy as np

from kind_kit import ease, unit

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
        self.S = np.zeros((frames, len(sk), 3))  # a bone's slide out of its joint: only shoulder blades do that
        self.speed = 0.0

    def places(self):
        sk = self.sk
        P = np.zeros((self.n, len(sk), 3))
        for i in range(len(sk)):
            u = sk.up[i]
            if u < 0:
                P[:, i] = sk.J[i]
            else:
                P[:, i] = P[:, u] + np.einsum("fab,b->fa", self.R[:, u], sk.J[i] - sk.J[u]) + self.S[:, i]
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


def carried(sk, donor, name, bones, stand, fps=30, first=0, last=None, loop=False, lift=1.0, home=False, glide=0.3, stride=1.0):
    """Another animal's clip on our skeleton: its bones' turns since standing, our own lengths, and the feet brought to where its
    feet went, in our size. `bones`: ours -> its node. `stand`: (clip, frame) in which it stands as our body does. `lift`: how high
    the feet go, of what the donor's do. `home`: it starts where it stands. `glide`: how far the shoulder blade goes along with the leg, of what the
    donor's does; on a smaller, leaner body all of it takes the point of the shoulder back under the belly. `stride`: how long
    its steps are beside the donor's: short legs under a heavy body can't reach as far."""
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
        c.speed = np.linalg.norm(d[:2]) / ((c.n - 1) / fps) * s * stride
    elif home:
        drift = drift + move[0] * V3([1, 1, 0])
    move = move - drift
    c.R[:, sk.at["cog"]] = c.R[:, sk.at["pelvis"]]
    # The pelvis bone sits off the cog: the body's place is taken so that the pelvis lands where the donor's did.
    P = c.places()
    pel = sk.at["pelvis"]
    c.T = c.T + (sk.J[pel] + move * s) - P[:, pel]
    slip = {}
    for side in (".L", ".R"):
        chest, blade = c.R[:, sk.at["spine03"]], sk.at["scapula" + side]
        own = chest.transpose(0, 2, 1) @ c.R[:, blade]
        c.R[:, blade] = chest @ ortho(np.eye(3) * (1 - glide) + own * glide)
    for paw, up, lo, hand in FEET:
        for side in (".L", ".R"):
            g = G[:, ix[paw + side], :3, 3] - drift
            g0 = S[ix[paw + side], :3, 3]
            q = s_front if paw == "frontpaw" else s
            h, w = sk.at[hand + side], sk.at[paw + side]
            goal = sk.J[w] + (g - g0) * q * V3([1, stride, lift]) - np.einsum("fab,b->fa", c.R[:, h], sk.J[w] - sk.J[h])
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


def followed(sk, donor, name, bones, fps=30, pace=1.0, height=None, lift=1.0, bend=1.0, pairs=None, low=0.0, turns=None, stride=1.0, poles=None):
    """A gait of an animal built like ours whose rest pose is unlike ours, so `carried` can't be used: trunk, neck and tail take its turns
    away from the middle of its own cycle (`bend` times), the legs take the very directions of its bones, and every foot that stands goes by
    at one speed. `pace`: how much faster the cycle runs; `height`: the donor's hip height that is our stand; `lift`: how high feet rise.
    `pairs`: (hind, fore) for a bounding gait: the right foot does what the left does, that share of a cycle later. `low`: how much
    lower it carries itself, in hip heights. `stride`: how long its steps are beside the donor's. `turns`: bone -> its own `bend`.
    `poles`: {"thigh": way, "upperarm": way} for a crouched body whose folded legs the donor's bones would turn inside out: knees and
    elbows point that way, and toes never bend up past the ground they stand on."""
    G = donor.clip(name, fps)[:-1]
    n = len(G)
    at = {k: donor.names.index(v) for k, v in bones.items()}
    c = Clip(sk, n + 1, fps * pace)
    M = np.diag([-1.0, 1, 1])
    loop = lambda a: np.concatenate([a, a[:1]])
    turns = turns or {}

    def away(k):
        r = ortho(G[:, at[k], :3, :3])
        u, _, v = np.linalg.svd(r.sum(0))
        d = r @ (u @ np.diag([1, 1, np.linalg.det(u @ v)]) @ v).T
        if pairs is not None:  # a bound is the same on both sides
            d = ortho(d + M @ d @ M)
        k_ = turns.get(k.split(".")[0].rstrip("0123456789"), bend)
        return d if k_ == 1 else ortho(np.eye(3) * (1 - k_) + d * k_)
    # Trunk first: a bone the donor lacks goes with the one it hangs on.
    leg = [b + q for b in ("upperarm", "forearm", "hand", "frontpaw", "thigh", "shin", "foot", "hindpaw") for q in (".L", ".R")]
    c.R[:, sk.at["cog"]] = loop(away("spine01")) if "spine01" in at else np.eye(3)
    for i, b in enumerate(sk.names):
        if b in ("root", "cog") or b in leg:
            continue
        c.R[:, i] = loop(away(b)) if b in at else c.R[:, sk.up[i]]
    hip = G[:, at["pelvis"], :3, 3]
    thigh = 0.5 * (G[:, at["thigh.L"], 2, 3] + G[:, at["thigh.R"], 2, 3])
    H = sk.J[sk.at["thigh.L"]][2]
    s = H / (thigh.mean() if height is None else height)
    mid = hip.mean(0)
    T = (hip - mid) * V3([0 if pairs else 1, 1, 1]) * s
    T[:, 2] = (thigh - (thigh.mean() if height is None else height)) * s - low * H
    c.T[:] = loop(T)
    feet = {}
    for names in FEET:
        paw, up, lo, end = names
        for q, o in ((".L", 1), (".R", -1)):
            late = 0
            src, mir = q, False
            if pairs is not None and q == ".R":
                src, mir, late = ".L", True, int(round(n * pairs[0 if paw == "hindpaw" else 1]))
            g = {b: np.roll(G[:, at[b + src], :3, 3] - mid * V3([1, 1, 0]), late, 0) * (V3([-1, 1, 1]) if mir else 1) for b in names}
            rot = np.roll(ortho(G[:, at[paw + src], :3, :3]), late, 0)
            z = g[paw][:, 2] - np.sort(g[paw][:, 2])[: max(2, n // 6)].mean()
            on = z < 0.10 * thigh.mean() * 0.6
            flat = ortho(rot[on].mean(0)[None])[0]
            tip = rot @ flat.T
            # How the donor's "hand" lies says little (its next bone may be a claw): ours stands as it stood, and rolls as the donor's does.
            wrist = np.roll(ortho(G[:, at[end + src], :3, :3]), late, 0)
            hold = on & (np.abs(g[paw][:, 1] - g[up][:, 1].mean()) < 0.35 * np.ptp(g[paw][:, 1]))
            roll = wrist @ ortho(wrist[hold if hold.any() else on].mean(0)[None])[0].T
            feet[paw + q] = (g, z, on, M @ tip @ M if mir else tip, M @ roll @ M if mir else roll)
    # One speed for the ground: from the feet that stand.
    v = [np.median(np.diff(np.concatenate([g[k[:-2]][:, 1], g[k[:-2]][:1, 1]]))[on & (z < 0.05 * thigh.mean())]) for k, (g, z, on, _, _) in feet.items()]
    v = float(np.mean([x for x in v if x > 0]))
    c.speed = v * s * fps * pace * stride
    c.slip = {}
    for paw, up, lo, end in FEET:
        for q in (".L", ".R"):
            g, z, on, tip, roll = feet[paw + q]
            for a, b in ((up, lo), (lo, end), (end, paw)):
                if poles and a != end:
                    c.R[:, sk.at[a + q]] = c.R[:, sk.up[sk.at[up + q]]]
                    continue
                c.R[:, sk.at[a + q]] = loop(between(np.tile(sk.J[sk.at[b + q]] - sk.J[sk.at[a + q]], (n, 1)), g[b] - g[a]))
            if end == "hand":
                c.R[:, sk.at[end + q]] = loop(roll)
            if poles:
                rise = np.arcsin(np.clip(-tip[:, 2, 1], -1, 1))  # how far the toes, at -Y, point up
                a = np.minimum(rise, 0) - rise
                ca, sa = np.cos(a), np.sin(a)
                back = np.zeros((n, 3, 3))
                back[:, 0, 0], back[:, 1, 1], back[:, 2, 2], back[:, 1, 2], back[:, 2, 1] = 1, ca, ca, sa, -sa
                tip = back @ tip
            c.R[:, sk.at[paw + q]] = loop(tip)
            # Where the foot goes: as the donor's under its own shoulder or hip, but dead steady while it stands.
            y = g[paw][:, 1].copy()
            stand = z < 0.05 * thigh.mean()
            if stand.any() and not stand.all():
                r0 = next(i for i in range(n) if stand[i] and not stand[i - 1])
                idx = (np.arange(n) + r0) % n
                run = idx[: next((k for k in range(n) if not stand[idx[k]]), n)]
                want = np.arange(len(run)) * v
                want += y[run].mean() - want.mean()
                fix = np.zeros(n)
                fix[run] = want - y[run]
                rest = idx[len(run):]
                k = np.arange(1, len(rest) + 1) / (len(rest) + 1)
                fix[rest] = fix[run[-1]] * (1 - k) + fix[run[0]] * k
                y = y + fix
            base = g[up][:, 1].mean()
            J = sk.J
            goal = np.stack([np.full(n, J[sk.at[paw + q]][0]) + 0.5 * (g[paw][:, 0] - g[paw][:, 0].mean()) * s, J[sk.at[up + q]][1] + (y - base) * s * stride,
                             J[sk.at[paw + q]][2] + np.maximum(z, 0) * s * lift * ease(0.0, 0.05 * thigh.mean(), z)], 1)
            if pairs and paw == "hindpaw":  # in a bound they come down outside the forefeet, not on them
                goal[:, 0] += (0.08 if q == ".L" else -0.08) * H
            elif pairs:  # and these leave the ground before the knees come through
                back = J[sk.at[up + q]][1] + 0.45 * H
                goal[:, 1] = np.minimum(goal[:, 1], back + 0.35 * np.maximum(goal[:, 1] - back, 0))
                goal[:, 0] -= (0.05 if q == ".L" else -0.05) * H
            h = loop(goal) - np.einsum("fab,b->fa", c.R[:, sk.at[end + q]], J[sk.at[paw + q]] - J[sk.at[end + q]])
            c.slip[paw + q] = reach(c, (up + q, lo + q, end + q), h, (poles or {}).get(up)).max()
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
    """At most four bones a point. What the fifth has is taken from all, so that no bone lets go of a point at a stroke."""
    W = np.maximum(W - np.sort(W, 1)[:, -most - 1][:, None], 0) if W.shape[1] > most else W
    W = np.where(W < least, W * W / least, W)
    return W / np.maximum(W.sum(1, keepdims=True), 1e-9)


def cleared(c, V, W, floor=0.0):
    """Lifts each foot in the frames in which its toes would go into the ground as it rolls off."""
    sk = c.sk
    for paw, up, lo, end in FEET:
        for q in (".L", ".R"):
            k = np.nonzero(W[:, [sk.at[paw + q], sk.at[end + q]]].sum(1) > 0.6)[0]
            k = k[V[k, 2] < 0.12 * sk.J[sk.at["cog"]][2]]
            for _ in range(3):
                P = c.places()
                d = np.array([max(floor - skin(c, V[k], W[k], f, P)[:, 2].min(), 0) for f in range(c.n)])
                if d.max() < 0.001:
                    break
                g = P[:, sk.at[end + q]].copy()
                g[:, 2] += d
                reach(c, (up + q, lo + q, end + q), g)


def evened(c, V, W, lift=0.09):
    """A walk as even as a sound animal's: the right foot does what the left does half a cycle later, a foot that swings rises at least
    `lift` hip heights in one arc, and one that stands is on the ground, not above it. A hind foot that would touch the forefoot it follows
    comes a little later, until that one is out of its way."""
    from scipy.spatial import cKDTree
    sk, n, H = c.sk, c.n - 1, c.sk.J[c.sk.at["cog"]][2]
    M = np.diag([-1.0, 1, 1])
    loop = lambda a: np.concatenate([a, a[:1]])
    legs = {}

    def place(names, late=0):
        paw, up, lo, end = names
        P = c.places()[:-1]
        path = P[:, sk.at[end + ".L"]] - (P[:, sk.at["cog"]] - sk.J[sk.at["cog"]]) * V3([1, 0, 0])
        turns = {b: c.R[:-1, sk.at[b + ".L"]].copy() for b in (end, paw)}
        y = P[:, sk.at[paw + ".L"], 1]
        ahead = np.roll(y, -1) - np.roll(y, 1) < 0
        start = next(i for i in range(n) if ahead[i] and not ahead[i - 1])  # the longest run of frames going forward is the swing
        best, run = (0, 0), 0
        for i in range(start, start + n + 1):
            if ahead[i % n] and run < n:
                run += 1
            else:
                best, run = max(best, (run, i - run)), 0
        long, first = best
        swing = np.zeros(n)
        swing[(first + np.arange(long)) % n] = np.sin(np.pi * (np.arange(long) + 1) / (long + 1)) ** 0.8
        for q, by in ((".L", late), (".R", n // 2 + late)):
            side = np.eye(3) if q == ".L" else M
            for b, r in turns.items():
                c.R[:, sk.at[b + q]] = loop(np.roll(side @ r @ side, by, 0))
            g, air = loop(np.roll(path @ side, by, 0)), loop(np.roll(swing, by))
            k = np.nonzero(W[:, [sk.at[paw + q], sk.at[end + q]]].sum(1) > 0.6)[0]
            k = k[V[k, 2] < 0.12 * H]
            for _ in range(4):
                reach(c, (up + q, lo + q, end + q), g)
                P = c.places()
                z = np.array([skin(c, V[k], W[k], f, P)[:, 2].min() for f in range(c.n)])
                g[:, 2] += np.where(air > 0, np.maximum(lift * H * air - z, 0), -z)
            on = np.nonzero(W[:, [sk.at[b + q] for b in (paw, end)] + ([sk.at["shin" + q]] if end == "foot" else [])].sum(1) > 0.6)[0]
            on = on[:: max(1, len(on) // 1500)]
            P = c.places()
            legs[paw + q] = [skin(c, V[on], W[on], f, P) for f in range(c.n)]

    fore, hind = sorted(FEET, key=lambda names: names[0] != "frontpaw")
    place(fore)
    stood = c.R.copy()
    for late in range(n // 6):
        c.R[:] = stood
        place(hind, late)
        if min(cKDTree(a).query(b)[0].min() for q in (".L", ".R") for a, b in zip(legs["frontpaw" + q], legs["hindpaw" + q])) > 0.02 * H:
            break


def blades(c, much):
    """The body hangs between the shoulder blades: each rises above the back as its leg takes the weight and sinks as the leg swings.
    `much` in hip heights."""
    sk, H = c.sk, c.sk.J[c.sk.at["cog"]][2]
    P, n = c.places(), c.n - 1
    c.T[:, 2] -= 0.5 * much * H  # it is the body that sinks: the legs have no length to spare
    for up, lo, end in (("thigh", "shin", "foot"),):
        for q in (".L", ".R"):
            reach(c, (up + q, lo + q, end + q), P[:, sk.at[end + q]])
    for q in (".L", ".R"):
        z = P[:-1, sk.at["frontpaw" + q], 2]
        on = ease(0.05 * H, 0.015 * H, z - z.min())
        w = max(2, n // 7)
        k = np.hanning(2 * w + 1)
        load = np.convolve(np.concatenate([on[-w:], on, on[:w]]), k / k.sum(), "valid")
        up = much * H * (load - 0.5)
        goal = P[:, sk.at["hand" + q]]
        c.S[:, sk.at["scapula" + q], 2] = np.r_[up, up[0]]
        reach(c, ("upperarm" + q, "forearm" + q, "hand" + q), goal)


def loose(V, F, sk, W, far=0.085):
    """Skin that slides: over trunk, shoulders and haunches the bones' shares run softly into each other, as far as `far` hip heights, so
    that a blade or a thigh moves under the coat instead of taking a hard patch of it along. Legs below, head and tail keep theirs."""
    from scipy.sparse import coo_matrix, diags
    q, first, inv = np.unique(np.round(V, 6), axis=0, return_index=True, return_inverse=True)
    f = inv.ravel()[F]
    e = np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]])
    n = len(q)
    A = coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (n, n)).tocsr()
    A = ((A + A.T) > 0).astype(float)
    A = diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A
    w = np.asarray(W, float)[first]
    keep = [i for i, b in enumerate(sk.names) if b.split(".")[0] in ("forearm", "hand", "frontpaw", "shin", "foot", "hindpaw", "head", "jaw", "ear") or b.startswith("tail")]
    k = (0.5 * ease(0.35, 0.0, w[:, keep].sum(1)))[:, None]
    edge = np.median(np.linalg.norm(q[e[:, 0]] - q[e[:, 1]], axis=1))
    rounds = int(np.clip(2 * (far * sk.J[sk.at["cog"]][2] / edge) ** 2, 2, 160))
    for _ in range(rounds):
        w = w * (1 - k) + (A @ w) * k
    # The belly is not the thighs' to pull at: their share fades to the midline and ahead of the flank, and what is left goes to the trunk.
    H, y, x = sk.J[sk.at["cog"]][2], q[:, 1], np.abs(q[:, 0])
    legs = [i for i, b in enumerate(sk.names) if b.split(".")[0] in ("upperarm", "thigh")] + keep
    trunk = [i for i in range(len(sk)) if i not in legs]
    for b in ("thigh", "upperarm"):
        for side in (".L", ".R"):
            i = sk.at[b + side]
            jx, jy, _ = np.abs(sk.J[i]) * V3([1, 0, 0]) + sk.J[i] * V3([0, 1, 0])
            jz = sk.J[sk.at[("shin" if b == "thigh" else "forearm") + side]][2]
            m = np.maximum(ease(0.04, 0.45, x / jx), ease(jz + 0.14 * H, jz + 0.04 * H, q[:, 2]) * ease(0.0, 0.3, x / jx))
            m = m * (ease(jy - 0.30 * H, jy - 0.10 * H, y) if b == "thigh" else ease(jy + 0.42 * H, jy + 0.22 * H, y))
            body = w[:, trunk].sum(1)
            off = np.where(body > 0.05, w[:, i] * (1 - m), 0)
            w[:, i] -= off
            w[:, trunk] *= (1 + off / np.maximum(body, 1e-9))[:, None]
    for side in (".L", ".R"):  # between the blades the skin stays on the spine
        i, j = sk.at["scapula" + side], sk.at["spine03"]
        off = w[:, i] * (1 - ease(0.0, 0.6, x * np.where(q[:, 0] * sk.J[i][0] > 0, 1, 0) / abs(sk.J[i][0])))
        w[:, i] -= off
        w[:, j] += off
    for _ in range(max(12, rounds // 2)):
        w = w * (1 - k) + (A @ w) * k
    k = (0.5 * ease(0.3, 0.0, w[:, [i for i in keep if sk.names[i].split(".")[0] not in ("forearm", "shin")]].sum(1)))[:, None]
    for _ in range(max(3, rounds // 6)):  # elbows and knees too, but less
        w = w * (1 - k) + (A @ w) * k
    return trim(w)[inv.ravel()]


HALF = (("haunch", "thigh", "pelvis"), ("shoulder", "upperarm", "scapula"))


def halfway(sk, parts, clips):
    """Two more bones a side for the four-legged ones, at the hip and at the point of the shoulder, that turn half as far as the leg does.
    The skin that would be torn between body and leg goes with them: a long stride no longer pinches it in or makes the joint stand out."""
    rows = [(n, "" if u < 0 else sk.names[u]) for n, u in zip(sk.names, sk.up)]
    J = {n: sk.J[i] for i, n in enumerate(sk.names)}
    pairs = [(h + q, leg + q, up + q if up == "scapula" else up) for h, leg, up in HALF for q in (".L", ".R")]
    for h, leg, up in pairs:
        rows.append((h, up))
        J[h] = J[leg]
    new = Skel(rows, J)
    legs = [i for i, n in enumerate(sk.names) if n.split(".")[0] in ("thigh", "shin", "foot", "hindpaw", "upperarm", "forearm", "hand", "frontpaw")]
    trunk = np.setdiff1d(np.arange(len(sk)), legs)
    for p in parts:
        W = np.concatenate([np.asarray(p["W"], float), np.zeros((len(p["W"]), len(pairs)))], 1)
        for h, leg, _ in pairs:
            i = new.at[leg]
            body = W[:, trunk].sum(1)
            m = W[:, i] + body
            t = W[:, i] / np.maximum(m, 1e-9)
            k = (W[:, i] > 0) & (body > 0)
            W[k, new.at[h]] = (m * (1 - np.abs(2 * t - 1)))[k]
            W[k, i] = (m * np.maximum(2 * t - 1, 0))[k]
            W[np.ix_(k, trunk)] *= (np.maximum(1 - 2 * t, 0) / np.maximum(1 - t, 1e-9))[k, None]
        p["W"] = trim(W)
    for c in clips.values():
        c.sk = new
        c.S = np.concatenate([c.S, np.zeros((c.n, len(pairs), 3))], 1)
        c.R = np.concatenate([c.R, np.zeros((c.n, len(pairs), 3, 3))], 1)
        for h, leg, up in pairs:
            a, b = c.R[:, new.at[up]], c.R[:, new.at[leg]]
            c.R[:, new.at[h]] = ortho(a + b)
    return new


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
            if sk.names[i] == "cog" or c.S[:, i].any():
                T = ((c.T if sk.names[i] == "cog" else 0) + np.einsum("fba,fb->fa", c.R[:, u], c.S[:, i])) @ Y.T + J[i] - J[u]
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
