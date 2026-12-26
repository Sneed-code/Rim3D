"""Test bodies for the shield belt: MakeHuman's man and woman in the game's own builds, dressed, posed on the game's skeleton.

MH = the unpacked Ubuntu package makehuman-data (.../usr/share/makehuman/data), RIG = MPFB's data/rigs/standard. Metres, z up,
front -y, the body's left +x (as tools/makehuman/mh_builds.py).
"""
import gzip
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))
import mh_builds as B  # noqa: E402

BUILDS = os.path.join(HERE, "..", "..", "assets", "mh_builds")
CAST = {
    "man": ("m", {}, {}, "male_worksuit01"),
    "woman": ("f", {}, {}, "female_casualsuit01"),
    "petite": ("f", dict(height=0.18, weight=0.2), {"petite": 1.0}, "female_sportsuit01"),
    "giant": ("m", dict(muscle=1.0, height=0.95), {"massive": 1.0, "muscle_torso": 0.8, "muscle_arms": 0.8, "muscle_legs": 0.6}, "male_casualsuit04"),
    "obese": ("m", dict(weight=0.95), {"obese": 1.0, "fat_belly": 0.8, "fat_hips": 0.4}, "male_casualsuit01"),
    "obesewoman": ("f", dict(weight=0.95), {"obese": 1.0, "fat_hips": 0.8}, "female_casualsuit02"),
}


class Body:
    def __init__(self, human, rig, name, coat=0.0):
        sex, macro, builds, clothes = CAST[name]
        self.name, self.h = name, human
        c = human.rest + human.macro(**dict(B.BASE[sex], **macro))
        for k, w in builds.items():
            for line in gzip.open(os.path.join(BUILDS, f"{sex}_{k}.target.gz"), "rt"):
                q = line.split()
                if len(q) == 4 and not line.startswith("#"):
                    c[int(q[0])] += np.array(q[1:], float) * w
        self.c = c
        p = B.metres(c)
        self.floor = p[:B.SKIN, 2].min()
        self.p = p - (0, 0, self.floor)
        self.faces = human.faces
        self.joint = {b: self.p[v].mean(0) for b, v in human.joint_verts.items()}
        self.parent = {b: v.get("parent") for b, v in rig["bones"].items()}
        W = rig["weights"]
        self.bones = [b for b in self.joint if b in W]
        w = np.zeros((len(p), len(self.bones)))
        for i, b in enumerate(self.bones):
            for v, x in W[b]:
                w[v, i] = x
        self.w = w / np.maximum(w.sum(1, keepdims=True), 1e-9)
        self.garment(clothes)
        if coat:  # a hard suit's stand-in: everything swollen outward
            n = human.normals(self.p)
            self.p[:B.SKIN] += n * coat

    def garment(self, name):
        d = os.path.join(self.h.data, "clothes", name)
        rows, cut, scale, on, dele = [], set(), {}, False, False
        for line in open(os.path.join(d, name + ".mhclo")):
            q = line.split()
            if not q or line.startswith("#"):
                continue
            if q[0] in ("x_scale", "y_scale", "z_scale"):
                a, b, div = int(q[1]), int(q[2]), float(q[3])
                k = "xyz".index(q[0][0])
                scale[k] = abs(self.c[a, k] - self.c[b, k]) / div
            elif q[0] == "verts":
                on = True
            elif q[0] == "delete_verts":
                on, dele = False, True
            elif dele:
                i = 0
                while i < len(q):
                    if i + 2 < len(q) and q[i + 1] == "-":
                        cut.update(range(int(q[i]), int(q[i + 2]) + 1)); i += 3
                    else:
                        cut.add(int(q[i])); i += 1
            elif on:
                rows.append([float(x) for x in q] if len(q) == 9 else [float(q[0])] * 3 + [1.0, 0, 0, 0, 0, 0])
        r = np.array(rows)
        ix, wt, off = r[:, :3].astype(int), r[:, 3:6], r[:, 6:9]
        off = off * np.array([scale.get(k, 1.0) for k in range(3)])
        g = (self.c[ix] * wt[..., None]).sum(1) + off
        self.g = B.metres(g) - (0, 0, self.floor)
        gw = (self.w[ix] * np.maximum(wt, 0)[..., None]).sum(1)
        self.gw = gw / np.maximum(gw.sum(1, keepdims=True), 1e-9)
        z = np.load(os.path.join(d, name + ".npz"))
        self.gf, self.gt, self.guv = z["fvert"], z["texco"], z["fuvs"]
        self.gtex = [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith("_diffuse.png")][0]
        self.cut = np.array(sorted(cut), int)
        keep = np.ones(len(self.p), bool); keep[self.cut] = False
        self.shown = self.faces[keep[self.faces].any(1)]

    def pose(self, turns):
        """{bone: (axis, degrees)} about the body's own axes: each bone's matrix, by the skeleton."""
        M = {}
        def of(b):
            if b not in M:
                up = self.parent.get(b)
                up = of(up) if up in self.joint else np.eye(4)
                m = np.eye(4)
                for ax, deg in turns.get(b, []):
                    a = np.array(ax, float); a /= np.linalg.norm(a); t = np.radians(deg)
                    K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
                    R = np.eye(4); R[:3, :3] = np.eye(3) + np.sin(t) * K + (1 - np.cos(t)) * K @ K
                    m = R @ m
                j = self.joint[b]
                T, U = np.eye(4), np.eye(4)
                T[:3, 3], U[:3, 3] = j, -j
                M[b] = up @ T @ m @ U
            return M[b]
        return np.stack([of(b) for b in self.bones])


def skin(p, w, M):
    q = np.einsum("ij,jkl->ikl", w, M)
    return np.einsum("ikl,il->ik", q[:, :3, :3], p) + q[:, :3, 3]


def load(MH, RIG):
    h = B.Human(MH)
    h.data = MH
    bones = json.load(open(os.path.join(RIG, "rig.game_engine.json")))
    rig = {"bones": bones.get("bones", bones), "weights": json.load(open(os.path.join(RIG, "weights.game_engine.json")))["weights"]}
    return h, rig


ARMS = {"upperarm_l": [((0, 1, 0), 34), ((1, 0, 0), 14)], "upperarm_r": [((0, 1, 0), -34), ((1, 0, 0), 14)], "lowerarm_l": [((1, 0, 0), 16)], "lowerarm_r": [((1, 0, 0), 16)]}
POSES = {
    "stand": ARMS,
    "bend": dict(ARMS, spine_01=[((1, 0, 0), 24)], spine_02=[((1, 0, 0), 22)], spine_03=[((1, 0, 0), 12)]),
    "twist": dict(ARMS, spine_01=[((0, 0, 1), 18), ((0, 1, 0), 10)], spine_02=[((0, 0, 1), 18)], spine_03=[((0, 0, 1), 12)]),
    "back": dict(ARMS, spine_01=[((1, 0, 0), -12)], spine_02=[((1, 0, 0), -12)]),
    "sit": dict(ARMS, thigh_l=[((1, 0, 0), -88), ((0, 0, 1), 8)], thigh_r=[((1, 0, 0), -88), ((0, 0, 1), -8)], calf_l=[((1, 0, 0), 85)], calf_r=[((1, 0, 0), 85)]),
    "lunge": dict(ARMS, thigh_l=[((1, 0, 0), -70)], calf_l=[((1, 0, 0), 60)], thigh_r=[((1, 0, 0), 25)], calf_r=[((1, 0, 0), 30)], spine_01=[((1, 0, 0), 12)]),
}
