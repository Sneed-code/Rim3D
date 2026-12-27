"""A race's skin: one sheet a race, T_Race<Race>.png, in the skin's own UV layout (the same for both sexes and every build), drawn by
rules from where on the body a texel lies (docs/design/races.md "The looks"). No AI and no paint by hand.

    python tools/races/skin.py <MakeHuman data folder> [out folder] [race ...]      (numpy, scipy, pillow; about 20 s a race)

R how far the skin goes to the race's dark colour (markings, soot, callus), G how much blood shows (lips, ears, knuckles, thin skin),
B how far it goes to the pale colour (belly, throat, palms), A the hide's own relief: 0.5 flat, creases below, plates above.
The skin material reads it (Rim3DEditor/RaceMaterials.h); `seen` below is the same sum for pictures without Unreal: change both."""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))
import mh_builds
import mh_races

SIZE = 2048
MESH = np.load(os.path.join(HERE, "..", "makehuman", "skin_rules_mesh.npz"))


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def bump(x, w):
    return np.exp(-(x / w) ** 2)


def noise(p, cell, seed=0, octaves=1, gain=0.5):
    """Smooth noise in space, about -1 to 1: no seams between the sheet's islands."""
    out, total = np.zeros(len(p), "f4"), 0.0
    for o in range(octaves):
        q = p / (cell / 2 ** o) + 31.7 * (seed + o)
        i = np.floor(q).astype(np.int64)
        f = (q - i).astype("f4")
        f = f * f * (3 - 2 * f)
        s = 0
        for c in range(8):
            d = np.array([c & 1, c >> 1 & 1, c >> 2 & 1])
            h = ((i + d) * np.array([73856093, 19349663, 83492791])).sum(1) + seed * 7919 + o * 104729
            h = ((h ^ (h >> 13)) * 1274126177) & 0xffffffff
            v = ((h ^ (h >> 16)) & 0xffff).astype("f4") / 32767.5 - 1
            s = s + v * np.prod(np.where(d, f, 1 - f), axis=1)
        out += s * gain ** o
        total += gain ** o
    return out / total * 1.6


