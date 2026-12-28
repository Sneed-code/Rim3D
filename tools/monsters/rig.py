"""How a monster of this folder moves (docs/design/monster-making.md): any skeleton with `legs`, its feet put down by the game's own
foot solver (LegGait), its other limbs sent to where an act wants them. moves.py makes the game's clips with it, film.py the films.

Model space: metres, faces -Y, its left is +X. A pose is one turn (3x3, model axes, about the bone's joint) and one shift a bone."""
import ctypes
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, "../party_line"))
from stride import A3, A12, A14, between, blend, ease, gait, rot  # noqa: E402,F401  the Guess's own, one foot rule for all

RIGS = json.load(open(os.path.join(HERE, "rigs.json")))


class Rig:
    def __init__(self, folder, who):
        d = np.load(os.path.join(folder, "Body.npz"))
        self.d, self.who, self.rules = d, who, RIGS[who]
        self.names = [str(n) for n in d["names"]]
        self.at = {n: i for i, n in enumerate(self.names)}
        self.parent, self.head, self.tail = d["parents"], d["head"].astype(float), d["tail"].astype(float)
        self.size = d["size"].astype(float)
        self.P, self.F, self.I, self.W = d["P"].astype(float), d["F"], d["I"], d["W"].astype(float)
        self.legs = [str(n) for n in d["legs"]]
        self.limbs = {}
        for hand in [n for n in self.names if n.endswith("_Hand")]:
            chain, i = [], self.at[hand]
            name = hand[:-5]
            while i >= 0 and self.names[i].startswith(name + "_"):
                chain.append(self.names[i])
                i = self.parent[i]
            self.limbs[name] = chain[::-1]
        if self.rules["neck"]:
            self.limbs["Neck"] = self.rules["neck"]
        self.under, self.tips, self.fingers = {}, {}, {}
        for name, chain in self.limbs.items():
            tips = [i for i, n in enumerate(self.names) if n.startswith(name + "_F") and n[-1] == "b" and n[len(name) + 2].isdigit()]
            self.fingers[name] = []
            if not tips:
                if name in self.legs:                     # a leg that ends in a point: it stands on that
                    end = self.tail[self.at[chain[-1]]]
                    way = (end - self.head[0]) * (1, 1, 0)
                    self.tips[name], self.under[name] = np.array((end, end + way / np.linalg.norm(way) * 0.05)), np.array((end[0], end[1], 0.0))   # and its claws
                continue
            c = self.tail[tips].mean(0) * 0.7 + self.head[self.at[chain[-1]]] * 0.3
            self.tips[name] = np.concatenate([self.tail[tips], self.head[tips]])
            self.under[name] = np.array((c[0], c[1], 0.0))
            palm = np.cross(self.tail[tips].mean(0) - self.head[self.at[chain[-1]]], self.head[tips[-1]] - self.head[tips[0]])
            for b in tips:
                a = self.parent[b]
                way = self.tail[a] - self.head[a]
                axis = np.cross(way, (0, 0, 1)) if name in self.legs else np.cross(way, palm)
                self.fingers[name].append((a, b, axis / max(np.linalg.norm(axis), 1e-9)))
        self.loose = [i for i, n in enumerate(self.names) if n.startswith(("Jaw", "Rib")) and n.endswith("a") or n == "Jaw" or n.endswith("_Upper") and n.startswith(("Up", "Arm"))]
        yields = tuple(self.rules.get("yields", ()))
        self.soft = [i for i in self.loose if yields and self.names[i].startswith(yields)]
        self.kids = [[j for j, p in enumerate(self.parent) if p == i] for i in range(len(self.names))]

    def rest(self):
        n = len(self.names)
        return np.tile(np.eye(3), (n, 1, 1)), np.zeros((n, 3))

    def world(self, R, T, B, O):
        n = len(self.names)
        G, J = np.empty((n, 3, 3)), np.empty((n, 3))
        for i in range(n):
            p = self.parent[i]
            if p < 0:
                J[i], G[i] = O + B @ (self.head[i] + T[i]), B @ R[i]
            else:
                J[i], G[i] = J[p] + G[p] @ (self.head[i] - self.head[p] + T[i]), G[p] @ R[i]
        return G, J

    def below(self, i, R, T, G, J):
        """What hangs on bone i goes with it."""
        for k in self.kids[i]:
            J[k], G[k] = J[i] + G[i] @ (self.head[k] - self.head[i] + T[k]), G[i] @ R[k]
            self.below(k, R, T, G, J)

    def all_below(self, i):
        return [q for k in self.kids[i] for q in [k] + self.all_below(k)]

    def skin(self, G, J, which=None):
        P, I, W = (self.P, self.I, self.W) if which is None else (self.P[which], self.I[which], self.W[which])
        out = np.zeros_like(P)
        for k in range(4):
            i = I[:, k]
            out += W[:, k, None] * (J[i] + np.einsum("nij,nj->ni", G[i], P - self.head[i]))
        return out


