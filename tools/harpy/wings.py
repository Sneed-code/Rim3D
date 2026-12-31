"""Builds a harpy's wings: arm, bones and every feather (docs/design/harpies.md).

One wing is laid out spread (the bind pose), feather by feather, on three arm bones and eight feather "guides". A feather
sits between two guides and turns with both, so folding or spreading the wing only means turning 19 bones: nothing is made
per pose. POSES holds the poses; `skin` moves the mesh exactly as the game does.
"""
import numpy as np

DEFAULTS = {
    "span": 1.0,            # arm length
    "featherLength": 1.0,
    "fullness": 1.0,        # how wide each feather is, and so how much they overlap
    "ruffle": 0.62,          # how untidily they lie
    "coverts": 1.0,         # how many small feathers
    "detail": 1.0,          # 1 close up; 0.5 and 0.25 and less make the simpler wings for a distance
    "seed": 3,
}

GUIDES = 8
ARM = ["wing_01", "wing_02", "wing_03"]
BONES = ARM + [f"quill_{i}" for i in range(GUIDES)] + [f"quilltip_{i}" for i in range(GUIDES)]
PARENT = [-1, 0, 1] + [0, 1, 1, 1, 2, 2, 2, 2] + [3 + i for i in range(GUIDES)]
# Which arm bone each guide rides, and how far along it.
SEAT = [(0, 0.45), (1, 0.02), (1, 0.48), (1, 0.92), (2, 0.06), (2, 0.36), (2, 0.68), (2, 1.0)]
LENGTH = np.array([0.56, 0.80, 0.97, 1.12, 1.26, 1.36, 1.36, 1.20])       # flight feathers, metres
# Joints of the arm from the shoulder (x outward, y back, z up) and each guide's turn in the wing's plane, degrees from
# straight back (+ is outward), its roll about its own length, the bend of its outer half, and
# how far that half swings sideways (- is inward).
POSES = {
    "spread": dict(joints=[(0, 0, 0), (0.20, 0.05, 0.09), (0.68, 0.0, 0.22), (1.02, 0.06, 0.17)],
                   turn=[-6, 0, 4, 10, 20, 38, 57, 76], tilt=0, roll=[0] * 8, bend=[0] * 8, hook=[0] * 8),
    # Tilt -90 stands the wing's plane upright behind the back, feathers hanging.
    "folded": dict(joints=[(0, 0, 0), (0.075, 0.100, -0.090), (0.245, 0.080, 0.455), (0.395, 0.000, 0.195)],
                   turn=[-5, -3, -1, 1, 2, 2, 1, -1], tilt=-88, roll=[-16, -10, -2, 8, 18, 27, 36, 46],
                   bend=[4, 5, 6, 7, 8, 8, 7, 6], hook=[2, 2, 0, -4, -8, -11, -14, -16]),
    # Pulled in flat behind the back: sitting, lying down, crawling and narrow doors.
    "tight": dict(joints=[(0, 0, 0), (0.045, 0.085, -0.100), (0.120, 0.105, 0.330), (0.235, 0.060, 0.080)],
                  turn=[-9, -7, -5, -4, -3, -2, -1, 0], tilt=-90, roll=[-8, -4, 0, 4, 9, 13, 17, 21],
                  bend=[2, 2, 3, 3, 3, 3, 3, 3], hook=[4, 4, 3, 1, -1, -3, -4, -5]),
}


def between(a, b, t):
    """A pose part of the way from one to another."""
    a, b = POSES[a], POSES[b]
    return {k: (np.array(a[k], float) * (1 - t) + np.array(b[k], float) * t) for k in a}


def turn(axis, deg):
    a = np.asarray(axis, float)
    a = a / np.linalg.norm(a)
    t = np.radians(deg)
    k = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + np.sin(t) * k + (1 - np.cos(t)) * k @ k


def frame(ahead, up):
    """Columns: out across, along the bone, upper side."""
    y = ahead / np.linalg.norm(ahead)
    z = up - y * (up @ y)
    z /= np.linalg.norm(z)
    return np.stack([np.cross(y, z), y, z], 1)