class Sheet:
    """What each texel of the skin's sheet is: its place and way out on the average man, and which of the parts it is on."""

    def __init__(self, human, size=SIZE):
        self.size, self.human = size, human
        p = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE["m"]))
        self.head = mh_races.Head(human, p)
        self.joint = {b: p[v].mean(0) for b, v in human.joint_verts.items()}
        c = p[:mh_builds.SKIN]
        f = human.faces
        n = np.cross(c[f[:, 2]] - c[f[:, 0]], c[f[:, 3]] - c[f[:, 1]])
        nr = np.zeros_like(c)
        for i in range(4):
            np.add.at(nr, f[:, i], n)
        nr /= np.maximum(np.linalg.norm(nr, axis=1, keepdims=True), 1e-12)
        marks = np.zeros((len(c), 4))
        for k, name in enumerate(("lips", "ears", "fingernails", "toenails")):
            marks[MESH[name].astype(int), k] = 1
        data = np.c_[c, nr, marks].astype("f4")
        uv = np.asarray(human.uv, "f4").copy()
        uv[:, 1] = 1 - uv[:, 1]
        im = np.zeros((size, size, data.shape[1]), "f4")
        way = np.zeros((size, size, 6), "f4")        # how the surface runs on along the sheet's u and (upwards) v
        have = np.zeros((size, size), bool)
        corner, share = np.zeros((size, size, 3), "i4"), np.zeros((size, size, 3), "f4")
        for q, t in zip(f, human.uv_faces):
            for a in ((0, 1, 2), (0, 2, 3)):
                T, D = uv[t[list(a)]] * size - 0.5, data[q[list(a)]]
                lo, hi = np.maximum(np.floor(T.min(0)).astype(int) - 1, 0), np.minimum(np.ceil(T.max(0)).astype(int) + 2, size)
                if (hi <= lo).any():
                    continue
                e1, e2 = T[1] - T[0], T[2] - T[0]
                det = e1[0] * e2[1] - e1[1] * e2[0]
                if abs(det) < 1e-9:
                    continue
                y, x = np.mgrid[lo[1]:hi[1], lo[0]:hi[0]]
                dx, dy = x - T[0, 0], y - T[0, 1]
                E1, E2 = c[q[a[1]]] - c[q[a[0]]], c[q[a[2]]] - c[q[a[0]]]
                run = np.r_[E1 * e2[1] - E2 * e1[1], E1 * e2[0] - E2 * e1[0]] / det * size     # d/du, and d/dv up the sheet
                b1, b2 = (dx * e2[1] - dy * e2[0]) / det, (dy * e1[0] - dx * e1[1]) / det
                b0 = 1 - b1 - b2
                ok = np.minimum(np.minimum(b0, b1), b2) > -1e-4 - 0.75 / max(np.sqrt(abs(det)), 1)
                ok &= ~have[y, x] | (np.minimum(np.minimum(b0, b1), b2) >= 0)
                if ok.any():
                    im[y[ok], x[ok]] = b0[ok, None] * D[0] + b1[ok, None] * D[1] + b2[ok, None] * D[2]
                    way[y[ok], x[ok]] = run
                    corner[y[ok], x[ok]], share[y[ok], x[ok]] = q[list(a)], np.clip(np.stack([b0[ok], b1[ok], b2[ok]], 1), 0, 1)
                    have[y[ok], x[ok]] = True
        self.have = have
        at = im[have]
        self.way, self.corner, self.share = way[have].reshape(-1, 2, 3), corner[have], share[have]
        self.share /= self.share.sum(1, keepdims=True)
        y, x = np.nonzero(have)
        self.at = np.stack([(x + 0.5) / size, 1 - (y + 0.5) / size], 1)
        self.p, self.n = at[:, :3].astype("f8"), at[:, 3:6]
        self.lips, self.ears, self.fnail, self.tnail = (at[:, 6 + k] for k in range(4))
        self.q = self.head.to(self.p).astype("f4")
        self.x = np.abs(self.p[:, 0])
        j = self.joint
        top, neck = j["head"][2], j["neck_01"][2]
        self.on_head = step(neck + 0.04, top - 0.03, self.p[:, 2]) * (self.x < 0.13)
        self.on_face = step(neck - 0.07, neck + 0.03, self.p[:, 2]) * step(0.17, 0.12, self.x)      # with the jaw and the neck
        # how far down each limb a texel is: 0 at the shoulder or hip, 1 at the wrist or ankle, on to 2 at the tips
        m = np.array([1.0, 1, 1])
        P = np.c_[self.x, self.p[:, 1:]] * m

        def limb(a, b, c, tip, only):
            A, C = j[a + "_l"], j[c + "_l"]
            t = ((P - A) @ (C - A)) / ((C - A) @ (C - A))
            over = np.clip(((P - C) @ (C - A)) / np.linalg.norm(C - A) / tip, 0, 1)
            return np.where(only, np.clip(t, 0, 1) + over * (t > 1), 0)
        arm = (self.x > j["upperarm_l"][0] * 0.98) & (self.p[:, 2] > j["thigh_l"][2] - 0.55) & (self.p[:, 2] > j["pelvis"][2] - 0.03 - 10 * (self.x > 0.36))
        self.arm = limb("upperarm", "lowerarm", "hand", 0.18, arm)
        leg = self.p[:, 2] < j["thigh_l"][2]
        leg &= ~arm
        self.leg = np.where(leg, np.clip((j["thigh_l"][2] - self.p[:, 2]) / (j["thigh_l"][2] - j["foot_l"][2]), 0, 1), 0)
        self.toes = np.where(leg & (self.leg > 0.93), np.clip((j["foot_l"][1] - self.p[:, 1]) / 0.20, 0, 1), 0)
        self.front = np.clip(-self.n[:, 1], -1, 1)
        hand = self.arm > 1.0
        k = {f: j[f + "_01_l"] for f in ("index", "middle", "pinky")}
        back = np.cross(k["pinky"] - k["index"], k["middle"] - j["hand_l"])
        back /= np.linalg.norm(back)
        back = back if back[2] > 0 else -back
        side = np.c_[np.sign(self.p[:, 0]) * self.n[:, 0], self.n[:, 1:]] @ back
        self.on_arm = step(0.0, 0.28, self.arm + 0.05 * noise(self.p, 0.03, 90, 2))
        self.palm = np.where(hand, step(0.05, -0.45, side), 0)
        self.sole = np.where((self.leg > 0.95), step(-0.35, -0.75, self.n[:, 2]), 0)
        self.knuckle = np.zeros(len(self.p))
        for f in ("index", "middle", "ring", "pinky", "thumb"):
            for b, w in (("_01_l", 0.011), ("_02_l", 0.0085), ("_03_l", 0.007)):
                if f + b in j:
                    self.knuckle += np.exp(-((P - j[f + b]) ** 2).sum(1) / w ** 2 / 1.6) * step(-0.1, 0.5, side) * hand

    def near(self, points):
        """Head texels' distance (the head's centimetres) to a line through these places, either side."""
        q = np.c_[np.abs(self.q[:, 0]), self.q[:, 1:]]
        far = np.full(len(q), 1e3, "f4")
        some = self.on_head > 0
        d = far[some]
        P = np.array(points, "f4")
        # a smooth curve through them
        t = np.linspace(0, len(P) - 1, 10 * len(P))
        i = np.minimum(t.astype(int), len(P) - 2)
        a, b, c, e = P[np.maximum(i - 1, 0)], P[i], P[i + 1], P[np.minimum(i + 2, len(P) - 1)]
        f = (t - i)[:, None]
        L = 0.5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - e) * f ** 2 + (3 * b - a - 3 * c + e) * f ** 3)
        for u, v in zip(L[:-1], L[1:]):
            w = v - u
            s = np.clip(((q[some] - u) @ w) / max(w @ w, 1e-9), 0, 1)
            d = np.minimum(d, np.linalg.norm(q[some] - u - s[:, None] * w, axis=1))
        far[some] = d
        return far

    def cells(self, cell, seed=0, share=1.0):
        """The skin in little plates about `cell` metres across: how far inside its plate a texel is (0 on the crease), and the
        plate's own number."""
        from scipy.spatial import cKDTree
        r = np.random.default_rng(seed)
        area = 1.9
        pick = r.choice(len(self.p), int(area / cell ** 2 * 1.7), replace=True)
        s = self.p[pick]
        near = cKDTree(s).query_pairs(cell * 0.62, output_type="ndarray")
        drop = np.zeros(len(s), bool)
        for a, b in near:                     # even out: no two seeds on top of each other
            if not drop[a] and not drop[b]:
                drop[b] = True
        s = s[~drop]
        d, i = cKDTree(s).query(self.p, k=2, workers=-1)
        return np.clip((d[:, 1] - d[:, 0]) / cell, 0, 1).astype("f4"), (i[:, 0] * 0.6180339 % 1).astype("f4")

    def paint(self, values):
        """Texels back on the sheet, their edges carried out over the gaps between islands."""
        from scipy.ndimage import distance_transform_edt
        im = np.zeros((self.size, self.size, values.shape[1]), "f4")
        im[self.have] = values
        i = distance_transform_edt(~self.have, return_distances=False, return_indices=True)
        return im[i[0], i[1]]


