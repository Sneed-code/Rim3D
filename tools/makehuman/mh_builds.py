# The body builds MakeHuman has no slider for (docs/design/body-builds.md, sneed 2026-12-23: "petite ... to jacked ... obese
# ... some people get fat more in legs vs chest ... hands etc change too"): written as ordinary MakeHuman target files,
# assets/mh_builds/<f|m>_<build>.target.gz, which creator.json's morphs name as "{builds}/m_massive". From there on they are
# sliders like any other: the body, every garment, hair cap and artificial limb is fitted to them by the usual steps.
#
# A build is a rule, not a sculpt: MUSCLES lists each muscle once as a line over the skin of the average man (its points are
# kept as mesh vertices, so the same list fits the woman), with a width and a height; FAT lists where fat gathers the same
# way. The same muscle list also gives the muscle normal map (mh_muscle_map.py), so shape and fine relief always agree.
#
#   python tools/makehuman/mh_builds.py <MakeHuman data folder>     (needs numpy; the data is MakeHuman's own, CC0)
import gzip
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "assets", "mh_builds")
SKIN = 13380            # base mesh vertices that are skin; the rest are helpers clothes and joints are measured on
BASE = {"m": dict(gender=1.0, muscle=0.55, weight=0.45, height=0.5, prop=0.55),      # as creator.json's bases
        "f": dict(gender=0.0, muscle=0.45, weight=0.38, height=0.42, prop=0.65, cup=0.55, firm=0.6)}


# ---------------------------------------------------------------- MakeHuman's own data
class Human:
    def __init__(self, data):
        self.T = np.load(os.path.join(data, "targets.npz"))
        R = np.load(os.path.join(data, "3dobjs", "base.npz"))
        self.rest = R["coord"].astype(np.float64)
        ix, names = R["fgidx"], R["fgstr"].tobytes()
        group = [names[a:b].decode() for a, b in zip(ix, list(ix[1:]) + [len(names)])]
        body = np.array(group)[R["group"]] == "body"
        self.faces = R["fvert"].astype(np.int64)[body]
        self.uv, self.uv_faces = R["texco"], R["fuvs"].astype(np.int64)[body]
        rig = json.load(open(os.path.join(data, "rigs", "game_engine.mhskel")))
        self.joint_verts = {b: rig["joints"][v["head"]] for b, v in rig["bones"].items()}
        self.names = {}
        for k in self.T.files:
            if k.endswith(".index"):
                self.names.setdefault(k[:-6].rsplit("/", 1)[1], k[:-6])
        e = np.concatenate([self.faces[:, [i, (i + 1) % 4]] for i in range(4)])
        e = np.unique(np.sort(e[e[:, 0] != e[:, 1]], axis=1), axis=0)
        self.edges = np.concatenate([e, e[:, ::-1]])
        self.weights = json.load(open(os.path.join(data, "rigs", "default_weights.mhw")))["weights"]
        self.degree = np.maximum(np.bincount(self.edges[:, 0], minlength=SKIN), 1)[:, None]

    def target(self, name, weight=1.0):
        d = np.zeros_like(self.rest)
        f = self.names[name]
        d[self.T[f + ".index"]] = self.T[f + ".vector"] * (1e-3 * weight)
        return d

    def macro(self, gender, muscle, weight, height, prop, cup=0.5, firm=0.5):
        """MakeHuman's macro sliders, as MPFB adds them up (young adults only)."""
        c = np.zeros_like(self.rest)

        def add(name, w):
            if w > 1e-4 and name + ".index" in self.T.files:
                c[self.T[name + ".index"]] += self.T[name + ".vector"] * (w * 1e-3)

        def three(v, a, b, d):
            return ((a, max(0.0, 1 - 2 * v)), (b, 1 - abs(2 * v - 1)), (d, max(0.0, 2 * v - 1)))
        mac = "targets/macrodetails/"
        for g, gw in (("female", 1 - gender), ("male", gender)):
            add(mac + f"caucasian-{g}-young", gw)
            for m, mw in three(muscle, "minmuscle", "averagemuscle", "maxmuscle"):
                for w, ww in three(weight, "minweight", "averageweight", "maxweight"):
                    k, p = gw * mw * ww, f"{g}-young-{m}-{w}"
                    add(mac + "universal-" + p, k)
                    add(mac + "height/" + p + "-minheight", k * max(0.0, 1 - 2 * height))
                    add(mac + "height/" + p + "-maxheight", k * max(0.0, 2 * height - 1))
                    add(mac + "proportions/" + p + "-idealproportions", k * max(0.0, 2 * prop - 1))
                    add(mac + "proportions/" + p + "-uncommonproportions", k * max(0.0, 1 - 2 * prop))
                    if g == "female":
                        for q, qw in three(cup, "mincup", "averagecup", "maxcup"):
                            for f, fw in three(firm, "minfirmness", "averagefirmness", "maxfirmness"):
                                add(f"targets/breast/{p}-{q}-{f}", k * qw * fw)
        return c

    def normals(self, p):
        a, b, c, d = (p[self.faces[:, i]] for i in range(4))
        n = np.cross(c - a, d - b)
        out = np.zeros((SKIN, 3))
        for i in range(4):
            np.add.at(out, self.faces[:, i], n)
        return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)

    def smooth(self, x, rounds, share=0.5):
        x = np.array(x, dtype=np.float64)
        flat = x.ndim == 1
        x = x[:, None] if flat else x
        for _ in range(rounds):
            s = np.zeros_like(x)
            np.add.at(s, self.edges[:, 0], x[self.edges[:, 1]])
            x = x * (1 - share) + s / self.degree * share
        return x[:, 0] if flat else x