def bones(pose, s=None):
    """Every bone's place and turn in a pose: (heads, 3x3 turns)."""
    s = {**DEFAULTS, **(s or {})}
    p = POSES[pose] if isinstance(pose, str) else pose
    J = np.array(p["joints"], float) * s["span"]
    plane = turn((1, 0, 0), p["tilt"])
    up = plane @ np.array([0, 0, 1.0])
    H, R = [], []
    for i in range(3):
        H.append(J[i])
        R.append(frame(J[i + 1] - J[i], up))
    tips_h, tips_r = [], []
    for g, (b, f) in enumerate(SEAT):
        head = J[b] + (J[b + 1] - J[b]) * f
        a = np.radians(p["turn"][g])
        ahead = plane @ np.array([np.sin(a), np.cos(a), 0])
        r = turn(ahead, p["roll"][g]) @ frame(ahead, up)
        H.append(head)
        R.append(r)
        half = LENGTH[g] * s["featherLength"] * 0.5
        tips_h.append(head + r[:, 1] * half)
        tips_r.append(turn(r[:, 2], -p["hook"][g]) @ turn(r[:, 0], p["bend"][g]) @ r)
    return np.array(H + tips_h), np.array(R + tips_r)


def skin(points, idx, wgt, bind, posed, normals=None):
    hb, rb = bind
    hp, rp = posed
    out = np.zeros_like(points)
    for k in range(idx.shape[1]):
        b = idx[:, k]
        m = np.einsum("nij,nkj->nik", rp, rb)[b]
        out += wgt[:, k:k + 1] * (np.einsum("nij,nj->ni", m, points - hb[b]) + hp[b])
    return out


def lerp_at(values, s):
    return np.interp(s, np.arange(len(values)), values)