# ---------------------------------------------------------------- folds of the face, in the head's centimetres
FOREHEAD = [[(0, -0.6, 4.0 + k * 1.05), (2.4, 0.2, 4.25 + k * 1.05), (4.6, 2.0, 3.9 + k * 1.0)] for k in range(4)]
FROWN = [[(0.75, -0.7, 1.4), (0.95, -0.8, 2.6), (0.8, -0.5, 3.7)], [(0.2, -0.8, 1.8), (0.25, -0.8, 2.9)]]
NOSE = [[(0, -1.0, -0.2 - 0.55 * k), (0.9, -0.5, 0.05 - 0.6 * k), (1.5, 0.3, 0.1 - 0.6 * k)] for k in range(3)]
SMILE = [[(1.75, -0.7, -3.3), (2.7, 0.1, -4.6), (3.25, 0.7, -6.4), (3.1, 0.9, -8.0)]]
CROW = [[(4.7, 1.9, 0.0), (5.7, 3.0, 0.9)], [(4.75, 1.9, -0.3), (5.95, 3.3, -0.1)], [(4.7, 1.9, -0.6), (5.8, 3.2, -1.1)]]
BAGS = [[(1.6, 0.0, -1.3), (3.2, -0.1, -1.85), (4.6, 1.2, -1.2)], [(1.9, 0.1, -2.1), (3.4, 0.2, -2.7), (4.8, 1.8, -1.9)]]
CHIN = [[(0, -0.4, -8.6), (1.3, -0.1, -8.8), (2.2, 0.6, -9.3)]]
NECK = [[(0, 4.5, -13.2 - 1.7 * k), (4.0, 5.5, -13.0 - 1.7 * k), (6.0, 8.5, -12.4 - 1.7 * k)] for k in range(3)]


# How even a race's face is: 1 a person's clear skin in another colour, 0 a hide with its patches, plates and deep folds.
EVEN = dict(orc=0.25, imp=0.7, drow=1.0, delver=0.9, ash=0.9, war=1.0, frost=1.0)


def folds(s, sets, wide):
    """All these lines pressed in at once: 0 none, 1 at a line's bottom, broken up a little along the way. On a smooth-faced race
    they are wide and faint: a thin deep line on a young face is a scar, and age draws its own (SkinRules)."""
    even = EVEN[s.race]
    wide = wide * (1 + 1.2 * even)
    out = np.zeros(len(s.p), "f4")
    rough = 0.75 + 0.45 * noise(s.p, 0.012, 77)
    for lines, k in sets:
        for line in lines:
            out = np.maximum(out, k * bump(s.near(line), wide) * rough)
    return np.clip(out, 0, 1) * (1 - 0.62 * even)


