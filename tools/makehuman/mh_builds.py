# The body builds MakeHuman has no slider for (docs/design/body-builds.md, sneed 2026-12-23: "petite ... to jacked ... obese
# ... some people get fat more in legs vs chest ... hands etc change too"): written as ordinary MakeHuman target files,
# assets/mh_builds/<f|m>_<build>.target.gz, which creator.json's morphs name as "{builds}/m_massive". From there on they are
# sliders like any other: the body, every garment, hair cap and artificial limb is fitted to them by the usual steps.
#
# A build is a rule, not a sculpt: mh_muscles.py lists each muscle once, between the lines it really has as borders; FAT
# lists where fat gathers, as lines over the skin of the average man, and FOLDS where it creases over itself. Points are kept
# as mesh vertices, so the same lists fit the woman. The same muscles also give the muscle normal map (mh_muscle_map.py), so
# shape and fine relief always agree. Faces follow by the same sliders (FACES).
#
#   python tools/makehuman/mh_builds.py <MakeHuman data folder>     (needs numpy; the data is MakeHuman's own, CC0)
import gzip
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mh_muscles as muscles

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


# ---------------------------------------------------------------- where fat gathers
# A line over the skin of the left side: points as (x, y, z) in metres on the average man standing with his arms out (the
# creator's own fitting pose), or as (bone, share of the way to its end, degrees round it: 0 front, 90 outward, 180 back,
# -90 inward; None: round the bone), then its half width and height. (The muscles are mh_muscles.py's.)
# Where fat gathers at obese: the same kind of line, with a pull straight down for what hangs. "at" is the slider that
# takes more of it: belly, hips (and legs), upper (chest, arms, neck).
FAT = {
    "Belly": dict(line=[(0.0, -0.14, 1.01), (0.0, -0.14, 1.12)], w=0.29, h=0.165, sag=0.035, at="belly"),
    "BellyLow": dict(line=[(0.0, -0.13, 0.975), (0.09, -0.12, 0.99)], w=0.17, h=0.045, sag=0.025, at="belly"),
    "Flank": dict(line=[(0.150, -0.02, 1.03), (0.142, 0.0, 1.16)], w=0.21, h=0.060, sag=0.004, at="belly"),
    "BackLow": dict(line=[(0.05, 0.06, 1.06), (0.09, 0.05, 1.08)], w=0.16, h=0.030, sag=0.0, at="belly"),
    "Hips": dict(line=[(0.150, 0.0, 1.00), (0.165, 0.0, 0.84)], w=0.20, h=0.060, sag=0.0, at="hips"),
    "Seat": dict(line=[(0.08, 0.09, 0.94), (0.10, 0.08, 0.89)], w=0.15, h=0.060, sag=0.016, at="hips"),
    "Thigh": dict(line=[("thigh", 0.05, None), ("thigh", 0.40, None), ("thigh", 0.80, None)], w=0.26, h=0.060, sag=0.0, at="hips"),
    "Knee": dict(line=[("thigh", 0.90, -40)], w=0.09, h=0.015, sag=0.006, at="hips"),
    "Shin": dict(line=[("calf", 0.05, None), ("calf", 0.35, None), ("calf", 0.90, None)], w=0.15, h=0.027, sag=0.0, at="hips"),
    "Chest": dict(line=[(0.085, -0.15, 1.275), (0.13, -0.13, 1.27)], w=0.095, h=0.046, sag=0.026, at="upper"),
    "BackHigh": dict(line=[(0.05, 0.07, 1.30), (0.12, 0.07, 1.28)], w=0.17, h=0.036, sag=0.006, at="upper"),
    "Armpit": dict(line=[(0.165, 0.0, 1.27), (0.158, 0.0, 1.21)], w=0.12, h=0.044, sag=0.010, at="upper"),
    "Shoulder": dict(line=[(0.19, -0.02, 1.44), (0.25, -0.02, 1.36)], w=0.13, h=0.024, sag=0.0, at="upper"),
    "UpperArm": dict(line=[("upperarm", 0.25, None), ("upperarm", 0.55, None), ("upperarm", 0.92, None)], w=0.18, h=0.031, sag=0.0, at="upper"),
    "UpperArmUnder": dict(line=[("upperarm", 0.40, -165), ("upperarm", 0.70, -165)], w=0.075, h=0.022, sag=0.012, at="upper"),
    "LowerArm": dict(line=[("lowerarm", 0.0, None), ("lowerarm", 0.40, None), ("lowerarm", 0.95, None)], w=0.13, h=0.017, sag=0.0, at="upper"),
    "Neck": dict(line=[(0.05, -0.03, 1.55), (0.055, 0.0, 1.49)], w=0.10, h=0.030, sag=0.0, at="upper"),
    "Nape": dict(line=[(0.0, 0.05, 1.52)], w=0.10, h=0.016, sag=0.0, at="upper"),
}
# Where the fat folds over itself, on top: lines pressed in (depth in metres), narrow and with the flesh above them hanging.
FOLDS = {
    "Apron": dict(line=[(0.0, -0.10, 0.935), (0.07, -0.095, 0.945), (0.115, -0.065, 0.965)], w=0.045, h=0.030, at="belly"),
    "FlankLow": dict(line=[(0.150, -0.02, 1.055), (0.135, 0.05, 1.075), (0.06, 0.075, 1.085)], w=0.034, h=0.020, at="belly"),
    "FlankHigh": dict(line=[(0.145, -0.02, 1.165), (0.125, 0.06, 1.185), (0.05, 0.08, 1.200)], w=0.032, h=0.018, at="belly"),
    "ChestUnder": dict(line=[(0.035, -0.145, 1.225), (0.10, -0.135, 1.215), (0.155, -0.07, 1.235)], w=0.036, h=0.024, at="upper"),
    "SeatUnder": dict(line=[(0.035, 0.09, 0.855), (0.09, 0.08, 0.850), (0.13, 0.04, 0.862)], w=0.030, h=0.014, at="hips"),
    "KneeInner": dict(line=[("thigh", 0.90, -75), ("thigh", 0.93, -30)], w=0.026, h=0.007, at="hips"),
}
# The head follows the body by the same sliders: MakeHuman's own face shapes, by build ("both" names are left and right).
FACES = {
    "obese": dict(one=dict(head_fat_incr=1.0, head_round=0.35, neck_double_incr=1.5, neck_scale_horiz_incr=1.2, neck_scale_depth_incr=1.1,
                           neck_back_scale_depth_incr=0.8, nose_width3_incr=0.25),
                  both=dict(cheek_volume_incr=0.9, cheek_inner_incr=0.15, cheek_trans_down=0.2, cheek_bones_decr=0.3, eye_scale_decr=0.15,
                            eye_eyefold_down=0.5, eye_bag_incr=0.4)),
    "massive": dict(one=dict(chin_width_incr=1.0, head_square=0.60, chin_bones_incr=0.9, chin_prominent_incr=0.35, eyebrows_trans_forward=0.45,
                             eyebrows_trans_down=0.25, forehead_temple_incr=0.35, neck_scale_horiz_incr=1.3, neck_scale_depth_incr=1.3,
                             neck_back_scale_depth_incr=1.2, nose_width1_incr=0.25),
                    both=dict(cheek_bones_incr=0.6, cheek_inner_decr=0.35, cheek_volume_decr=0.15)),
    "petite": dict(one=dict(neck_scale_horiz_decr=0.5, neck_scale_depth_decr=0.35, chin_width_decr=0.6, head_scale_horiz_decr=0.15,
                            chin_bones_decr=0.3, head_oval=0.25, neck_double_decr=0.3),
                   both=dict(cheek_volume_decr=0.45)),
    "bigboned": dict(one=dict(neck_scale_horiz_incr=0.45, neck_scale_depth_incr=0.4, chin_width_incr=0.55, chin_bones_incr=0.5, head_rectangular=0.2),
                     both=dict(cheek_bones_incr=0.3)),
}
# ... and the fat of an obese head that they lack: a rounder double chin, and the roll on the nape.
FACE_FAT = {
    "Chin": dict(line=[(0.0, -0.110, 1.545)], w=0.045, h=0.010, sag=0.002),
    "NapeRoll": dict(line=[(0.0, 0.055, 1.560), (0.045, 0.035, 1.560)], w=0.045, h=0.012, sag=0.003),
}
# Muscle that MakeHuman has sculpted itself, under the listed muscles.
SCULPTED = dict(one=dict(torso_muscle_dorsi_incr=1.0, torso_muscle_pectoral_incr=1.0, torso_vshape_incr=1.0, stomach_tone_incr=1.0),
                both=dict(upperarm_muscle_incr=0.6, upperarm_shoulder_muscle_incr=1.0, lowerarm_muscle_incr=0.3, upperleg_muscle_incr=1.0,
                          lowerleg_muscle_incr=1.0))