class Builder:
    def __init__(self, s):
        self.s = {**DEFAULTS, **(s or {})}
        self.rng = np.random.default_rng(self.s["seed"])
        self.H, self.R = bones("spread", self.s)
        self.p, self.f, self.uv, self.idx, self.w = [], [], [], [], []
        self.rand, self.kind, self.down = [], [], []
        self.n = 0

    def seat(self, q):
        """Where on the arm a feather at guide position q sits, and which way it lies when spread."""
        i = np.clip(int(q), 0, GUIDES - 2)
        f = q - i
        a = 3 + i
        head = self.H[a] * (1 - f) + self.H[a + 1] * f
        ahead = self.R[a][:, 1] * (1 - f) + self.R[a + 1][:, 1] * f
        return head, ahead / np.linalg.norm(ahead), i, f

    def feather(self, q, off, length, width, side, cell, lift, curl, along, tilt, rows, rank, sway=0.0):
        """One feather. off: how far down the wing its root sits; side: +1 upper face, -1 under face, 0 flight."""
        head, ahead, i, f = self.seat(q)
        up = np.array([0, 0, 1.0])
        ahead = turn(up, sway) @ ahead
        across = np.cross(ahead, up)
        face = side if side else 1
        t = np.linspace(0, 1, rows + 1)
        # Root under the row above, tip lying on the rows below.
        cols = np.array([-0.5, 0.0, 0.5])
        T, C = np.meshgrid(t, cols, indexing="ij")
        x = C * width
        y = off + T * length
        thick = self.thickness(q, y)
        z = face * (thick + lift[0] + (lift[1] - lift[0]) * T ** 0.8) + curl * length * T ** 2 * -face
        z = z - np.abs(C) * width * 0.16 * face + np.tan(np.radians(tilt)) * x
        P = head + ahead * y[..., None] + across * x[..., None] + up * z[..., None]
        k = np.arange((rows + 1) * 3).reshape(rows + 1, 3)
        quads = np.stack([k[:-1, :-1], k[:-1, 1:], k[1:, 1:], k[1:, :-1]], -1).reshape(-1, 4)
        self.p.append(P.reshape(-1, 3))
        self.f.append(quads + self.n)
        self.uv.append(np.stack([(cell + C + 0.5) / 8, T * 0.985 + 0.005], -1).reshape(-1, 2))
        # Weights: between the two guides, and from each guide's root half to its tip half.
        Lq = lerp_at(LENGTH, q) * self.s["featherLength"]
        h = np.clip((y / Lq - 0.30) / 0.40, 0, 1).reshape(-1)
        h = h * h * (3 - 2 * h)
        a, b, c, d = 3 + i, 4 + i, 3 + GUIDES + i, 4 + GUIDES + i
        m = len(h)
        self.idx.append(np.tile([a, b, c, d], (m, 1)))
        self.w.append(np.stack([(1 - f) * (1 - h), f * (1 - h), (1 - f) * h, f * h], 1))
        self.rand.append(np.full(m, self.rng.random()))
        self.kind.append(np.full(m, rank))
        self.down.append((y / Lq).reshape(-1))
        self.n += m

    def arm_radius(self, q):
        return np.interp(q, [0, 1, 2, 3, 3.6, 5, 7], [0.044, 0.046, 0.046, 0.046, 0.042, 0.028, 0.014])

    def thickness(self, q, y):
        """Half the wing's thickness, by how far behind the leading edge."""
        r = self.arm_radius(q)
        front = np.sqrt(np.clip(1 - np.clip(-y / r, 0, 1) ** 2, 0, 1))
        return r * np.where(y < 0, front, np.exp(-(np.maximum(y, 0) / 0.16) ** 1.4)) + 0.0015

    def build(self):
        s, rng, d = self.s, self.rng, self.s["detail"]
        ruf = s["ruffle"]
        rows = max(3, int(round(12 * d)))
        # Flight feathers, outermost on top when folded.
        for group, (q0, q1, n, cells) in enumerate([(0.0, 0.95, 10, (3, 4)), (1.0, 3.45, 26, (3, 4, 2)), (3.55, 7.0, 22, (0, 1, 2))]):
            n = max(3, int(round(n * (0.5 + 0.5 * d))))
            for k, q in enumerate(np.linspace(q0, q1, n)):
                L = lerp_at(LENGTH, q) * s["featherLength"] * (1 + rng.normal() * 0.035 * ruf)
                w = np.interp(q, [0, 3, 5, 7], [0.066, 0.069, 0.066, 0.058]) * s["fullness"] * (15 / n * 0.4 + 0.6 if group == 1 else 1)
                off = 0.012
                z = (q - 3.5) * 0.0022 + rng.normal() * 0.0008
                self.feather(q, off, L, w, 0, cells[k % len(cells)], (-0.004 + z, z), 0.020 + rng.normal() * 0.012 * ruf, 1, 7, rows, 0.0, rng.normal() * 1.6 * ruf)
        # Coverts: row under row on both faces, from the longest (over the flight feathers) to the fluff on the arm's edge.
        table = [  # share of the local flight feather's length down the wing, feather length, width, how many
            (0.60, 0.330, 0.046, 62), (0.50, 0.310, 0.044, 68), (0.415, 0.280, 0.042, 74), (0.34, 0.245, 0.039, 82), (0.275, 0.210, 0.036, 90),
            (0.218, 0.178, 0.033, 98), (0.168, 0.150, 0.030, 108), (0.126, 0.126, 0.027, 118), (0.090, 0.106, 0.0245, 130), (0.058, 0.090, 0.022, 140),
            (0.030, 0.076, 0.020, 150), (0.004, 0.064, 0.018, 160)]
        crow = max(2, int(round(5 * d)))
        keep = np.clip(d * 1.25, 0.10, 1) if d < 1 else 1.0
        for face in (1, -1):
            for r, (down, L, w, n) in enumerate(table):
                n = max(6, int(round(n * s["coverts"] * keep)))
                grow = 1 / keep ** 0.7
                for k in range(n):
                    q = np.clip((k + 0.5 * (r % 2) + rng.normal() * 0.16 * ruf) / (n - 0.5) * 6.75, 0, 6.75)
                    Lq = lerp_at(LENGTH, q) * s["featherLength"]
                    off = down * Lq * (1 + rng.normal() * 0.05 * ruf) - 0.012
                    ll = L * (0.72 + 0.28 * Lq) * s["featherLength"] * (1 + rng.normal() * 0.09 * ruf)
                    ww = w * s["fullness"] * grow * (1 + rng.normal() * 0.07)
                    self.feather(q, off, ll, ww, face, 5 + (rng.random() < 0.4), (0.0005 + 0.0016 * r, 0.0035 + 0.0018 * r + rng.random() * 0.007 * ruf),
                                 rng.normal() * 0.05 * ruf - 0.01, 1, rng.normal() * 7 * ruf, crow, 0.30 + 0.07 * r, rng.normal() * 4.5 * ruf)
        # On the arm itself, all the way round and turning with the arm's own bones, so no pose bares it.
        self.arm_feathers(keep, ruf, max(2, crow - 1))
        cat = np.concatenate
        return dict(p=cat(self.p), quads=cat(self.f), uv=cat(self.uv), idx=cat(self.idx), w=cat(self.w), rand=cat(self.rand), kind=cat(self.kind), down=cat(self.down))


    def arm_feathers(self, keep, ruf, rows):
        rng, s = self.rng, self.s
        J = np.array(POSES["spread"]["joints"], float) * s["span"]
        up = np.array([0, 0, 1.0])
        # Which way they point along each arm bone: down the arm when the wing is folded.
        for b, (lean, start, n) in enumerate([(0.75, -0.10, 220), (-1.0, 0.0, 620), (1.0, 0.0, 430)]):
            n = int(n * s["coverts"] * keep)
            line = J[b + 1] - J[b]
            ahead0 = line / np.linalg.norm(line)
            back = np.cross(up, ahead0)
            for k in range(n):
                f = start + ((0.90 if b == 2 else 1.03) - start) * (k + rng.random()) / n
                a = rng.uniform(-np.pi, np.pi)
                r = np.interp(b + f, [0, 0.4, 1, 1.5, 2, 2.4, 3], [0.036, 0.042, 0.046, 0.049, 0.045, 0.024, 0.008])
                out = np.cos(a) * up - np.sin(a) * back            # from the arm outward; back of the arm is +back
                out = out - ahead0 * (out @ ahead0)
                out /= np.linalg.norm(out)
                ahead = ahead0 * lean + back * (0.25, 0.55, 0.90)[b]
                ahead = ahead - out * (ahead @ out)
                ahead = turn(out, rng.normal() * 11 * ruf) @ (ahead / np.linalg.norm(ahead))
                across = np.cross(ahead, out)
                L, w = rng.uniform(0.060, 0.090) * (1 - 0.35 * (b == 2) * f), rng.uniform(0.016, 0.021) * s["fullness"] / keep ** 0.6
                t = np.linspace(0, 1, rows + 1)
                T, C = np.meshgrid(t, [-0.5, 0.0, 0.5], indexing="ij")
                y, x = T * L, C * w
                z = r * 0.97 - (np.abs(C) * w * 0.35) + 0.001 + 0.0055 * T ** 0.9 - r * 0.40 * T ** 2 * (0.5 if b == 1 else 1.0)
                P = J[b] + line * f + ahead * y[..., None] + across * x[..., None] + out * z[..., None]
                g = np.arange((rows + 1) * 3).reshape(rows + 1, 3)
                m = g.size
                self.p.append(P.reshape(-1, 3))
                self.f.append(np.stack([g[:-1, :-1], g[:-1, 1:], g[1:, 1:], g[1:, :-1]], -1).reshape(-1, 4) + self.n)
                self.uv.append(np.stack([(5 + (k % 2) + C + 0.5) / 8, T * 0.985 + 0.005], -1).reshape(-1, 2))
                near = b + 1 if f > 0.8 and b < 2 else b - 1 if f < 0.2 and b > 0 else b
                share = 0.5 * np.clip((f - 0.8) / 0.2 if f > 0.8 else (0.2 - f) / 0.2 if f < 0.2 else 0, 0, 1) if near != b else 0
                self.idx.append(np.tile([b, near, b, b], (m, 1)))
                self.w.append(np.tile([1 - share, share, 0, 0], (m, 1)).astype(float))
                self.rand.append(np.full(m, rng.random()))
                self.kind.append(np.full(m, 1.0))
                self.down.append(np.zeros(m))
                self.n += m