def patchy(s, m, cell, seed, hard=0.10):
    """A soft mask made of patches with real edges, small islands before them: skin's mottling is sharp, never blurred paint.
    On the face (and most of the way on the body of the smoothest) it evens out to a faint cloud as far as the race's face is a smooth one (EVEN): patches there read as dirt."""
    n = 0.5 + 0.5 * noise(s.p, cell, seed, 4, 0.62)
    even = EVEN[s.race] * (s.on_face + (1 - s.on_face) * (0.65 if EVEN[s.race] > 0.8 else 0))     # a smooth race's body is nearly as clear
    return step(-hard, hard, m - n) * (1 - even) + step(-0.6, 0.6, m - 0.5 - 0.35 * (n - 0.5)) * even


# ---------------------------------------------------------------- the races: (R, G, B, A) by texel
def orc(s):
    leather, own = s.cells(0.0066, 1)
    fine, _ = s.cells(0.0022, 2)
    back = step(0.1, 0.8, -s.front) * (1 - s.on_head * 0.3)
    outer = step(0.0, 0.7, np.sign(s.p[:, 0]) * s.n[:, 0]) * s.on_arm
    shoulder = step(s.joint["upperarm_l"][2] - 0.10, s.joint["upperarm_l"][2] + 0.09, s.p[:, 2]) * (1 - s.on_head)
    brow = bump(s.near([(0, -0.8, 2.4), (3.0, -0.4, 2.6), (5.2, 2.0, 2.2)]), 1.1)
    socket = bump(s.near([(1.6, 0.4, -0.4), (3.2, 0.2, -0.8), (4.6, 1.4, -0.4)]), 1.1)
    crown = step(2.0, 9.0, s.q[:, 2] + 0.35 * s.q[:, 1]) * s.on_head
    dark = np.clip(0.50 * back + 0.42 * outer + 0.45 * shoulder + 0.6 * brow + 0.65 * socket + 0.45 * crown + 0.42 * step(0.85, 1.25, s.arm) + 0.45 * step(0.6, 1, s.leg), 0, 1)
    dark = 0.62 * patchy(s, dark * 0.78, 0.045, 5) + 0.30 * patchy(s, dark * 0.62 + 0.12, 0.013, 6) + 0.25 * socket + 0.30 * s.knuckle
    belly = step(0.2, 0.9, s.front) * (1 - s.on_head) * (1 - s.on_arm) + 0.52 * s.on_arm * (1 - outer)
    jaw = step(-6.0, -10.5, s.q[:, 2]) * step(8.0, 3.0, s.q[:, 1]) * s.on_head
    pale = np.clip(0.75 * belly + 0.55 * jaw + 0.9 * s.palm + 0.9 * s.sole, 0, 1)
    pale = 0.65 * patchy(s, pale * 0.8, 0.035, 9) * pale + 0.35 * pale
    nose = bump(s.near([(0, -2.2, -3.4), (1.2, -1.2, -3.8)]), 1.2)
    blood = np.clip(0.95 * s.lips + 0.45 * nose + 0.45 * s.ears * step(0.4, 0.9, noise(s.p, 0.03, 3) * 0.3 + 0.6) + 0.5 * s.knuckle + 0.35 * socket + 0.25 * s.palm, 0, 1)
    f = folds(s, ((FOREHEAD, 0.95), (FROWN, 1.0), (NOSE, 0.85), (SMILE, 0.9), (CROW, 0.7), (BAGS, 0.75), (CHIN, 0.7), (NECK, 0.8)), 0.16)
    f = np.maximum(f, 0.55 * folds(s, ((FOREHEAD, 0.95), (FROWN, 1.0), (NOSE, 0.85), (SMILE, 0.9), (NECK, 0.8)), 0.42))
    nape = step(5.0, 10.0, s.q[:, 1]) * step(-3.0, -8.0, s.q[:, 2]) * step(-26, -16, s.q[:, 2])
    much = np.clip(0.06 + 0.55 * back * (1 - s.on_head) + 0.6 * shoulder + 0.55 * outer + 0.7 * nape + 0.35 * brow, 0, 1) * (1 - 0.8 * s.lips) * (1 - 0.6 * belly)
    much = much * (0.45 + 0.55 * patchy(s, np.full(len(s.p), 0.62), 0.05, 7, 0.25))
    plate = step(0.0, 0.55, leather + 0.10 * noise(s.p, 0.003, 8)) * (0.70 + 0.3 * own)
    pore = step(0.02, 0.45, fine) - 0.62
    relief = 0.5 + 0.19 * much * (plate - 0.60) + 0.085 * pore * (0.6 + 0.4 * noise(s.p, 0.018, 13)) - 0.40 * f + 0.07 * noise(s.p, 0.012, 4, 3)
    return dark, blood, pale, relief