def metres(c):
    """MakeHuman's units and axes to metres, z up, front -y, the body's left +x."""
    return np.stack([c[:, 0], -c[:, 2], c[:, 1]], -1) * 0.1


def units(d):
    return np.stack([d[:, 0], d[:, 2], -d[:, 1]], -1) * 10.0


# ---------------------------------------------------------------- the muscles
# A line over the skin of the left side: points as (x, y, z) in metres on the average man standing with his arms out (the
# creator's own fitting pose), or as (bone, share of the way to its end, degrees round it: 0 front, 90 outward, 180 back,
# -90 inward), then its half width and height (metres at the fullest build). "mid": on the middle line, not mirrored.
# Heights are the relief alone: MASS below makes the limb itself bigger.
MUSCLES = {
    # chest and shoulders
    "PecUpper": dict(line=[(0.03, -0.12, 1.385), (0.10, -0.12, 1.385), (0.165, -0.08, 1.375)], w=0.050, h=0.018, at="torso"),
    "PecLower": dict(line=[(0.03, -0.15, 1.29), (0.09, -0.15, 1.285), (0.155, -0.12, 1.33)], w=0.062, h=0.032, at="torso"),
    "DeltFront": dict(line=[(0.150, -0.085, 1.435), (0.205, -0.09, 1.385), (0.255, -0.055, 1.315)], w=0.036, h=0.024, at="arms"),
    "DeltSide": dict(line=[(0.215, -0.02, 1.435), (0.255, -0.02, 1.385), (0.295, -0.015, 1.305)], w=0.040, h=0.030, at="arms"),
    "DeltBack": dict(line=[(0.140, 0.06, 1.435), (0.205, 0.05, 1.385), (0.255, 0.02, 1.315)], w=0.036, h=0.024, at="arms"),
    # the back
    "TrapUpper": dict(line=[(0.035, 0.03, 1.525), (0.085, 0.02, 1.475), (0.150, 0.01, 1.455)], w=0.055, h=0.025, at="torso"),
    "TrapMid": dict(line=[(0.018, 0.06, 1.43), (0.030, 0.07, 1.33), (0.016, 0.065, 1.20)], w=0.042, h=0.017, at="torso"),
    "Infraspinatus": dict(line=[(0.085, 0.085, 1.355), (0.150, 0.07, 1.375)], w=0.036, h=0.020, at="torso"),
    "TeresMajor": dict(line=[(0.095, 0.085, 1.285), (0.170, 0.05, 1.335)], w=0.030, h=0.024, at="torso"),
    "Lat": dict(line=[(0.165, 0.03, 1.290), (0.140, 0.045, 1.21), (0.085, 0.06, 1.12)], w=0.068, h=0.034, at="torso"),
    "Erector": dict(line=[(0.030, 0.06, 1.20), (0.032, 0.05, 1.10), (0.034, 0.07, 1.01)], w=0.026, h=0.016, at="torso"),
    # the belly
    "Abs1": dict(line=[(0.032, -0.14, 1.215), (0.034, -0.14, 1.180)], w=0.030, h=0.012, at="torso", even=True),
    "Abs2": dict(line=[(0.032, -0.14, 1.150), (0.034, -0.14, 1.115)], w=0.030, h=0.012, at="torso", even=True),
    "Abs3": dict(line=[(0.032, -0.14, 1.085), (0.034, -0.14, 1.045)], w=0.030, h=0.011, at="torso", even=True),
    "Abs4": dict(line=[(0.030, -0.14, 1.010), (0.024, -0.13, 0.950)], w=0.030, h=0.008, at="torso", even=True),
    "Oblique": dict(line=[(0.128, -0.07, 1.120), (0.128, -0.07, 1.060), (0.115, -0.09, 1.015)], w=0.040, h=0.014, at="torso"),
    "Serratus1": dict(line=[(0.135, -0.105, 1.235), (0.150, -0.050, 1.265)], w=0.015, h=0.011, at="torso"),
    "Serratus2": dict(line=[(0.128, -0.105, 1.200), (0.148, -0.045, 1.230)], w=0.015, h=0.011, at="torso"),
    "Serratus3": dict(line=[(0.120, -0.105, 1.165), (0.143, -0.045, 1.195)], w=0.015, h=0.010, at="torso"),
    # the neck
    "Sternomastoid": dict(line=[(0.020, -0.075, 1.465), (0.045, -0.055, 1.52), (0.062, -0.02, 1.585)], w=0.017, h=0.012, at="torso"),
    # the arms
    "Biceps": dict(line=[("upperarm", 0.36, -10), ("upperarm", 0.66, -10), ("upperarm", 0.96, -8)], w=0.036, h=0.034, at="arms"),
    "Brachialis": dict(line=[("upperarm", 0.58, 62), ("upperarm", 0.95, 48)], w=0.018, h=0.012, at="arms"),
    "TricepsLateral": dict(line=[("upperarm", 0.36, 128), ("upperarm", 0.58, 128), ("upperarm", 0.80, 138)], w=0.030, h=0.031, at="arms"),
    "TricepsLong": dict(line=[("upperarm", 0.34, -140), ("upperarm", 0.60, -145), ("upperarm", 0.86, -160)], w=0.032, h=0.024, at="arms"),
    "Brachioradialis": dict(line=[("upperarm", 0.88, 60), ("lowerarm", 0.18, 48), ("lowerarm", 0.55, 30)], w=0.026, h=0.018, at="arms"),
    "ForearmFlexor": dict(line=[("lowerarm", 0.04, -62), ("lowerarm", 0.28, -75), ("lowerarm", 0.66, -60)], w=0.032, h=0.019, at="arms"),
    "ForearmExtensor": dict(line=[("lowerarm", 0.04, 115), ("lowerarm", 0.28, 125), ("lowerarm", 0.68, 130)], w=0.028, h=0.018, at="arms"),
    # the legs
    "GluteMax": dict(line=[(0.050, 0.09, 1.000), (0.085, 0.09, 0.930), (0.120, 0.06, 0.875)], w=0.075, h=0.024, at="legs"),
    "GluteMed": dict(line=[(0.110, 0.04, 1.03), (0.150, 0.01, 0.965)], w=0.045, h=0.014, at="legs"),
    "RectusFemoris": dict(line=[("thigh", 0.14, 8), ("thigh", 0.45, 4), ("thigh", 0.80, 2)], w=0.038, h=0.022, at="legs"),
    "VastusLateralis": dict(line=[("thigh", 0.18, 80), ("thigh", 0.50, 62), ("thigh", 0.86, 48)], w=0.050, h=0.027, at="legs"),
    "VastusMedialis": dict(line=[("thigh", 0.58, -52), ("thigh", 0.78, -48), ("thigh", 0.93, -42)], w=0.034, h=0.026, at="legs"),
    "Adductor": dict(line=[("thigh", 0.12, -70), ("thigh", 0.45, -88)], w=0.050, h=0.016, at="legs"),
    "HamstringOuter": dict(line=[("thigh", 0.26, 160), ("thigh", 0.60, 155), ("thigh", 0.95, 140)], w=0.036, h=0.021, at="legs"),
    "HamstringInner": dict(line=[("thigh", 0.26, -160), ("thigh", 0.60, -155), ("thigh", 0.95, -140)], w=0.036, h=0.021, at="legs"),
    "CalfInner": dict(line=[("calf", 0.02, -152), ("calf", 0.22, -140), ("calf", 0.44, -140)], w=0.034, h=0.026, at="legs"),
    "CalfOuter": dict(line=[("calf", 0.02, 152), ("calf", 0.20, 142), ("calf", 0.40, 142)], w=0.032, h=0.023, at="legs"),
    "Soleus": dict(line=[("calf", 0.34, 105), ("calf", 0.62, 125)], w=0.022, h=0.010, at="legs"),
    "Tibialis": dict(line=[("calf", 0.10, 38), ("calf", 0.36, 36), ("calf", 0.70, 24)], w=0.021, h=0.012, at="legs"),
}
# How much wider the parts themselves grow at the fullest build: the same kind of line, soft and broad.
MASS = {
    "UpperArm": dict(line=[("upperarm", 0.30, None), ("upperarm", 0.60, None), ("upperarm", 0.95, None)], w=0.20, h=0.032, at="arms"),
    "LowerArm": dict(line=[("upperarm", 0.98, None), ("lowerarm", 0.30, None), ("lowerarm", 0.95, None)], w=0.15, h=0.011, at="arms"),
    "Shoulder": dict(line=[(0.235, -0.02, 1.37), (0.270, -0.02, 1.31)], w=0.15, h=0.026, at="arms"),
    "ChestFront": dict(line=[(0.0, -0.14, 1.31), (0.12, -0.14, 1.32)], w=0.17, h=0.040, at="torso"),
    "BackWide": dict(line=[(0.0, 0.07, 1.31), (0.13, 0.07, 1.31)], w=0.19, h=0.036, at="torso"),
    "Flank": dict(line=[(0.170, -0.02, 1.27), (0.148, 0.0, 1.16)], w=0.13, h=0.046, at="torso"),
    "Neck": dict(line=[(0.055, -0.02, 1.57), (0.062, 0.01, 1.50)], w=0.085, h=0.018, at="torso"),
    "NeckBack": dict(line=[(0.0, 0.05, 1.56), (0.0, 0.05, 1.49)], w=0.080, h=0.012, at="torso"),
    "Waist": dict(line=[(0.14, -0.04, 1.07), (0.0, 0.05, 1.07)], w=0.14, h=0.014, at="torso"),
    "Thigh": dict(line=[("thigh", 0.12, None), ("thigh", 0.45, None), ("thigh", 0.90, None)], w=0.26, h=0.046, at="legs"),
    "Shin": dict(line=[("calf", 0.0, None), ("calf", 0.35, None), ("calf", 0.95, None)], w=0.15, h=0.022, at="legs"),
    "Seat": dict(line=[(0.09, 0.09, 0.94)], w=0.15, h=0.018, at="legs"),
}
# Where fat gathers at obese: the same kind of line, with a pull straight down for what hangs. "at" is the slider that
# takes more of it: belly, hips (and legs), upper (chest, arms, neck).
FAT = {
    "Belly": dict(line=[(0.0, -0.14, 1.03), (0.0, -0.14, 1.14)], w=0.30, h=0.170, sag=0.030, at="belly"),
    "BellyLow": dict(line=[(0.0, -0.13, 0.975), (0.09, -0.12, 0.99)], w=0.17, h=0.045, sag=0.030, at="belly"),
    "Flank": dict(line=[(0.150, -0.02, 1.03), (0.142, 0.0, 1.16)], w=0.21, h=0.060, sag=0.004, at="belly"),
    "BackLow": dict(line=[(0.05, 0.06, 1.06), (0.09, 0.05, 1.08)], w=0.16, h=0.030, sag=0.0, at="belly"),
    "Hips": dict(line=[(0.150, 0.0, 1.00), (0.165, 0.0, 0.84)], w=0.20, h=0.060, sag=0.0, at="hips"),
    "Seat": dict(line=[(0.08, 0.09, 0.94), (0.10, 0.08, 0.89)], w=0.15, h=0.060, sag=0.016, at="hips"),
    "Thigh": dict(line=[("thigh", 0.05, None), ("thigh", 0.40, None), ("thigh", 0.80, None)], w=0.26, h=0.046, sag=0.0, at="hips"),
    "Knee": dict(line=[("thigh", 0.90, -40)], w=0.09, h=0.015, sag=0.006, at="hips"),
    "Shin": dict(line=[("calf", 0.05, None), ("calf", 0.35, None), ("calf", 0.90, None)], w=0.15, h=0.020, sag=0.0, at="hips"),
    "Chest": dict(line=[(0.085, -0.15, 1.275), (0.13, -0.13, 1.27)], w=0.095, h=0.046, sag=0.026, at="upper"),
    "BackHigh": dict(line=[(0.05, 0.07, 1.30), (0.12, 0.07, 1.28)], w=0.17, h=0.036, sag=0.006, at="upper"),
    "Armpit": dict(line=[(0.165, 0.0, 1.27), (0.158, 0.0, 1.21)], w=0.12, h=0.044, sag=0.010, at="upper"),
    "Shoulder": dict(line=[(0.19, -0.02, 1.44), (0.25, -0.02, 1.36)], w=0.13, h=0.024, sag=0.0, at="upper"),
    "UpperArm": dict(line=[("upperarm", 0.25, None), ("upperarm", 0.55, None), ("upperarm", 0.92, None)], w=0.18, h=0.031, sag=0.0, at="upper"),
    "UpperArmUnder": dict(line=[("upperarm", 0.40, -165), ("upperarm", 0.70, -165)], w=0.075, h=0.022, sag=0.012, at="upper"),
    "LowerArm": dict(line=[("lowerarm", 0.0, None), ("lowerarm", 0.40, None), ("lowerarm", 0.95, None)], w=0.13, h=0.017, sag=0.0, at="upper"),
    "Neck": dict(line=[(0.05, -0.03, 1.55), (0.055, 0.0, 1.49)], w=0.09, h=0.018, sag=0.0, at="upper"),
    "Nape": dict(line=[(0.0, 0.05, 1.52)], w=0.10, h=0.016, sag=0.0, at="upper"),
}
SEX = {"m": dict(PecUpper=1.0), "f": dict(PecUpper=0.8, PecLower=0.25, Chest=0.9, ChestFront=0.6, Sternomastoid=0.7, Neck=0.5, NeckBack=0.6, TrapUpper=0.7)}
WOMAN_MUSCLE = 0.80   # a woman's fullest build beside the man's
WOMAN_FAT = {"belly": 0.88, "hips": 1.12, "upper": 0.92}


