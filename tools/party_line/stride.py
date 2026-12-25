"""How the Guess moves (docs/design/party-line.md "How it moves"): its skeleton posed by the game's own foot solver (LegGait), in
numpy. moves.py makes the game's clips with it, film.py the film, check_moves.py looks for sliding feet, jumps and clipping.

Model space: metres, faces -Y, its left is +X. A pose is one turn (3x3, in model axes, about the bone's joint) for each bone,
and a shift for the lips."""
import ctypes
import json
import math
import os
import sys

import bpy  # noqa: F401  mathutils comes with it
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../insects"))
import gait  # noqa: E402

RULES = json.load(open(os.path.join(HERE, "guess_gait.json")))
LEGS = ("FrontL", "FrontR", "BackL", "BackR")
PARTS = ("Upper", "Mid", "Fore", "Hand")
A3, A12, A14 = ctypes.c_float * 3, ctypes.c_float * 12, ctypes.c_float * 14


def rot(axis, deg):
    """A turn about X, Y, Z or a vector, degrees."""
    a = np.array({"X": (1, 0, 0), "Y": (0, 1, 0), "Z": (0, 0, 1)}[axis] if isinstance(axis, str) else axis, float)
    a = a / max(np.linalg.norm(a), 1e-12)
    t = math.radians(deg)
    k = np.array(((0, -a[2], a[1]), (a[2], 0, -a[0]), (-a[1], a[0], 0)))
    return np.eye(3) + math.sin(t) * k + (1 - math.cos(t)) * k @ k


def between(a, b):
    """The shortest turn that takes direction a to b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    v, c = np.cross(a, b), float(a @ b)
    if c < -0.9999:
        return rot(np.cross(a, (0.3, 0.2, 0.9)), 180)
    k = np.array(((0, -v[2], v[1]), (v[2], 0, -v[0]), (-v[1], v[0], 0)))
    return np.eye(3) + k + k @ k / (1 + c)


def ease(keys, t):
    """Between [time, value] keys, smooth through them (monotone cubic): no stops on the way that nobody asked for."""
    ks = [k[0] for k in keys]
    if t <= ks[0]:
        return np.array(keys[0][1], float)
    if t >= ks[-1]:
        return np.array(keys[-1][1], float)
    v = [np.array(k[1], float) for k in keys]
    i = max(j for j in range(len(ks)) if ks[j] <= t)

    def slope(j):
        if j == 0 or j == len(ks) - 1:
            return v[0] * 0
        a, b = (v[j] - v[j - 1]) / (ks[j] - ks[j - 1]), (v[j + 1] - v[j]) / (ks[j + 1] - ks[j])
        same = a * b > 0
        return np.where(same, 2 * a * b / np.where(same, a + b, 1), 0)
    h = ks[i + 1] - ks[i]
    s = (t - ks[i]) / h
    return (2 * s ** 3 - 3 * s * s + 1) * v[i] + (s ** 3 - 2 * s * s + s) * h * slope(i) + (3 * s * s - 2 * s ** 3) * v[i + 1] + (s ** 3 - s * s) * h * slope(i + 1)


class Rig:
    def __init__(self, folder):
        d = np.load(os.path.join(folder, "Body.npz"))
        self.d = d
        self.names = [str(n) for n in d["names"]]
        self.at = {n: i for i, n in enumerate(self.names)}
        self.parent, self.head, self.tail = d["parents"], d["head"].astype(float), d["tail"].astype(float)
        self.P, self.F, self.I, self.W = d["P"].astype(float), d["F"], d["I"], d["W"].astype(float)
        self.mid, self.right, self.up, self.front = (d[k].astype(float) for k in ("mid", "right", "up", "front"))
        self.under = {}                                   # a leg's place on the ground: the middle of its fingertips
        self.fingers, self.tips = {}, {}
        for leg in LEGS:
            tips = [i for i, n in enumerate(self.names) if n.startswith(leg + "_F") and n.endswith("b")]
            c = self.tail[tips].mean(0) * 0.7 + self.head[self.at[leg + "_Hand"]] * 0.3
            self.tips[leg] = np.concatenate([self.tail[tips], self.head[tips]])
            self.under[leg] = np.array((c[0], c[1], 0.0))
        for hand in LEGS + ("Fifth",):
            out = []
            h = self.at[hand + "_Hand"]
            for i, n in enumerate(self.names):
                if n.startswith(hand + "_F") and n.endswith("a"):
                    way = self.tail[i] - self.head[i]
                    out.append((i, i + 1, np.cross(way, (0, 0, 1)) / np.linalg.norm(np.cross(way, (0, 0, 1)))))
            self.fingers[hand] = out
            assert out and h

    def rest(self):
        n = len(self.names)
        return np.tile(np.eye(3), (n, 1, 1)), np.zeros((n, 3))

    def world(self, R, T, B, O):
        """Every bone's turn and joint in the world, from its own turns; the body's axes B (3x3) and place O."""
        n = len(self.names)
        G, J = np.empty((n, 3, 3)), np.empty((n, 3))
        for i in range(n):
            p = self.parent[i]
            if p < 0:
                J[i], G[i] = O + B @ (self.head[i] + T[i]), B @ R[i]
            else:
                J[i], G[i] = J[p] + G[p] @ (self.head[i] - self.head[p] + T[i]), G[p] @ R[i]
        return G, J

    def skin(self, G, J, which=None):
        """The body's points in the world."""
        P, I, W = (self.P, self.I, self.W) if which is None else (self.P[which], self.I[which], self.W[which])
        out = np.zeros_like(P)
        for k in range(4):
            i = I[:, k]
            out += W[:, k, None] * (J[i] + np.einsum("nij,nj->ni", G[i], P - self.head[i]))
        return out