def imp(s):
    scale, own = s.cells(0.0040, 11)
    fine, _ = s.cells(0.0021, 12)
    # soot from the hands up the arms and from the feet up the legs, its edge in tongues like something burnt
    lick = 0.20 * noise(s.p * np.array([1, 1, 0.45]), 0.030, 14, 4, 0.6)
    hands = step(0.62, 1.02, s.arm + lick) * (s.arm > 0)
    feet = step(0.58, 0.96, s.leg + lick) * (s.leg > 0)
    tips = s.ears * step(6.5, 13.0, np.abs(s.q[:, 0]) * 0.3 + s.q[:, 1] * 0.35 + s.q[:, 2] + 4 + 6 * lick)
    ridge = bump(s.near([(1.5, -0.4, 2.8), (2.4, 0.3, 4.5), (3.1, 1.4, 6.0), (3.6, 2.7, 7.6)]), 1.0)
    socket = bump(s.near([(1.4, 0.4, 0.2), (3.1, 0.2, 0.75), (4.9, 1.5, 0.7), (5.9, 2.7, 1.5)]), 0.75) + 0.8 * bump(s.near([(1.8, 0.2, -0.7), (3.2, 0.0, -0.9), (4.6, 1.3, -0.4)]), 0.5)
    spine = bump(s.p[:, 0], 0.035) * step(0.2, 0.7, -s.front) * (1 - s.on_head) * (s.leg == 0)
    shoulder = step(s.joint["upperarm_l"][2] - 0.02, s.joint["upperarm_l"][2] + 0.10, s.p[:, 2]) * (1 - s.on_head) * step(0.10, 0.2, s.x)
    dark = np.clip(np.maximum(hands, feet) * 0.95 + 0.9 * tips + 0.75 * patchy(s, ridge * 0.9, 0.006, 21) + 0.62 * np.clip(socket, 0, 1) + 0.6 * patchy(s, spine * 0.9, 0.012, 22) + 0.45 * patchy(s, shoulder * 0.62, 0.010, 23), 0, 1)
    freckle = patchy(s, 0.17 + 0.16 * step(0.3, 0.6, s.arm) + 0.10 * shoulder, 0.0048, 24, 0.05) * (1 - s.lips)
    dark = np.maximum(dark, 0.40 * freckle)
    throat = step(0.1, 0.8, s.front) * (1 - s.on_head) * (1 - s.on_arm) * step(0.9, 0.3, s.leg) + 0.6 * step(-6.5, -11.0, s.q[:, 2]) * s.on_head * step(8, 3, s.q[:, 1])
    pale = np.clip(throat, 0, 1)
    pale = pale * (0.15 + 0.45 * patchy(s, pale * 0.75, 0.03, 25)) + 0.35 * bump(s.near([(4.6, 2.4, -2.4), (6.0, 4.0, -1.2)]), 0.8)
    blood = np.clip(0.9 * s.lips + 0.6 * s.ears * (1 - tips) + 0.5 * bump(s.near([(0, -2.2, -3.2), (0.9, -1.4, -3.5)]), 1.0) + 0.45 * bump(s.near([(3.6, 1.0, -3.6), (4.8, 2.4, -4.0)]), 1.3), 0, 1)
    f = folds(s, ((FROWN, 0.8), (SMILE, 0.45), (CROW, 0.45), (BAGS[:1], 0.4), (NECK, 0.35)), 0.13)
    much = np.clip(0.16 + 1.0 * np.maximum(hands, feet) + 0.9 * ridge + 0.7 * spine + 0.6 * shoulder, 0, 1) * (1 - 0.9 * s.lips) * (1 - 0.7 * np.maximum(s.palm, s.sole))
    plate = step(0.02, 0.30, scale) * (0.75 + 0.25 * own)
    relief = 0.5 + 0.30 * much * (plate - 0.6) + 0.06 * noise(s.p, 0.010, 26, 3) + 0.055 * (1 - 0.6 * s.on_head) * (step(0.02, 0.4, fine) - 0.6) - 0.34 * f + 0.35 * s.knuckle * 0.2
    return dark, blood, pale, relief