def arm_mesh(s=None, around=14):
    """The arm under the feathers, from the shoulder blade to the last quill."""
    b = Builder(s)
    J = np.array(POSES["spread"]["joints"], float) * b.s["span"]
    line, wts = [], []
    for i in range(3):
        for f in np.linspace(0, 1, 7, endpoint=i == 2):
            line.append(J[i] * (1 - f) + J[i + 1] * f)
            w = np.zeros(3)
            w[i] = 1
            if f < 0.2 and i > 0:
                w[i], w[i - 1] = 0.5 + f * 2.5, 0.5 - f * 2.5
            if f > 0.8 and i < 2:
                w[i], w[i + 1] = 1 - (f - 0.8) * 2.5, (f - 0.8) * 2.5
            wts.append(w)
    line, wts = np.array(line), np.array(wts)
    rad = np.interp(np.linspace(0, 1, len(line)), [0, 0.12, 0.34, 0.45, 0.66, 1], [0.034, 0.042, 0.036, 0.036, 0.024, 0.006]) * 0.93
    tang = np.gradient(line, axis=0)
    tang /= np.linalg.norm(tang, axis=1, keepdims=True)
    side = np.cross(tang, (0, 0, 1.0))
    up = np.cross(side, tang)
    a = np.linspace(0, 2 * np.pi, around, endpoint=False)
    P = line[:, None] + rad[:, None, None] * (np.cos(a)[None, :, None] * side[:, None] + np.sin(a)[None, :, None] * up[:, None])
    k = np.arange(len(line) * around).reshape(len(line), around)
    q = np.stack([k[:-1], np.roll(k[:-1], -1, 1), np.roll(k[1:], -1, 1), k[1:]], -1).reshape(-1, 4)
    return dict(p=P.reshape(-1, 3), quads=q, idx=np.tile([0, 1, 2], (len(line) * around, 1)), w=np.repeat(wts, around, 0))


def wing(settings=None):
    return Builder(settings).build()


if __name__ == "__main__":
    for d in (1.0, 0.5, 0.2, 0.06):
        m = wing({"detail": d})
        print("detail", d, len(m["p"]), "points", 2 * len(m["quads"]), "triangles a wing")