def apart_of(sex):
    """How far each build at its fullest carries the arms and legs outward (metres): a wide chest has its shoulders further
    apart. creator.json's "builds"; in the game the joints themselves move by the same numbers (BodyBuild.h), so an arm
    still turns about its own shoulder."""
    spec = json.load(open(os.path.join(HERE, "creator.json"), encoding="utf-8"))
    base = next(b for b in spec["bases"] if b["name"] == {"m": "CreatorMale", "f": "CreatorFemale"}[sex])
    return {k.lower(): v for k, v in base["config"]["builds"].items()}


def bump(u):
    u = np.clip(u, 0.0, 1.0)
    return (1.0 - u * u) ** 2


class Fields:
    """The lists above on one body: each line's points as mesh vertices of the average man, so any body has them."""

    def __init__(self, human, sex):
        self.h, self.sex = human, sex
        man = metres(human.rest + human.macro(**BASE["m"]))
        man[:, 2] -= man[:SKIN, 2].min()
        self.man, self.man_n = man[:SKIN], human.normals(man[:SKIN])
        base = metres(human.rest + human.macro(**BASE[sex]))
        self.floor = base[:SKIN, 2].min()
        base[:, 2] -= self.floor
        self.all = base
        self.p, self.n = base[:SKIN], human.normals(base[:SKIN])
        self.scale = (self.p[:, 2].max() / self.man[:, 2].max())
        self.joint = {b: base[v].mean(0) for b, v in human.joint_verts.items()}
        self.man_joint = {b: man[v].mean(0) for b, v in human.joint_verts.items()}

    NEXT = {"upperarm": "lowerarm", "lowerarm": "hand", "thigh": "calf", "calf": "foot"}

    @staticmethod
    def _segment(p, a, b):
        ab = b - a
        t = np.clip(((p - a) @ ab) / (ab @ ab), 0, 1)
        return t, np.linalg.norm(p - (a + ab * t[:, None]), axis=1)

    def _vertex(self, spec):
        """The man's skin vertex a line's point stands for."""
        p, n = self.man, self.man_n
        if not isinstance(spec[0], str):
            return int(((p - np.array(spec)) ** 2).sum(1).argmin())
        bone, t, angle = spec
        a, b = self.man_joint[bone + "_l"], self.man_joint[self.NEXT[bone] + "_l"]
        axis = (b - a) / np.linalg.norm(b - a)
        front = np.array([0.0, -1.0, 0.0])
        front -= axis * (front @ axis)
        front /= np.linalg.norm(front)
        out = np.cross(axis, front)
        out *= np.sign(out @ np.array([1.0, 0.0, 0.3 if bone.endswith("arm") else 0.0]))
        way = front * np.cos(np.radians(angle)) + out * np.sin(np.radians(angle))
        c = a + (b - a) * t
        rel = p - c
        along, off = rel @ axis, rel - (rel @ axis)[:, None] * axis
        r = np.linalg.norm(off, axis=1)
        score = np.abs(along) * 3 + r * (1 - (off @ way) / np.maximum(r, 1e-6)) * 2 + np.where((r > 0.16) | ((n @ way) < 0), 9, 0) + r * 0.05
        return int(score.argmin())

    def _bone_point(self, spec, joint):
        a, b = joint[spec[0] + "_l"], joint[self.NEXT[spec[0]] + "_l"]
        return a + (b - a) * spec[1]

    def line(self, m):
        """The line's points on this body (left side), and their skin normals (None: round a bone)."""
        if len(m["line"][0]) == 3 and m["line"][0][-1] is None:
            return np.array([self._bone_point(s, self.joint) for s in m["line"]]), None
        v = [self._vertex(s) for s in m["line"]]
        return self.p[v], self.n[v]

    def one(self, m, pts, nrm, sharp=False, ends=1.0):
        """How strongly (0 .. 1) muscle or fat m lifts each point of the left side."""
        L, N = self.line(m)
        w = m["w"] * self.scale
        if len(L) == 1:
            d, s, across = np.linalg.norm(pts - L[0], axis=1), np.full(len(pts), 0.5), None if N is None else nrm @ N[0]
        else:
            seg = np.linalg.norm(np.diff(L, axis=0), axis=1)
            run = np.r_[0, np.cumsum(seg)]
            d, s = np.full(len(pts), 9.0), np.zeros(len(pts))
            across = None if N is None else np.zeros(len(pts))
            for i in range(len(seg)):
                t, di = self._segment(pts, L[i], L[i + 1])
                near = di < d
                d[near], s[near] = di[near], (run[i] + t[near] * seg[i]) / run[-1]
                if N is not None:
                    across[near] = (nrm[near] * (N[i] * (1 - t[near, None]) + N[i + 1] * t[near, None])).sum(1)
        out = (1.0 - np.clip(d / w, 0, 1) ** 2.5) ** 1.2 if sharp else bump(d / w)
        if sharp and len(L) > 1 and not m.get("even"):
            out = out * np.clip(np.sin(np.pi * (0.10 + 0.80 * s)), 0, 1) ** 0.7   # a belly, thinner to its ends
        if across is not None:
            out = out * np.clip((across + 0.1) / 0.6, 0, 1)
        return out

    def sides(self, pts, nrm, fn):
        """fn on the left side and mirrored: the larger of the two at each point."""
        flip = np.array([-1.0, 1.0, 1.0])
        return np.maximum(fn(pts, nrm), fn(pts * flip, nrm * flip))

    def relief(self, pts, nrm, names=None, gain=None):
        """The muscles' own relief (metres at the fullest build): the highest one at each point, so where two meet there is
        a groove."""
        best = np.zeros(len(pts))
        for name, m in MUSCLES.items():
            if names and m["at"] not in names:
                continue
            h = m["h"] * SEX[self.sex].get(name, 1.0)
            best = np.maximum(best, h * self.sides(pts, nrm, lambda p, n: self.one(m, p, n, sharp=True)))
        return best

    def soft(self, table, pts, nrm, at=None):
        """The broad lifts of MASS or FAT added up, softly limited; returns (lift, sag)."""
        lift, sag = np.zeros(len(pts)), np.zeros(len(pts))
        for name, m in table.items():
            if at and m["at"] != at:
                continue
            k = self.sides(pts, nrm, lambda p, n: self.one(m, p, n)) * SEX[self.sex].get(name, 1.0)
            lift += m["h"] * k
            sag += m.get("sag", 0.0) * k
        return lift, sag