def drow(s):
    fine, own = s.cells(0.0022, 31)
    # a smoke round the eyes, darker lips, dark fingertips and ear tips; the light catches bone
    lid = bump(s.near([(1.5, 0.3, 0.15), (3.1, 0.1, 0.62), (4.8, 1.4, 0.68), (5.8, 2.6, 1.2)]), 0.33)
    under = bump(s.near([(1.7, 0.2, -0.7), (3.2, 0.0, -0.95), (4.6, 1.2, -0.4)]), 0.5)
    tips = s.ears * step(7.0, 15.0, np.abs(s.q[:, 0]) * 0.3 + s.q[:, 1] * 0.5 + s.q[:, 2] + 3)
    finger = step(1.35, 1.95, s.arm + 0.12 * noise(s.p, 0.014, 33, 2)) + step(0.55, 1.0, s.toes)
    vein = np.abs(noise(s.p + 0.006 * np.c_[noise(s.p, 0.02, 41), noise(s.p, 0.02, 42), noise(s.p, 0.02, 43)], 0.034, 34, 2, 0.45))
    vein = step(0.050, 0.0, vein) * step(-0.1, 0.5, noise(s.p, 0.07, 35))
    dark = np.clip(0.68 * lid + 0.42 * under + 0.75 * tips + 0.70 * np.clip(finger, 0, 1) * (1 - 0.5 * s.palm) + 0.16 * s.lips + 0.18 * patchy(s, np.full(len(s.p), 0.42), 0.02, 36) + 0.16 * vein * (1 - s.on_head * 0.7), 0, 1)
    dark = dark + 0.30 * step(0.2, 0.9, -s.front) * (1 - s.on_head) * 0.5
    bone = bump(s.near([(4.3, 1.8, -1.9), (5.9, 3.6, -1.1)]), 0.8) + 0.8 * bump(s.near([(0, -1.6, -0.6), (0, -2.3, -2.8)]), 0.45) + 0.45 * bump(s.near([(0, -0.6, 3.2), (0, -0.3, 6.0)]), 1.8) + 0.6 * bump(s.near([(0, -0.6, -9.8), (0.6, -0.5, -9.9)]), 0.9)
    pale = np.clip(0.22 * bone + 0.75 * s.palm + 0.75 * s.sole + 0.26 * step(0.3, 0.9, s.front) * (1 - s.on_head) + 0.16 * patchy(s, np.full(len(s.p), 0.40), 0.028, 37), 0, 1)
    blood = np.clip(0.55 * s.lips + 0.35 * s.ears * (1 - tips) + 0.4 * bump(s.near([(0, -2.3, -3.2), (1.0, -1.3, -3.5)]), 0.8) + 0.55 * s.knuckle + 0.07 * bump(s.near([(3.9, 1.2, -3.0), (5.0, 2.6, -3.0)]), 1.6) + 0.3 * under, 0, 1)
    f = folds(s, ((FROWN[:1], 0.25), (SMILE, 0.14), (CROW, 0.18), (BAGS[:1], 0.12), (NECK, 0.25)), 0.12)
    relief = 0.5 + 0.04 * noise(s.p, 0.011, 38, 3) + 0.022 * (step(0.02, 0.45, fine) - 0.6) * (1 - 0.7 * s.lips) - 0.26 * f + 0.03 * vein
    return dark, blood, pale, relief


def delver(s):
    fine, own = s.cells(0.0030, 51)
    flake, flake_own = s.cells(0.0085, 52)
    callus = np.clip(step(1.0, 1.35, s.arm) * (0.45 + 0.55 * s.palm) + 0.9 * s.sole + 0.6 * step(0.5, 1, s.toes) + 0.8 * s.knuckle, 0, 1)
    socket = bump(s.near([(1.5, 0.3, -0.9), (3.2, 0.0, -1.4), (4.8, 1.4, -0.7)]), 0.9)
    dark = 0.75 * patchy(s, callus * 0.8, 0.010, 53) + 0.5 * socket + 0.30 * patchy(s, np.full(len(s.p), 0.28), 0.018, 54)
    nose = bump(s.near([(0, -2.2, -3.2), (1.3, -1.0, -3.7)]), 1.3)
    blood = np.clip(0.75 * s.lips + 0.8 * nose + 0.8 * s.ears + 0.6 * s.knuckle + 0.45 * bump(s.near([(3.4, 0.8, -3.4), (4.8, 2.2, -3.6)]), 1.5) + 0.35 * step(1.3, 1.8, s.arm) + 0.5 * socket, 0, 1)
    pale = np.clip(0.4 * step(0.2, 0.9, s.front) * (1 - s.on_head) + 0.35 * patchy(s, np.full(len(s.p), 0.42), 0.024, 55), 0, 1)
    f = folds(s, ((FOREHEAD, 0.7), (FROWN, 0.6), (SMILE, 0.8), (CROW, 0.8), (BAGS, 0.8), (NECK, 0.8), (CHIN, 0.4)), 0.15)
    relief = 0.5 + 0.022 * (step(0.02, 0.4, fine) - 0.6) + 0.10 * callus * (step(0.0, 0.2, flake) * (0.6 + 0.4 * flake_own) - 0.5) - 0.38 * f
    return dark, blood, pale, relief