class Act:
    """What a body does at one moment. `R`, `T`: its own turns and shifts. `extra`: the whole body, turned and moved. `own`: limbs an act
    has, name: (how much 0..1, where its last joint goes in the body's space, how that lies, grip -1 open to 1 shut)."""

    def __init__(self, rig):
        self.rig = rig
        self.R, self.T = rig.rest()
        self.extra, self.own = (np.eye(3), np.zeros(3)), {}
        self.down = {}                                    # legs an act has whose foot carries just now
        self.falls, self.limp = None, 0.0                 # for what flies: how long it has been coming down, how slack its stalks hang
        self.lies = False                                 # it is coming down: what hangs on it is held up by the ground

    def turn(self, bone, axis, deg):
        if deg:
            i = self.rig.at[bone]
            self.R[i] = rot(axis, deg) @ self.R[i]

    def body(self, ahead=0.0, left=0.0, up=0.0, pitch=0.0, yaw=0.0, roll=0.0):
        """Nose up, to its left, leaning on its left."""
        t, s = self.extra
        self.extra = rot("Z", yaw) @ rot("X", -pitch) @ rot("Y", roll) @ t, s + np.array((left, -ahead, up), float)


class Runner:
    """The creature on its way: `step(seconds, place, yaw, act)` gives every bone's place in the world."""

    def __init__(self, rig, ground=lambda x, y: 0.0):
        self.rig, self.ground = rig, ground
        self.lib = gait.library()
        for f in ("leg_bow", "leg_throw"):
            getattr(self.lib, f).restype = ctypes.c_float
        for k, v in rig.rules["gait"].items():
            assert self.lib.leg_rule(k.encode(), ctypes.c_float(float(v))), k
        flat, side, pair, n = [], [], [], len(rig.legs)
        for i, leg in enumerate(rig.legs):
            for p in [rig.head[rig.at[b]] for b in rig.limbs[leg]] + [rig.under[leg]]:
                flat += [-p[1], p[0], p[2]]
            side.append(int(leg.endswith("L"))), pair.append(i // 2)
        self.fn = gait.GROUND(self._ground)
        self.h = ctypes.c_void_p(self.lib.leg_new(n, (len(rig.limbs[rig.legs[0]]) if n else 3) + 1, (ctypes.c_float * len(flat))(*flat), (ctypes.c_int * n)(*side), (ctypes.c_int * n)(*pair), self.fn))
        self.placed = False
        self.missed = 0.0

    def _ground(self, n, o):
        o[0], o[1], o[2] = n[0], n[1], self.ground(n[0], n[1])
        return 1

    def step(self, seconds, at, yaw, act, hold=False):
        rig, lib = self.rig, self.lib
        c, s = math.cos(yaw), math.sin(yaw)
        frame = A12(*at, c, s, 0, -s, c, 0, 0, 0, 1)
        if not self.placed:
            lib.leg_reset(self.h, frame)
            self.placed = True
        out = A12()
        lib.leg_step(self.h, ctypes.c_float(seconds), frame, int(hold), out)
        o, f, l, u = np.array(out, float).reshape(4, 3)
        B = np.stack([l, -f, u], 1)
        mid = rig.head[0]
        turn, shift = act.extra
        O = o + B @ (mid + shift - turn @ mid)
        B0, O0 = B, o
        self.B0_ = B0
        B = B @ turn
        R = act.R.copy()
        bow, throw = math.degrees(lib.leg_bow(self.h)), float(np.clip(lib.leg_throw(self.h), -1.4, 1.4))
        for name, deg in rig.rules["carry"]["bow"].items():
            R[rig.at[name]] = rot("Z", bow * deg) @ R[rig.at[name]]
        for name, deg in rig.rules["carry"]["throw"].items():
            R[rig.at[name]] = rot("X", throw * deg) @ R[rig.at[name]]
        G, J = rig.world(R, act.T, B, O)
        self.stands, self.missed = [], 0.0
        for i, leg in enumerate(rig.legs):
            ff = A14()
            lib.leg_foot_frame(self.h, i, ff)
            v = np.array(ff, float)
            at_, f_, l_, u_ = v[:12].reshape(4, 3)
            H = np.stack([l_, -f_, u_], 1)
            wrist = at_ + H @ (rig.head[rig.at[rig.limbs[leg][-1]]] - rig.under[leg])
            much, *own = act.own.get(leg, (0,))
            curl, stands = v[12], v[13] > 0.5
            if much > 0:
                wrist = wrist * (1 - much) + (O0 + B0 @ np.asarray(own[0])) * much
                H = blend(H, B0 @ own[1], much)
                curl, stands = curl * (1 - much) + own[2] * much, much >= 1 and act.down.get(leg, False)
                tips = wrist + (rig.tips[leg] - rig.head[rig.at[rig.limbs[leg][-1]]]) @ H.T
                over = (1 - H[2, 2]) / 2 * 2.2 * max((rig.size[c].max() for _, c, _ in rig.fingers[leg]), default=0.0)      # a foot that lies on its back lies on its toes' thickness
                wrist = wrist + (0, 0, max(0.0, max(self.ground(x, y) + 0.004 + over - z for x, y, z in tips)))
            self._reach(leg, wrist, H, -curl, R, act.T, G, J)
            self.stands.append(stands)
        self._own(act, at, B0, O0, R, G, J)
        if act.lies:
            for i in [i for i in rig.loose if not rig.names[i].startswith(tuple(rig.rules.get("fromGround", ())) or "-")] + [a for leg in rig.legs for a, _, _ in rig.fingers[leg]]:
                self._lay(i, G, J)
        self.B, self.O = B0, O0
        return G, J

    def _own(self, act, at, B0, O0, R, G, J):
        """The limbs that an act has for itself."""
        rig = self.rig
        for name, (much, spot, lie, grip) in act.own.items():
            if name in rig.legs or much <= 0:
                continue
            i = rig.at[rig.limbs[name][-1]]
            lie = G[i] if lie is None else blend(G[i], B0 @ lie, much)
            low = (0, 0, at[2] - O0[2]) if name in rig.rules.get("fromGround", ()) else 0.0      # what stands on the ground in its hand doesn't sink when it crouches
            wrist = J[i] * (1 - much) + (O0 + low + B0 @ np.asarray(spot)) * much
            if name in rig.tips:
                tips = wrist + (rig.tips[name] - rig.head[i]) @ lie.T
                wrist = wrist + (0, 0, max(0.0, max(self.ground(x, y) + 0.03 - z for x, y, z in tips)))
            self._reach(name, wrist, lie, -grip * much, R, act.T, G, J)

    def _lay(self, i, G, J):
        """Turns a part up about its root until none of it is in the ground."""
        rig = self.rig
        under = [i] + rig.all_below(i)
        ends = J[under] + np.einsum("nij,nj->ni", G[under], (rig.tail - rig.head)[under])
        off, r = ends - J[i], rig.size[under].min(1) * (1.0 if rig.legs else 1.45)
        far = off.mean(0)
        axis = np.cross((far[0], far[1], 0), (0, 0, 1.0))
        if np.linalg.norm(axis) < 1e-3:
            return
        clear = lambda deg: (J[i, 2] + (off @ rot(axis, deg).T)[:, 2] - r).min()
        if clear(0) >= 0:
            return
        a, b = 0.0, 100.0
        for _ in range(9):
            m = (a + b) / 2
            a, b = (a, m) if clear(m) >= 0 else (m, b)
        Q = rot(axis, b)
        J[under] = J[i] + (J[under] - J[i]) @ Q.T
        G[under] = Q @ G[under]

    def _reach(self, name, wrist, H, curl, R, T, G, J):
        """Bends a limb so its last joint is at `wrist` and that bone lies as H; what hangs on it goes along."""
        rig = self.rig
        b = [rig.at[k] for k in rig.limbs[name]]
        n = len(b)
        pts = J[b].copy()
        long = np.linalg.norm(np.diff(pts, axis=0), axis=1)

        def led(way):
            """The limb with its middle joints led that way, every bone as long as it is (the rule takes the lengths from what it is given)."""
            q = pts + way
            for k in range(n - 1):
                d = q[k + 1] - q[k]
                q[k + 1:] += q[k] + d / max(np.linalg.norm(d), 1e-6) * long[k] - q[k + 1]
            return (ctypes.c_float * (3 * n))(*q.ravel())
        out = np.zeros((n, 3))
        if name.startswith("Arm") and "elbows" in rig.rules:   # which way its elbows go: out, behind, up (metres)
            out[1:-1] = self.B0_ @ (np.array(rig.rules["elbows"], float) * (1 if name.endswith("L") else -1, 1, 1))
        buf = led(out)
        self.lib.leg_bend_to(self.h, n, buf, A3(*wrist))
        new = np.array(buf, float).reshape(n, 3)
        lift = np.zeros(n)
        for _ in range(8):                                # a knee or an elbow that would be in the ground bends the other way: over it
            low = np.array([0.0] + [max(0.0, self.ground(*q[:2]) + rig.size[b[k + 1]].max() * 0.9 - q[2]) for k, q in enumerate(new[1:-1])] + [0.0])
            if low.max() < 0.004:
                break
            lift += low * 1.6
            buf = led(out + np.stack([0 * lift, 0 * lift, lift], 1))
            self.lib.leg_bend_to(self.h, n, buf, A3(*wrist))
            new = np.array(buf, float).reshape(n, 3)
        new[0] = pts[0]
        for k in range(n - 1):
            G[b[k]] = between(pts[k + 1] - pts[k], new[k + 1] - new[k]) @ G[b[k]]
            J[b[k]] = new[k]
            for c in rig.kids[b[k]]:                      # twigs on the way
                if c not in b:
                    J[c], G[c] = J[b[k]] + G[b[k]] @ (rig.head[c] - rig.head[b[k]] + T[c]), G[b[k]] @ R[c]
                    rig.below(c, R, T, G, J)
        i = b[-1]
        if name in rig.legs:
            self.missed = max(self.missed, float(np.linalg.norm(new[-1] - wrist)))
        G[i], J[i] = H, new[-1]
        rig.below(i, R, T, G, J)
        near, far = (rig.rules["carry"]["fingerNear"], rig.rules["carry"]["fingerFar"]) if name in rig.legs or "grip" not in rig.rules else rig.rules["grip"]      # a hand shuts further than a foot
        for q, (a, c, axis) in enumerate(rig.fingers[name]):
            shut = float(curl[q]) if np.ndim(curl) else curl       # an act may give each finger and toe its own
            G[a] = H @ rot(axis, shut * near) @ R[a]
            J[a] = J[i] + H @ (rig.head[a] - rig.head[i])
            G[c] = G[a] @ rot(axis, shut * far) @ R[c]
            J[c] = J[a] + G[a] @ (rig.head[c] - rig.head[a])


class Floater(Runner):
    """One without legs, that hangs in the air: its acts are all there is to it. Coming down (`Act.falls`) it lands on whatever of it is lowest, and what
    is slack (`Act.limp`) hangs down until the ground holds it."""

    def __init__(self, rig, ground=lambda x, y: 0.0):
        self.missed, self.stands = 0.0, []
        super().__init__(rig, ground)
        worn = [i for i, n in enumerate(rig.names) if n.startswith(("Cloth", "Hang"))]
        self.low = np.arange(0, len(rig.P), 9)
        self.slack = None
        self.down = [[i for i, n in enumerate(rig.names) if n.startswith(s + "_") and (n[-1].isdigit() or n.endswith("Head"))] for s in sorted({n.split("_")[0] for n in rig.names if n.startswith("Stalk")})]
        self.trunk = self.low[~np.isin(rig.I[self.low, 0], [i for s in self.down for a in s for i in [a] + rig.all_below(a)] + worn)]

    def step(self, seconds, at, yaw, act, hold=False):
        rig = self.rig
        c, s = math.cos(yaw), math.sin(yaw)
        o, f, l, u = np.array(at, float), np.array((c, s, 0.0)), np.array((-s, c, 0.0)), np.array((0, 0, 1.0))
        B0 = np.stack([l, -f, u], 1)
        turn, shift = act.extra
        mid = rig.rules["middle"]
        O, B = o + B0 @ (np.array(mid) + shift - turn @ np.array(mid)), B0 @ turn
        G, J = rig.world(act.R, act.T, B, O)
        self.B0_ = B0
        self._own(act, at, B0, o, act.R, G, J)
        if act.falls:
            t = act.falls[0]
            low = rig.skin(G, J, self.trunk)[:, 2].min() - self.ground(*o[:2])
            hop = 0.045 * max(0.0, 1 - ((t - 0.70) / 0.12) ** 2) if t > 0.55 else 0.0
            J[:, 2] += max(-low + hop, -4.9 * t * t)
        if act.limp > 0:
            if self.slack is None:
                self.slack = [1.0] * len(self.down)
                self._room(at, yaw)
            for chain, slack in zip(self.down, self.slack):
                for k, i in enumerate(chain):
                    way = G[i] @ (rig.tail[i] - rig.head[i])
                    ang = math.degrees(math.acos(np.clip(-way[2] / np.linalg.norm(way), -1, 1)))
                    axis = np.cross(way, (0, 0, -1.0))
                    if np.linalg.norm(axis) > 1e-4:
                        self._swing(i, rot(axis / np.linalg.norm(axis), min(ang, (26 + 7 * k) * act.limp * slack)), G, J)
                    if act.lies:
                        self._lay(i, G, J)
        self.B, self.O = B0, o
        return G, J

    def _room(self, at, yaw):
        """How far each stalk can fall without lying in another: found once, from how it goes down."""
        import acts
        rig, t = self.rig, np.linspace(0.1, 0.9, 5)
        fn, long = acts.CLIPS[rig.who]["Death"][:2]
        for _ in range(24):
            worst, who = 0.0, None
            for when in (*np.arange(0.5, 1.5, 0.08), long):
                G, J = self.step(0, at, yaw, fn(rig, when))
                ends = J + np.einsum("nij,nj->ni", G, rig.tail - rig.head)
                balls = [((J[c, None] * (1 - t[:, None]) + ends[c, None] * t[:, None]).reshape(-1, 3), (rig.size[c, 0, None] * (1 - t) + rig.size[c, 1, None] * t).ravel()) for c in self.down]
                for a in range(len(balls)):
                    for b in range(a + 1, len(balls)):
                        deep = (balls[a][1][:, None] + balls[b][1][None] - np.linalg.norm(balls[a][0][:, None] - balls[b][0][None], axis=2)).max()
                        if deep > max(worst, 0.004):
                            worst, who = deep, (a, b)
            if who is None:
                return
            k = max(who, key=lambda q: self.slack[q])
            self.slack[k] *= 0.6

    def _swing(self, i, Q, G, J):
        under = [i] + self.rig.all_below(i)
        J[under] = J[i] + (J[under] - J[i]) @ Q.T
        G[under] = Q @ G[under]


def runner(rig, *ground):
    return (Runner if rig.legs else Floater)(rig, *ground)