def hands_feet_head(p, joint):
    """1 on the hands, on the feet and on the head (0 at the wrist, ankle and jaw line), for the parts with rules of their own."""
    def past(a, b, start, full):
        out = np.zeros(len(p))
        for side in ("_l", "_r"):
            A, B = joint[a + side], joint[b + side]
            ax = (B - A) / np.linalg.norm(B - A)
            near = np.linalg.norm(p - B, axis=1) < 0.30
            out = np.maximum(out, np.where(near, np.clip(((p - B) @ ax - start) / (full - start), 0, 1), 0))
        return out
    hand = past("lowerarm", "hand", -0.03, 0.03)
    foot = np.clip((joint["foot_l"][2] + 0.05 - p[:, 2]) / 0.07, 0, 1)
    head = np.clip((p[:, 2] - joint["head"][2] + 0.035) / 0.05, 0, 1)
    return hand, foot, head


def make(human, sex):
    """{build: move of every base mesh vertex, MakeHuman units}, each on top of the settings creator.json gives its morph."""
    f = Fields(human, sex)
    mac = lambda **k: human.macro(**{**BASE[sex], **k})
    spread = apart_of(sex)
    hand, foot, head = hands_feet_head(f.p, f.joint)
    body = 1 - np.maximum(np.maximum(hand, foot), head)
    N = human.smooth(f.n, 6)
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    down = np.array([0.0, 0.0, -1.0])
    inner = np.clip(-N[:, 0] * np.sign(f.p[:, 0]), 0, 1) * np.clip((f.joint["thigh_l"][2] - f.p[:, 2]) / 0.1, 0, 1)
    room = 1 - 0.5 * inner          # between the thighs there is no room to grow
    body = body * room

    def soft(move):
        """Fat has no edges: its move spread over the skin round it (about 6 cm)."""
        return human.smooth(move, 24)

    gain = WOMAN_MUSCLE if sex == "f" else 1.0
    T = lambda **k: sum(human.target(n.replace("_", "-"), w) for n, w in k.items())
    both = lambda n, w: human.target("l-" + n, w) + human.target("r-" + n, w)
    out = {}

    def skin(move):
        """A move of the skin (metres) as a move of the whole mesh: helpers (clothes, joints) go with the nearest skin."""
        whole = np.zeros_like(human.rest)
        whole[:SKIN] = units(human.smooth(move, 1, 0.35))
        whole[SKIN:] = whole[helper]
        return whole

    def limb(bones):
        w = np.zeros(SKIN)
        for name, rows in human.weights.items():
            if name.endswith(".L") and name.startswith(bones):
                i = np.array([v for v, _ in rows if v < SKIN], dtype=int)
                w[i] += np.array([x for v, x in rows if v < SKIN])
        return human.smooth(np.clip(w, 0, 1), 4)

    arm = limb(("shoulder01", "upperarm", "lowerarm", "wrist", "metacarpal", "finger"))
    leg = limb(("upperleg", "lowerleg", "foot", "toe"))
    mirror = np.array([int(((f.p * [-1, 1, 1] - q) ** 2).sum(1).argmin()) for q in f.p])
    side = (arm - arm[mirror], leg - leg[mirror])

    def apart(name):
        """The arms and legs carried outward with the build."""
        a, b = spread[name]
        return np.outer(side[0] * a + side[1] * b, [1.0, 0.0, 0.0])

    helper = np.array([int(((f.p - q) ** 2).sum(1).argmin()) for q in f.all[SKIN:]])

    # Obese, on top of the heaviest MakeHuman body: that change once more, and the fat where the list says.
    heavy = mac(weight=1.0) - mac(weight=0.5)
    more = heavy * 0.85
    lift, sag = np.zeros(SKIN), np.zeros(SKIN)
    per = {}
    for at in ("belly", "hips", "upper"):
        a, b = f.soft(FAT, f.p, f.n, at)
        k = WOMAN_FAT[at] if sex == "f" else 1.0
        per[at] = (a * k, b * k)
    even = {"belly": 0.80, "hips": 0.70, "upper": 0.80}
    lift = sum(per[a][0] * even[a] for a in per) * body
    sag = sum(per[a][1] * even[a] for a in per) * body
    face = T(head_fat_incr=1.0, neck_double_incr=1.0) + both("cheek-volume-incr", 0.8)
    limbs = both("hand-fingers-diameter-incr", 1.3) + both("foot-scale-horiz-incr", 0.7)
    out["obese"] = more + skin(soft(N * lift[:, None] + down * sag[:, None]) + apart("obese")) + face + limbs
    # More of it in one place (each on its own; a body with less there wears it backwards).
    for at in per:
        a, b = per[at]
        out["fat_" + at] = skin(soft(N * (a * 0.55 * body)[:, None] + down * (b * 0.6 * body)[:, None]))
    out["fat_upper"] = out["fat_upper"] + face * 0.4

    # Massive, on top of the most muscular MakeHuman body.
    strong = mac(muscle=1.0) - mac(muscle=0.5)
    mass = {at: human.smooth(f.soft(MASS, f.p, f.n, at)[0], 6) for at in ("torso", "arms", "legs")}
    relief = {at: f.relief(f.p, f.n, (at,)) for at in mass}
    whole = (sum(mass.values()) + np.maximum.reduce(list(relief.values()))) * gain * body
    hands = both("hand-fingers-diameter-incr", 1.0) + both("foot-scale-horiz-incr", 0.4)
    jaw = T(chin_width_incr=0.5, head_square=0.35, chin_bones_incr=0.4)
    out["massive"] = strong * 0.35 + skin(N * whole[:, None] + apart("massive")) + hands + jaw
    for at in mass:
        out["muscle_" + at] = skin(N * ((mass[at] + relief[at]) * 0.5 * gain * body)[:, None])

    # The frame: petite (narrow, small-boned, slim) and big-boned. Only the flesh and bone widths; the joints themselves
    # move by the frame's joint rule (ColonySim/BodyBuild.h).
    slim = mac(weight=0.0, muscle=0.25) - mac(weight=0.5, muscle=0.5)
    out["petite"] = slim * 0.45 + T(neck_scale_horiz_decr=0.5, neck_scale_depth_decr=0.35, torso_scale_depth_decr=0.45,
                                    torso_scale_horiz_decr=0.35, hip_scale_horiz_decr=0.30, chin_width_decr=0.35, head_scale_horiz_decr=0.12) \
        + both("hand-fingers-diameter-decr", 0.8) + both("foot-scale-horiz-decr", 0.6) + skin(apart("petite"))
    out["bigboned"] = T(neck_scale_horiz_incr=0.45, neck_scale_depth_incr=0.4, torso_scale_depth_incr=0.45, torso_scale_horiz_incr=0.35,
                        hip_scale_horiz_incr=0.25, hip_scale_depth_incr=0.2, chin_width_incr=0.45, chin_bones_incr=0.4) \
        + both("hand-fingers-diameter-incr", 0.7) + both("foot-scale-horiz-incr", 0.6) + skin(apart("bigboned"))
    return out


def write(path, move):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    rows = np.where(np.abs(move).max(axis=1) > 4e-4)[0]
    text = "".join(f"{i} {move[i, 0]:.4f} {move[i, 1]:.4f} {move[i, 2]:.4f}\n" for i in rows)
    with open(path, "wb") as f:   # no time stamp, so the same shapes are the same file
        with gzip.GzipFile(filename="", mode="wb", fileobj=f, mtime=0) as z:
            z.write(text.encode())
    return len(rows)


def main():
    human = Human(sys.argv[1])
    f = Fields(human, "m")
    with open(os.path.join(OUT, "muscles.json"), "w", encoding="utf-8", newline="\n") as out:   # for mh_muscle_map.py
        json.dump({name: {"verts": [f._vertex(q) for q in m["line"]], "w": m["w"], "h": m["h"], "even": bool(m.get("even"))}
                   for name, m in MUSCLES.items()}, out, indent=0)
    for sex in ("m", "f"):
        for name, move in make(human, sex).items():
            n = write(os.path.join(OUT, f"{sex}_{name}.target.gz"), move)
            print(sex, name, n, "points, largest move", round(float(np.linalg.norm(move, axis=1).max()) * 10, 1), "cm")


if __name__ == "__main__":
    main()