def ash(s):
    crack, own = s.cells(0.021, 61)
    fine, _ = s.cells(0.0036, 62)
    line = step(0.075, 0.0, crack + 0.05 * noise(s.p, 0.006, 63))
    where = np.clip(0.55 * step(0.2, 0.9, s.arm) + 0.55 * step(0.3, 0.9, s.leg) + 0.5 * step(0.2, 0.8, -s.front) * (1 - s.on_head) + 0.30 * step(4.0, 8.5, s.q[:, 2]) * s.on_head + 0.10, 0, 1)
    broken = patchy(s, where * 0.75, 0.045, 64, 0.30)
    socket = bump(s.near([(1.4, 0.4, 0.2), (3.1, 0.2, 0.6), (4.8, 1.4, 0.2)]), 0.8) + bump(s.near([(1.7, 0.2, -0.8), (3.2, 0.0, -1.1), (4.6, 1.2, -0.6)]), 0.8)
    hollow = bump(s.near([(4.4, 2.6, -4.2), (4.6, 3.4, -6.2)]), 1.4) + bump(s.near([(5.6, 4.0, 2.6), (5.7, 4.2, 4.6)]), 1.2)
    dark = np.clip(0.55 * line * broken + 0.65 * np.clip(socket, 0, 1) + 0.35 * hollow + 0.45 * step(1.2, 1.9, s.arm) + 0.35 * s.lips + 0.24 * patchy(s, np.full(len(s.p), 0.40), 0.012, 65, 0.22), 0, 1)
    pale = np.clip(0.42 * patchy(s, np.full(len(s.p), 0.38) + 0.18 * step(0.3, 0.9, s.n[:, 2]), 0.011, 66, 0.24) + 0.4 * s.palm + 0.25 * broken * own, 0, 1)
    blood = np.clip(0.35 * s.lips + 0.35 * s.ears + 0.55 * bump(s.near([(1.6, 0.0, -0.5), (3.2, -0.1, -0.75), (4.5, 1.1, -0.3)]), 0.35) + 0.25 * s.knuckle, 0, 1)
    f = folds(s, ((FOREHEAD, 0.45), (FROWN, 0.6), (SMILE, 0.8), (CROW, 0.6), (BAGS, 0.8), (NECK, 0.6)), 0.13)
    relief = 0.5 - 0.22 * line * broken + 0.022 * (step(0.02, 0.4, fine) - 0.6) - 0.36 * f
    return dark, blood, pale, relief


def war(s):
    fine, own = s.cells(0.0028, 71)
    vein = np.abs(noise(s.p + 0.008 * np.c_[noise(s.p, 0.03, 81), noise(s.p, 0.03, 82), noise(s.p, 0.03, 83)], 0.060, 74, 1))
    vein = step(0.055, 0.0, vein) * np.clip(step(0.15, 0.5, s.arm) * (1 - s.palm) + 0.5 * step(0.4, 0.9, s.leg), 0, 1)
    socket = bump(s.near([(1.6, 0.2, -0.6), (3.2, 0.0, -0.9), (4.6, 1.3, -0.4)]), 0.8)
    dark = np.clip(0.35 * socket + 0.22 * patchy(s, np.full(len(s.p), 0.36), 0.02, 75) + 0.20 * vein, 0, 1)
    blood = np.clip(0.8 * s.lips + 0.5 * s.ears + 0.7 * s.knuckle + 0.35 * bump(s.near([(0, -2.2, -3.2), (3.8, 1.0, -3.2)]), 1.6) + 0.25 * step(-10, -14, s.q[:, 2]) * step(-20, -15, s.q[:, 2]), 0, 1)
    pale = 0.30 * patchy(s, np.full(len(s.p), 0.40), 0.03, 76) + 0.4 * s.palm
    f = folds(s, ((FOREHEAD, 0.45), (FROWN, 0.8), (SMILE, 0.5), (CROW, 0.35), (NECK, 0.35)), 0.13)
    relief = 0.5 + 0.028 * (step(0.02, 0.4, fine) - 0.6) - 0.34 * f + 0.10 * vein
    return dark, blood, pale, relief