class Runner:
    """The creature on its way: `step(seconds, place, yaw, pose)` gives every bone's place in the world."""

    def __init__(self, rig, ground=lambda x, y: 0.0, rules=RULES, cord=True):
        self.rig, self.ground = rig, ground
        self.lib = gait.library()
        for f in ("leg_bow", "leg_throw"):
            getattr(self.lib, f).restype = ctypes.c_float
        for k, v in rules.items():
            assert self.lib.leg_rule(k.encode(), ctypes.c_float(float(v))), k
        flat, side, pair = [], [], []
        for i, leg in enumerate(LEGS):
            pts = [rig.head[rig.at[f"{leg}_{p}"]] for p in PARTS] + [rig.under[leg]]
            for p in pts:
                flat += [-p[1], p[0], p[2]]
            side.append(int(leg.endswith("L"))), pair.append(i // 2)
        self.fn = gait.GROUND(self._ground)
        self.h = ctypes.c_void_p(self.lib.leg_new(4, 5, (ctypes.c_float * len(flat))(*flat), (ctypes.c_int * 4)(*side), (ctypes.c_int * 4)(*pair), self.fn))
        self.size = self.lib.leg_size
        self.own = {}                                     # legs a blow has taken: name: (how much 0..1, wrist in the body's space, turn of the hand)
        self.cord = Cord(rig) if cord else None
        self.placed = False

    def _ground(self, n, o):
        o[0], o[1], o[2] = n[0], n[1], self.ground(n[0], n[1])
        return 1

    @staticmethod
    def _frame(at, yaw):
        c, s = math.cos(yaw), math.sin(yaw)
        return A12(*at, c, s, 0, -s, c, 0, 0, 0, 1)

    def step(self, seconds, at, yaw, pose, extra=(np.eye(3), np.zeros(3)), hold=False):
        """`pose`: (turns, shifts) as the clip has them. `extra`: a turn and shift of the whole body on top, about its middle."""
        rig, lib = self.rig, self.lib
        if not self.placed:
            lib.leg_reset(self.h, self._frame(at, yaw))
            self.placed = True
        out = A12()
        lib.leg_step(self.h, ctypes.c_float(seconds), self._frame(at, yaw), int(hold), out)
        o, f, l, u = np.array(out, float).reshape(4, 3)
        B = np.stack([l, -f, u], 1)                       # model x is left, model -y ahead
        mid = rig.head[0]
        turn, shift = extra
        O = o + B @ (mid + shift - turn @ mid)
        B = B @ turn
        R, T = pose[0].copy(), pose[1]
        bow, throw = math.degrees(lib.leg_bow(self.h)), lib.leg_throw(self.h)
        for name, deg in (("Chest1", 0.30), ("Chest2", 0.20), ("Neck1", 0.08), ("Neck2", 0.10), ("Hind1", -0.45), ("Hind2", -0.4)):
            R[rig.at[name]] = rot("Z", bow * deg) @ R[rig.at[name]]
        for name, deg in (("Neck1", 15), ("Neck2", 12), ("Neck3", -16), ("Ear", -8)):        # it whips on a hard stop, and the ear stays level
            R[rig.at[name]] = rot("X", float(np.clip(throw, -1.4, 1.4)) * deg) @ R[rig.at[name]]
        G, J = rig.world(R, T, B, O)
        self.stands, self.frames = [], []
        for i, leg in enumerate(LEGS):
            self._leg(i, leg, R, G, J, B, O)
        if self.cord:
            self.cord.step(seconds, G, J)
        self.B, self.O = B, O
        return G, J

    def _leg(self, i, leg, R, G, J, B, O):
        rig, lib = self.rig, self.lib
        b = [rig.at[f"{leg}_{p}"] for p in PARTS]
        ff = A14()
        lib.leg_foot_frame(self.h, i, ff)
        v = np.array(ff, float)
        at, f, l, u = v[:12].reshape(4, 3)
        H = np.stack([l, -f, u], 1)
        wrist = at + H @ (rig.head[b[3]] - rig.under[leg])
        curl, stands = v[12], v[13] > 0.5
        much, own, hand, grip = self.own.get(leg, (0, None, None, 0))
        if much > 0:                                      # a blow has this hand: it leaves its hold and comes back to it
            wrist = wrist * (1 - much) + (O + B @ own) * much
            H = blend(H, B @ hand, much)
            curl = curl * (1 - much) + grip * much
            stands = False
            # Whatever it is doing, no finger goes through the floor.
            tips = wrist + (rig.tips[leg] - rig.head[b[3]]) @ H.T
            low = max(self.ground(x, y) + 0.004 - z for x, y, z in tips[:, :3])
            wrist = wrist + (0, 0, max(0.0, low))
        # The hip moves with the body; the rest is bent from how the clip has it to reach the wrist.
        pts = J[b].copy()
        hip = J[b[0]]
        buf = (ctypes.c_float * 12)(*pts.ravel())
        lib.leg_bend_to(self.h, 4, buf, A3(*wrist))
        if leg.startswith("Front"):                       # and round its own neck
            a, c = rig.at["Neck1"], rig.at["Ear"]
            lib.leg_turn_clear(4, buf, (ctypes.c_float * 6)(*J[a], *(J[c] + G[c] @ np.array((0, 0, 0.12)))), ctypes.c_float(0.135))
        new = np.array(buf, float).reshape(4, 3)
        new[0] = hip
        for k in range(3):
            G[b[k]] = between(pts[k + 1] - pts[k], new[k + 1] - new[k]) @ G[b[k]]
            J[b[k]] = new[k]
        G[b[3]], J[b[3]] = H, new[3]
        # Fingers gather in as the hand leaves the ground and are thrown wide to land.
        for a, c, axis in rig.fingers[leg]:
            G[a] = H @ rot(axis, -curl * RULES_TOES[0]) @ R[a]
            J[a] = J[b[3]] + H @ (rig.head[a] - rig.head[b[3]])
            G[c] = G[a] @ rot(axis, -curl * RULES_TOES[1]) @ R[c]
            J[c] = J[a] + G[a] @ (rig.head[c] - rig.head[a])
        self.stands.append(stands)
        self.frames.append((at, H, float(np.linalg.norm(new[3] - wrist))))


RULES_TOES = (34, 46)                                     # degrees a finger's two joints close when a hand gathers


def blend(a, b, t):
    q = b @ a.T
    ang = math.acos(max(-1, min(1, (np.trace(q) - 1) / 2)))
    if ang < 1e-5:
        return a
    ax = np.array((q[2, 1] - q[1, 2], q[0, 2] - q[2, 0], q[1, 0] - q[0, 1])) / (2 * math.sin(ang)) if ang < 3.13 else np.array((0, 0, 1.0))
    return rot(ax, math.degrees(ang * t)) @ a


class Cord:
    """The torn cord from its receiver: a string of points that hangs, trails and whips, and keeps out of the body."""

    def __init__(self, rig):
        self.b = [rig.at[f"Cord{i}"] for i in range(1, 8)]
        self.hand = rig.at["Fifth_Hand"]
        self.floor = np.array((0.012, 0.012, 0.014, 0.018, 0.05, 0.085))
        self.rig = rig
        self.rest = np.r_[rig.head[self.b], rig.tail[self.b[-1:]]]
        self.long = np.linalg.norm(np.diff(self.rest, axis=0), axis=1)
        self.p = None
        self.blocks = [(rig.at[n], r) for n, r in (("Chest1", 0.24), ("Chest2", 0.19), ("Fifth_Upper", 0.05), ("Fifth_Mid", 0.04), ("FrontL_Upper", 0.08), ("FrontL_Mid", 0.06), ("FrontR_Upper", 0.08), ("FrontR_Mid", 0.06))]

    def step(self, dt, G, J):
        h = self.hand
        root = J[h] + G[h] @ (self.rest[0] - self.rig.head[h])
        second = J[h] + G[h] @ (self.rest[1] - self.rig.head[h])
        if self.p is None:
            self.p = J[h] + (self.rest - self.rig.head[h]) @ G[h].T
            self.v = np.zeros_like(self.p)
        n = max(1, int(math.ceil(dt / 0.004)))
        a0, a1 = self.p[0].copy(), self.p[1].copy()
        s = dt / n
        for k in range(1, n + 1):
            q = self.p + self.v * s
            q[2:] += np.array((0, 0, -9.81)) * s * s
            q[0], q[1] = a0 + (root - a0) * k / n, a1 + (second - a1) * k / n
            for _ in range(5):
                for i in range(1, 7):
                    d = q[i + 1] - q[i]
                    c = np.linalg.norm(d)
                    e = d * (1 - self.long[i] / max(c, 1e-9))
                    if i == 1:
                        q[i + 1] -= e
                    else:
                        q[i] += e * 0.5
                        q[i + 1] -= e * 0.5
                for b, r in self.blocks:
                    a, z = J[b], J[b] + G[b] @ (self.rig.tail[b] - self.rig.head[b])
                    t = np.clip((q - a) @ (z - a) / ((z - a) @ (z - a)), 0, 1)
                    o = q - a - t[:, None] * (z - a)
                    m = np.linalg.norm(o, axis=1)
                    hit = m < r + 0.012
                    hit[:2] = False
                    q[hit] += o[hit] / m[hit, None] * (r + 0.012 - m[hit])[:, None]
                q[2:, 2] = np.maximum(q[2:, 2], self.floor)
            self.v = (q - self.p) / s * (1 - 2.2 * s)
            self.p = q
        g = G[h].copy()
        for i, b in enumerate(self.b):
            d0 = g @ (self.rest[i + 1] - self.rest[i])
            g = between(d0, self.p[i + 1] - self.p[i]) @ g
            G[b], J[b] = g, self.p[i]


ROUND = 2 * math.pi / (12 * 0.37)                         # so that all of it comes round again after 4.44 s


def alive(rig, t, listen=0.0, breath=1.0):
    """What never stops in it: the bellows, the ear that searches in jerks, the lips, the fingers on the receiver."""
    R, T = rig.rest()
    a = rig.at
    b = math.sin(t * 4 * ROUND) * breath
    R[a["Chest1"]] = rot("X", 1.4 * b)
    R[a["Hind1"]] = rot("X", -1.8 * b)
    # A spider's stillness: nothing, then a turn of the ear that is over in three frames.
    k = math.floor(t / 0.37)
    s = min(1, (t / 0.37 - k) * 0.37 / 0.055)
    s = s * s * (3 - 2 * s)
    noise = lambda n, q: (lambda x: x - math.floor(x))(math.sin(n * 12.9898 + q * 78.233) * 43758.5453) * 2 - 1
    jerk = lambda n, q: noise(n % 12, q)
    y, p, r = (jerk(k - 1, q) * (1 - s) + jerk(k, q) * s for q in (1, 2, 3))
    R[a["Neck2"]] = rot("Z", 9 * y * listen) @ rot("X", 4 * p * listen)
    R[a["Neck3"]] = rot("Z", 13 * y * listen) @ rot("Y", 9 * r * listen)
    R[a["Ear"]] = rot("Z", 16 * y * listen) @ rot("X", 9 * p * listen) @ rot("Y", 12 * r * listen)
    lips(rig, T, 0.10 + 0.10 * math.sin(t * 6 * ROUND) + 0.06 * math.sin(t * 16 * ROUND))
    return R, T


def lips(rig, T, open_, out=0.0):
    """Opens the mouth in the ear: 1 is as wide as it goes."""
    for name, way in (("LipR", rig.right), ("LipL", -rig.right), ("LipT", rig.up), ("LipB", -rig.up)):
        T[rig.at[name]] = way * 0.050 * open_ * (1.25 if name in ("LipT", "LipB") else 0.9) + rig.front * (0.035 * out)


def prowl(rig, R, fast):
    """How it carries itself at speed (0 standing, 1 full pace): trunk level and low, every elbow high over its back. Returns the
    turn and shift of the whole body."""
    a = rig.at
    for leg in LEGS:
        hip, elbow = rig.head[a[leg + "_Upper"]], rig.head[a[leg + "_Mid"]]
        out = np.array((elbow[0] - hip[0], (elbow[1] - hip[1]) * 0.5, 0))
        axis = np.cross((0, 0, 1), out)
        up = -(20 if "Front" in leg else 26) * fast
        R[a[leg + "_Upper"]] = rot(axis, up) @ R[a[leg + "_Upper"]]
        R[a[leg + "_Mid"]] = rot(axis, -up * 1.5) @ R[a[leg + "_Mid"]]
    for name, deg in (("Neck1", 10), ("Neck2", 4), ("Neck3", -16), ("Ear", -16)):
        R[a[name]] = rot("X", deg * fast) @ R[a[name]]
    for name, deg in (("Fifth_Upper", -8), ("Fifth_Mid", 6)):
        R[a[name]] = rot("X", deg * fast) @ R[a[name]]
    return rot("X", 21 * fast), np.array((0, 0, -0.03 * fast))


def reach_neck(rig, R, ahead, down, side=0.0, level=1.0):
    """Throws the ear forward on its neck, degrees over all; the ear itself keeps facing ahead by `level`."""
    a = rig.at
    for name, share in (("Chest2", 0.12), ("Neck1", 0.38), ("Neck2", 0.32), ("Neck3", 0.18)):
        R[a[name]] = rot("X", ahead * share) @ rot("Z", side * share) @ R[a[name]]
    R[a["Ear"]] = rot("X", -ahead * level + down) @ R[a["Ear"]]