EYES = 0.925      # the lower lids, share of the height
SEX = {"m": {}, "f": dict(Chest=0.9)}
WOMAN_GAINS = {"PecUpper": 0.8, "PecLower": 0.2, "Trapezius": 0.75, "Sternomastoid": 0.7}
WOMAN_MUSCLE = 0.72   # a woman's fullest build beside the man's
WOMAN_FACE = 0.45     # ... and how much of his jaw and brow she gets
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

    def one(self, m, pts, nrm):
        """How strongly (0 .. 1) fat m lifts each point of the left side."""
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
        out = bump(d / w)
        if across is not None:
            out = out * np.clip((across + 0.1) / 0.6, 0, 1)
        return out

    def sides(self, pts, nrm, fn):
        """fn on the left side and mirrored: the larger of the two at each point."""
        flip = np.array([-1.0, 1.0, 1.0])
        return np.maximum(fn(pts, nrm), fn(pts * flip, nrm * flip))

    def soft(self, table, pts, nrm, at=None):
        """The broad lifts of FAT added up, softly limited; returns (lift, sag)."""
        lift, sag = np.zeros(len(pts)), np.zeros(len(pts))
        for name, m in table.items():
            if at and m["at"] != at:
                continue
            k = self.sides(pts, nrm, lambda p, n: self.one(m, p, n)) * SEX[self.sex].get(name, 1.0)
            lift += m["h"] * k
            sag += m.get("sag", 0.0) * k
        return lift, sag