def frost(s):
    fine, own = s.cells(0.0032, 91)
    chap = bump(s.near([(3.4, 0.6, -3.0), (5.2, 2.6, -2.6)]), 1.6)
    nose = bump(s.near([(0, -2.2, -3.2), (1.2, -1.0, -3.7)]), 1.3)
    blood = np.clip(0.6 * s.lips + 0.30 * patchy(s, chap * 0.62, 0.006, 92) + 0.12 * chap + 0.45 * nose + 0.8 * s.ears + 0.6 * s.knuckle + 0.3 * step(1.2, 1.7, s.arm), 0, 1)
    dark = np.clip(0.30 * patchy(s, np.full(len(s.p), 0.36), 0.02, 93) + 0.45 * step(1.1, 1.6, s.arm) * (1 - s.palm) + 0.4 * step(0.4, 1, s.toes), 0, 1)
    pale = np.clip(0.35 * patchy(s, np.full(len(s.p), 0.42), 0.026, 94) + 0.4 * s.palm, 0, 1)
    f = folds(s, ((FOREHEAD, 0.6), (FROWN, 0.6), (SMILE, 0.7), (CROW, 0.9), (BAGS, 0.6), (NECK, 0.5)), 0.14)
    relief = 0.5 + 0.024 * (step(0.02, 0.4, fine) - 0.6) - 0.36 * f
    return dark, blood, pale, relief


RULES = dict(orc=orc, imp=imp, drow=drow, delver=delver, ash=ash, war=war, frost=frost)
# As the game has them (RaceArt.h): the skin as made (the person's own slider), its dark, its pale, how blood tints it. sRGB.
COLOURS = {
    "orc": dict(skin=(0.43, 0.45, 0.33), dark=(0.23, 0.255, 0.185), pale=(0.57, 0.545, 0.42), blood=(1.18, 0.70, 0.66), relief=0.9, rough=1.22),
    "imp": dict(skin=(0.49, 0.185, 0.15), dark=(0.125, 0.085, 0.083), pale=(0.60, 0.31, 0.225), blood=(1.12, 0.62, 0.56), relief=0.8, rough=1.08),
    "drow": dict(skin=(0.310, 0.290, 0.325), dark=(0.140, 0.128, 0.155), pale=(0.440, 0.425, 0.460), blood=(1.22, 0.86, 1.00), relief=0.6, rough=1.10),
    "delver": dict(skin=(0.62, 0.59, 0.575), dark=(0.36, 0.33, 0.32), pale=(0.70, 0.68, 0.66), blood=(1.22, 0.78, 0.74), relief=0.8, rough=1.05),
    "ash": dict(skin=(0.44, 0.45, 0.465), dark=(0.21, 0.215, 0.235), pale=(0.60, 0.60, 0.60), blood=(1.25, 0.72, 0.72), relief=0.8, rough=1.12),
    "war": dict(skin=(0.72, 0.565, 0.47), dark=(0.45, 0.33, 0.28), pale=(0.80, 0.66, 0.57), blood=(1.16, 0.80, 0.74), relief=0.7, rough=1.0),
    "frost": dict(skin=(0.72, 0.60, 0.53), dark=(0.42, 0.32, 0.28), pale=(0.80, 0.71, 0.66), blood=(1.20, 0.74, 0.70), relief=0.8, rough=1.02),
}


def linear(c):
    c = np.asarray(c, "f4")
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4).astype("f4")


def seen(tinted, detail, sheet, race, amount=1.0):
    """The race's colour over a person's own skin: `tinted` is the material's skin in the person's colour (linear), `detail` the scan's
    lightness against its average."""
    k = COLOURS[race]
    d, w, p, h = (sheet[..., i:i + 1] for i in range(4))
    c = tinted
    c = c + (linear(k["pale"]) * detail - c) * p * 0.85 * amount
    c = c + (linear(k["dark"]) * detail - c) * d * 0.90 * amount
    c = c * (1 + (np.array(k["blood"], "f4") - 1) * w * amount)
    return c * (1 + np.clip((h - 0.5) * 1.5, -0.55, 0.22) * amount)


def main(data, out, races):
    from PIL import Image
    human = mh_builds.Human(data)
    s = Sheet(human)
    os.makedirs(out, exist_ok=True)
    for race in races or RULES:
        s.race = race
        v = np.stack([np.asarray(x, "f4") for x in RULES[race](s)], 1)
        levels = np.array([63, 31, 63, 63], "f4")       # as many as show: a picture half the size
        im = (np.round(np.clip(s.paint(v), 0, 1) * levels) / levels * 255 + 0.5).astype("u1")
        Image.fromarray(im, "RGBA").save(os.path.join(out, f"T_Race{race.capitalize()}.png"), compress_level=9)
        print(race, [round(float(x), 3) for x in v.mean(0)], flush=True)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "..", "..", "assets", "mh_races"), sys.argv[3:])