def muscle_figure(human):
    """The figure mh_muscles.py lays its lists out on: MakeHuman's own muscular man."""
    c = metres(human.rest + human.macro(**{**BASE["m"], "muscle": 1.0}) + targets(human, SCULPTED))
    c[:, 2] -= c[:SKIN, 2].min()
    arm = np.zeros(SKIN)
    for name, rows in human.weights.items():
        if name.startswith(("upperarm", "lowerarm", "wrist", "metacarpal", "finger")):
            for v, x in rows:
                if v < SKIN:
                    arm[v] += x
    return muscles.Figure(c[:SKIN], human.faces, {b: c[v].mean(0) for b, v in human.joint_verts.items()}, arm)


def targets(human, spec, share=1.0):
    """MakeHuman targets added up: {"one": {name: weight}, "both": the left and right ones}."""
    name = lambda n: n.replace("_", "-")
    return share * (sum(human.target(name(n), w) for n, w in spec.get("one", {}).items())
                    + sum(human.target(s + name(n), w) for n, w in spec.get("both", {}).items() for s in ("l-", "r-")))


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


def make(human, sex, figure):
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
    T = lambda **k: targets(human, {"one": k})
    both = lambda n, w: human.target("l-" + n, w) + human.target("r-" + n, w)
    out = {}

    def skin(move, ease=0.35):
        """A move of the skin (metres) as a move of the whole mesh: helpers (clothes, joints) go with the nearest skin."""
        whole = np.zeros_like(human.rest)
        whole[:SKIN] = units(human.smooth(move, 1, ease))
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
    jaw = np.clip((f.p[:, 2] - f.joint["head"][2] + 0.075 * f.scale) / 0.07, 0, 1)      # 1 from the chin up
    more = heavy * 0.85
    more[:SKIN] *= 1 - 0.6 * jaw[:, None]          # the head has its own list
    more[SKIN:] *= 1 - 0.6 * jaw[helper][:, None]
    lift, sag = np.zeros(SKIN), np.zeros(SKIN)
    per = {}
    for at in ("belly", "hips", "upper"):
        a, b = f.soft(FAT, f.p, f.n, at)
        k = WOMAN_FAT[at] if sex == "f" else 1.0
        per[at] = (a * k, b * k)
    even = {"belly": 0.80, "hips": 0.70, "upper": 0.80}
    crease = np.zeros(SKIN)
    for m in FOLDS.values():
        crease = np.maximum(crease, m["h"] * f.sides(f.p, f.n, lambda p, n: f.one(m, p, n)))
    lift = sum(per[a][0] * even[a] for a in per) * body
    sag = sum(per[a][1] * even[a] for a in per) * body
    face = targets(human, FACES["obese"])
    # MakeHuman's fat cheeks dig a pit beside the nose: there the change runs evenly over the skin.
    nose = np.array([0.028, f.p[:, 1][f.p[:, 2] > 0.85 * f.p[:, 2].max()].min() + 0.02, 0.905 * f.p[:, 2].max()])
    low = bump(np.linalg.norm(np.abs(f.p) * [1, 0, 1] + f.p * [0, 1, 0] - nose, axis=1) / 0.045)[:, None]
    low *= np.clip((EYES * f.p[:, 2].max() - f.p[:, 2]) / 0.02, 0, 1)[:, None]
    face[:SKIN] += (human.smooth(face[:SKIN], 14) - face[:SKIN]) * low
    lift_face, sag_face = f.soft(FACE_FAT, f.p, f.n)
    face += skin(human.smooth(N * lift_face[:, None] + down * sag_face[:, None], 3))
    limbs = both("hand-fingers-diameter-incr", 1.3) + both("foot-scale-horiz-incr", 0.7)
    out["obese"] = more + skin(soft(N * lift[:, None] + down * sag[:, None]) * (1 - jaw)[:, None] - N * (crease * body)[:, None] + apart("obese")) + face + limbs
    # More of it in one place (each on its own; a body with less there wears it backwards).
    for at in per:
        a, b = per[at]
        out["fat_" + at] = skin(soft(N * (a * 0.55 * body)[:, None] + down * (b * 0.6 * body)[:, None]))
    out["fat_upper"] = out["fat_upper"] + face * 0.4

    # Massive, on top of the most muscular MakeHuman body: what MakeHuman sculpted, then every muscle of the list.
    strong = metres(human.rest + mac(muscle=1.0) + targets(human, SCULPTED))[:SKIN]
    M = human.smooth(human.normals(strong), 6)
    M /= np.maximum(np.linalg.norm(M, axis=1, keepdims=True), 1e-9)
    gains = WOMAN_GAINS if sex == "f" else {}
    neck = np.clip((f.p[:, 2] - f.joint["head"][2] + 0.10) / 0.14, 0, 1)      # the neck's muscles run out under the jaw
    bare = (1 - np.maximum(np.maximum(hand, foot), neck * neck * (3 - 2 * neck)))
    hands = both("hand-fingers-diameter-incr", 1.0) + both("foot-scale-horiz-incr", 0.5)
    whole = muscles.swelling(figure, human.faces, None, gains) * gain * bare
    out["massive"] = targets(human, SCULPTED, gain) + skin(M * whole[:, None] + apart("massive"), 0.0) + hands + targets(human, FACES["massive"], WOMAN_FACE if sex == "f" else 1.0)
    for at in ("torso", "arms", "legs"):
        out["muscle_" + at] = skin(M * (muscles.swelling(figure, human.faces, (at,), gains) * 0.25 * gain * bare)[:, None])

    # The frame: petite (narrow, small-boned, slim) and big-boned. Only the flesh and bone widths; the joints themselves
    # move by the frame's joint rule (ColonySim/BodyBuild.h).
    slim = mac(weight=0.0, muscle=0.25) - mac(weight=0.5, muscle=0.5)
    out["petite"] = slim * 0.45 + T(torso_scale_depth_decr=0.45, torso_scale_horiz_decr=0.35, hip_scale_horiz_decr=0.30) + targets(human, FACES["petite"]) \
        + both("hand-fingers-diameter-decr", 0.8) + both("foot-scale-horiz-decr", 0.6) + skin(apart("petite"))
    out["bigboned"] = T(torso_scale_depth_incr=0.45, torso_scale_horiz_incr=0.35, hip_scale_horiz_incr=0.25, hip_scale_depth_incr=0.2) \
        + targets(human, FACES["bigboned"]) + both("hand-fingers-diameter-incr", 0.7) + both("foot-scale-horiz-incr", 0.6) + skin(apart("bigboned"))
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
    figure = muscle_figure(human)
    figure.save(os.path.join(OUT, "muscles.npz"))        # for mh_muscle_map.py
    for sex in ("m", "f"):
        for name, move in make(human, sex, figure).items():
            n = write(os.path.join(OUT, f"{sex}_{name}.target.gz"), move)
            print(sex, name, n, "points, largest move", round(float(np.linalg.norm(move, axis=1).max()) * 10, 1), "cm")


if __name__ == "__main__":
    main()
