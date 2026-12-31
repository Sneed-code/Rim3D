"""Real people's movement for anything on two legs (docs/design/monster-making.md "Recorded movement"): the whole body of a recording, its weight, hips,
shoulders, arms and every step, carried over to a monster's own shape and size. Nothing in it is invented here.

  "moves": {"Walk": {"from": "Heavyset_FW"}, "Run": {"from": "cmu 09_05", "pace": 5.4}, "Idle": {"from": "Heavyset_ID", "at": [2, 9]},
            "Attack": {"from": "cmu 79_01", "at": [1.2, 3.1], "hit": 1.9, "land": 0.5, "long": 1.5}}                          in rigs.json

from: a take of the 100STYLE library (Ian Mason et al., CC BY 4.0; <style>_<FW walk, FR run, ID standing>) or of CMU's (`cmu <take>`, free for any use), fetched once.
at: seconds of it. pace: metres a second (else the one that suits its size). slow: how much longer than a person it takes over everything (else by its size:
a leg twice as long swings 1.4 times as slowly). hit, land: the moment of the recording that strikes, and when that shall be. much: {"Head": 0.5}, share of
a bone's movement ("all": of everything, 1.8 for one that stands about more restlessly than the person did). lean: degrees further forward. bow: so many as it strikes. stretch: {"L": 0.28}, an arm of clay grows by that share just then. wide: arms this many degrees further from its body. posture: {"Arm": 0.35}, share of how the person held them
all the while (muscle men hold their fists up). mirror: the other way round. keeps: ["ArmR"], limbs that go on doing what the monster's own act (acts*.py) has them do, a hand on a
staff, both on a sword, but carried by the recorded chest; or {"ArmR": "ground"}, not carried: a staff that stands. Whatever no recording has, a face, ears, fingers, stays its own act's too.
A monster's own way of standing stays: what is carried over is how far a person moves from how they stand at ease."""
import json
import math
import os
import struct
import subprocess

import numpy as np
from scipy.interpolate import PchipInterpolator

from stride import blend, rot

FPS = 60
STORE = os.environ.get("RECORDED", os.path.expanduser("~/work/recorded"))
LIBRARY = {"style": "https://huggingface.co/datasets/codepawl/100style-glb/resolve/main/", "cmu": "https://huggingface.co/datasets/codepawl/cmu-mocap-glb/resolve/main/"}
# What each of our bones follows, the first there is: 100STYLE's joints, CMU's joints.
FOLLOWS = {"Body": ("Hips", "root"), "Spine1": ("Chest2", "upperback"), "Belly": ("Chest2", "upperback"), "Trunk1": ("Chest2", "upperback"), "Spine2": ("Chest3", "upperback"), "Chest": ("Chest4", "thorax"), "Trunk2": ("Chest4", "thorax"),
           "Neck": ("Neck", "lowerneck"), "Head": ("Head", "head"), "Crown": ("Head", "head")}
for s, w, c in (("L", "Left", "l"), ("R", "Right", "r")):
    FOLLOWS.update({f"Arm{s}_Clav": (w + "Collar", c + "clavicle"), f"Shoulder{s}": (w + "Collar", c + "clavicle"), f"Arm{s}_Upper": (w + "Shoulder", c + "humerus"), f"Arm{s}_Fore": (w + "Elbow", c + "radius"), f"Arm{s}_Hand": (w + "Wrist", c + "wrist"),
                    f"{s}_Upper": (w + "Hip", c + "femur"), f"{s}_Fore": (w + "Knee", c + "tibia"), f"{s}_Hand": (w + "Ankle", c + "foot"), f"{s}_Toe": (w + "Toe", c + "toes")})
TURN = np.array([[1.0, 0.0, 0.0], [0.0, 0.0, -1.0], [0.0, 1.0, 0.0]])          # theirs (y up, facing +z) to ours (z up, facing -y)


def mats(q):
    x, y, z, w = (q / np.maximum(np.linalg.norm(q, axis=-1, keepdims=True), 1e-12)).T
    return np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w),
                     1 - 2 * (x * x + y * y)], 1).reshape(-1, 3, 3)


def upright(M):
    u, _, vt = np.linalg.svd(M)
    d = np.sign(np.linalg.det(u @ vt))
    u[..., :, 2] *= d[..., None]
    return u @ vt


def calm(v, frames):
    if frames <= 0:
        return v
    from scipy.ndimage import gaussian_filter1d
    out = gaussian_filter1d(v, frames, axis=0, mode="nearest")
    return upright(out) if v.ndim >= 3 and v.shape[-2:] == (3, 3) else out


def take(name):
    """Every joint's turn and place, sixty a second, metres."""
    lib, one = ("cmu", name[4:]) if name.startswith("cmu ") else ("style", name)
    path = f"{STORE}/{lib}_{one}.npz"
    if not os.path.exists(path):
        os.makedirs(STORE, exist_ok=True)
        index = f"{STORE}/{lib}.jsonl"
        if not os.path.exists(index):
            subprocess.run(["curl", "-sfL", "-o", index, LIBRARY[lib] + "metadata.jsonl"], check=True)
        row = next(r for r in map(json.loads, open(index, encoding="utf-8")) if (r["id"].split("-")[0] if lib == "cmu" else r["id"]) == one)
        subprocess.run(["curl", "-sfL", "--max-time", "40", "--speed-limit", "1000", "--speed-time", "8", "--retry", "6", "--retry-all-errors", "-o", path + ".glb", LIBRARY[lib] + row["files"]["skeleton"]], check=True)
        names, P, R = read(path + ".glb")
        np.savez_compressed(path, names=names, P=P.astype(np.float32), R=R.astype(np.float32))
        os.remove(path + ".glb")
    d = np.load(path)
    return {str(n): i for i, n in enumerate(d["names"])}, d["P"].astype(float), d["R"].astype(float)


def read(path):
    raw = open(path, "rb").read()
    size = struct.unpack("<I", raw[12:16])[0]
    doc, body = json.loads(raw[20:20 + size]), raw[28 + size:]

    def numbers(index):
        a = doc["accessors"][index]
        view = doc["bufferViews"][a["bufferView"]]
        wide = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[a["type"]]
        assert a["componentType"] == 5126
        return np.frombuffer(body, "<f4", a["count"] * wide, view.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, wide).astype(float)
    nodes, keys = doc["nodes"], {}
    parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
    clip = doc["animations"][0]
    for c in clip["channels"]:
        s = clip["samplers"][c["sampler"]]
        keys[c["target"]["node"], c["target"]["path"]] = numbers(s["input"])[:, 0], numbers(s["output"])
    t = np.arange(0.0, max(k[0][-1] for k in keys.values()) + 1e-6, 1 / FPS)

    def track(i, what, rest):
        if (i, what) not in keys:
            return np.tile(np.array(nodes[i].get(what, rest), float), (len(t), 1))
        at, v = keys[i, what]
        v = v.copy()
        if what == "rotation":
            flip = np.cumprod(np.concatenate([[1.0], np.where((v[1:] * v[:-1]).sum(1) < 0, -1.0, 1.0)]))
            v *= flip[:, None]
        return np.stack([np.interp(t, at, v[:, k]) for k in range(v.shape[1])], 1)
    W, X, names = {}, {}, []

    def go(i):
        if i in W:
            return
        r, p = mats(track(i, "rotation", (0, 0, 0, 1))), track(i, "translation", (0, 0, 0))
        if i in parent:
            go(parent[i])
            r, p = W[parent[i]] @ r, X[parent[i]] + np.einsum("fij,fj->fi", W[parent[i]], p)
        W[i], X[i] = r, p
    for i, n in enumerate(nodes):
        go(i)
        names.append(n.get("name", str(i)))
    return names, np.stack([X[i] for i in range(len(nodes))], 1) @ TURN.T, TURN @ np.stack([W[i] for i in range(len(nodes))], 1) @ TURN.T


def heading(at, P):
    """Which way it faces, radians, from hips and shoulders."""
    j = lambda b: P[:, at[next(n for n in FOLLOWS[b] if n in at)]]
    side = (j("L_Upper") - j("R_Upper")) + 0.5 * (j("ArmL_Upper") - j("ArmR_Upper"))
    return np.unwrap(np.arctan2(side[:, 1], side[:, 0]))


def level(yaw):
    c, s = np.cos(yaw), np.sin(yaw)
    return np.stack([np.stack([c, s, 0 * c], -1), np.stack([-s, c, 0 * c], -1), np.stack([0 * c, 0 * c, 0 * c + 1], -1)], -2)      # turns that yaw away


class Ease:
    """How a person stands at ease: each joint's turn, how high the hips are, where the feet are under them. One for both libraries."""
    known = {}

    def __new__(cls, at, P, R):
        key = "Hips" in at
        if key not in cls.known:
            me = super().__new__(cls)
            a, p, r = take("Neutral_ID")
            Y = level(heading(a, p))
            me.R = {b: upright((Y @ r[:, a[n[0]]]).mean(0)[None])[0] for b, n in FOLLOWS.items()}
            f = lambda b: np.einsum("fij,fj->fi", Y, p[:, a[FOLLOWS[b][0]]] - p[:, a["Hips"]]).mean(0)
            me.foot = {s: (f(s + "_Toe"), f(s + "_Hand")) for s in "LR"}
            lows = np.percentile(p[:, [a["LeftToe"], a["RightToe"]], 2], 20)
            me.high, me.toe, me.ankle = np.median(p[:, a["Hips"], 2]) - lows, 0.0, np.median(p[:, a["LeftAnkle"], 2]) - lows
            me.leg = np.linalg.norm(p[0, a["LeftHip"]] - p[0, a["LeftKnee"]]) + np.linalg.norm(p[0, a["LeftKnee"]] - p[0, a["LeftAnkle"]])
            if not key:                                                  # the other library's people: their own measures
                leg = np.linalg.norm(P[0, at["lfemur"]] - P[0, at["ltibia"]]) + np.linalg.norm(P[0, at["ltibia"]] - P[0, at["lfoot"]])
                k = leg / me.leg
                me.foot, me.high, me.ankle, me.leg = {s: (v[0] * k, v[1] * k) for s, v in me.foot.items()}, me.high * k, me.ankle * k, leg
            cls.known[key] = me
        return cls.known[key]


def mirrored(at, P, R):
    M = np.diag((-1.0, 1.0, 1.0))
    other = lambda n: n.replace("Left", "#").replace("Right", "Left").replace("#", "Right") if n[0].isupper() else {"l": "r", "r": "l"}[n[0]] + n[1:] if n[0] in "lr" and {"l": "r", "r": "l"}[n[0]] + n[1:] in at else n
    order = [at[other(n)] for n in at]
    return at, P[:, order] @ M, M @ R[:, order] @ M


def stands(p, floor, leg):
    """When a foot carries: its toe joint still, and low."""
    v = np.linalg.norm(np.gradient(calm(p, 1.5), axis=0)[:, :2], axis=1) * FPS
    on = (v < 0.55 * leg) & (p[:, 2] < floor + 0.09 * leg)
    edge = np.flatnonzero(np.diff(np.concatenate([[0], on.astype(int), [0]])))
    for a, b in edge.reshape(-1, 2):
        if b - a < 4:
            on[a:b] = False
    return on


def rounds(at, P, R, want=None):
    """The best single round of two steps in a take: straight, at one pace, ending as it began. The left foot has just come down."""
    j = lambda b: at[next(n for n in FOLLOWS[b] if n in at)]
    toe, leg = P[:, j("L_Toe")], Ease(at, P, R).leg
    on = stands(toe, np.percentile(toe[:, 2], 5), leg)
    lands = np.flatnonzero(on[1:] & ~on[:-1]) + 1
    yaw, hips = heading(at, P), P[:, j("Body")]
    best = (1e9, 0, 0)
    for a in lands:
        for b in lands[(lands > a + 18) & (lands < a + 130)][:1]:
            if a < 7 or b + 7 >= len(P):
                continue
            way = hips[b, :2] - hips[a, :2]
            v = np.linalg.norm(way) / (b - a) * FPS
            A = (P[a - 6:a + 7] - hips[a]) @ level(yaw[a:a + 1])[0].T
            B = (P[b - 6:b + 7] - hips[b]) @ level(yaw[b:b + 1])[0].T
            off = np.abs(A - B).mean() / leg
            bent = abs(yaw[b] - yaw[a]) + abs((math.atan2(way[0], -way[1]) - np.median(yaw[a:b]) + math.pi) % (2 * math.pi) - math.pi)
            cost = off + 0.25 * bent + (0.6 * abs(math.log(max(v, 0.1) / want)) if want else 0) + (0.2 if v < 0.4 else 0)
            if cost < best[0]:
                best = (cost, a, b)
    return best


def ours(rig, b):
    """What a body calls this bone: its legs may be L_ or LegL_, its hips are whatever all else hangs on."""
    return b if b in rig.at else "Leg" + b if "Leg" + b in rig.at else rig.names[0] if b == "Body" else None


class Moves:
    """One recording on one body: `act(t)`, seconds on its own clock."""

    def __init__(self, rig, what, kind):
        self.rig = rig
        at, P, R = take(what["from"])
        if what.get("mirror"):
            at, P, R = mirrored(at, P, R)
        ease = Ease(at, P, R)
        j = lambda b: at[next(n for n in FOLLOWS[b] if n in at)]
        self.goes = kind in ("Walk", "Run")
        if self.goes:
            if "at" in what:
                a, b = (round(q * FPS) for q in what["at"])
            else:
                _, a, b = rounds(at, P, R, what.get("person"))
        else:
            a, b = (round(q * FPS) for q in what["at"])
        n = b - a
        self.take_at = a / FPS, b / FPS
        pad = min(24, a, len(P) - b - 1) if self.goes or what["again"] else 0
        cut = slice(a - pad, b + pad + 1)
        yaw = heading(at, P[cut])
        # Its frame: for one on its way a line at an even pace, else the spot it began on.
        hips, floor = P[cut, j("Body")], np.percentile(P[:, [j("L_Toe"), j("R_Toe")], 2], 8)
        if self.goes:
            step = (hips[pad + n] - hips[pad]) * (1, 1, 0) / n
            way = math.atan2(step[0], -step[1])
            line = hips[pad:pad + n].mean(0) * (1, 1, 0) + step * (np.arange(len(hips)) - pad - (n - 1) / 2)[:, None]
            v = np.linalg.norm(step) * FPS
        else:
            way, line, v = np.median(yaw), np.tile(hips[pad:pad + n].mean(0) * (1, 1, 0), (len(hips), 1)), 0.0
            if "hit" in what:
                line = np.tile(hips[pad] * (1, 1, 0), (len(hips), 1))
        Y = level(np.full(1, way))[0]
        put = lambda q: (q - line - (0, 0, floor)) @ Y.T
        own = lambda b: ours(rig, b)
        tall = rig.head[rig.at[own("L_Upper") or rig.names[0]], 2]                         # one without legs is as big as it hangs high
        self.size = k = tall / ease.leg / 1.06
        slow = what.get("slow", math.sqrt(k))
        self.pace = what.get("pace", rig.rules[kind.lower()] if self.goes else 0.0) if self.goes else 0.0
        ahead = self.pace * slow / (v * k) if self.goes else 1.0            # its steps are this much longer for its legs than the person's
        self.ahead, self.person = ahead, v
        scale = np.array((k * what.get("astride", 0.9), k * ahead, k))
        # How each bone is turned from how it stands at ease.
        names = [b for b in FOLLOWS if own(b) and not (b == "Belly" and "Spine1" in rig.at) and not b.endswith("_Toe") and not (b[:2] in ("L_", "R_") and (b.endswith("_Hand") or own(b[:2] + "Mid")))]
        D = {b: calm(Y @ R[cut, j(b)], 1.2) @ ease.R[b].T for b in names}
        feet = {}
        for s in "LR":
            if not own(f"{s}_Hand"):
                continue
            H = calm(Y @ R[cut, j(s + "_Hand")], 0.8) @ ease.R[s + "_Hand"].T
            T = calm(Y @ R[cut, j(s + "_Toe")], 0.8) @ ease.R[s + "_Toe"].T
            toe, on = put(P[cut, j(s + "_Toe")]), stands(P[cut, j(s + "_Toe")], floor, ease.leg)
            ankle = put(P[cut, j(s + "_Hand")])
            high = np.maximum(0, np.minimum(toe[:, 2], ankle[:, 2] - ease.ankle * 0.8))
            on &= high < 0.05 * ease.leg
            feet[own(f"{s}_Hand")[:-5]] = [H, T, (toe - (*(ease.foot[s][0][:2]), 0)) * scale, on, high * k * what.get("lift", 1.0)]
        body = (put(hips) - (0, 0, ease.high)) * scale
        body[:, 1] = (put(hips)[:, 1] - put(hips)[pad:pad + n, 1].mean() * self.goes) * k
        # A round runs into itself: its end is laid over what came before its beginning.
        if pad:
            m = pad
            w = 0.5 - 0.5 * np.cos(np.pi * np.arange(m + 1) / m)
            w = w[:, None]

            def close(v_):
                out = v_[pad:pad + n + 1].copy()
                old = v_[:m + 1]
                here = out[n - m:]
                ww = w if v_.ndim == 2 else w[..., None] if v_.ndim == 3 else w[:, 0]
                mixed = here * (1 - ww) + old * ww
                out[n - m:] = upright(mixed) if v_.ndim == 3 else mixed
                out[n] = out[0]
                return out
            D = {b: close(q) for b, q in D.items()}
            body = close(body)
            for f in feet.values():
                f[0], f[1], f[2], f[4] = close(f[0]), close(f[1]), close(f[2]), close(f[4])
                on = f[3][pad:pad + n + 1].copy()
                on[n] = on[0]
                f[3] = on
        # Of how the person held themselves all the while only a share: the monster has a way of its own to hold its arms.
        for b, share in {"Arm": 0.35, "Head": 0.5, **what.get("posture", {})}.items():
            for q in D:
                if q.startswith(b):
                    mean = upright(D[q][:-1].mean(0)[None])[0]
                    D[q] = D[q] @ mean.T @ blend(np.eye(3), mean, share) if share < 1 else D[q]
        # What carries stays where it is on the ground.
        self.D, self.feet, self.body, self.n = D, feet, body, n
        for f in feet.values():
            again = 3 if self.goes else 1
            tile = lambda q: np.concatenate([q[:n]] * (again - 1) + [q])
            step = np.arange(n * again + 1)[:, None] * np.array((0, -self.pace * slow / FPS, 0))
            world, on = tile(f[2]) + step, tile(f[3])
            edge = np.flatnonzero(np.diff(np.concatenate([[0], on.astype(int), [0]]))).reshape(-1, 2)
            off, known = np.zeros_like(world), np.zeros(len(world), bool)
            for p, q in edge:
                off[p:q], known[p:q] = np.median(world[p:q], 0) - world[p:q], True
            if known.sum() > 1:
                x = np.arange(len(world))
                for c in (0, 1):
                    off[:, c] = PchipInterpolator(x[known], off[known, c])(np.clip(x, x[known][0], x[known][-1]))
            f[2] = (world + off * (1, 1, 0) - step)[n * (again // 2):][:n + 1]
        self.names, self.what = names, what
        # Its clock: seconds in, frames of the recording out.
        long = what.get("long", n / FPS * slow)
        if "hit" in what:
            h, land = (what["hit"] - what["at"][0]) * FPS, what["land"]
            before = what.get("before", 0.45)                                # the last of the swing keeps more of its own speed than what leads up to it
            pts = [(0.0, 0.0), (land * before, h * (0.62 if h / FPS / land > 1.2 else before)), (land, h), (land + (long - land) * 0.4, h + (n - h) * 0.42), (long, float(n))]
            self.clock = PchipInterpolator(*zip(*pts))
        else:
            self.clock = lambda t: np.asarray(t) / long * n
        self.long = long
        self.behind = None
        if "WingL_1" in rig.at:
            from flight import Trailing
            self.behind = Trailing(self)
        self.toes, self.under = {}, {}
        for s in feet:
            i = rig.at[f"{s}_Hand"]
            own = np.nonzero((rig.I[:, 0] == i) & (rig.W[:, 0] > 0.8))[0]
            tips = [q for q, m_ in enumerate(rig.names) if m_.startswith(s + "_F") and m_.endswith("a") and m_ != s + "_Fore"]
            ball = rig.head[tips].mean(0) * (1, 1, 0) if tips else rig.head[i] * (1, 1, 0)
            pts = rig.P[own] if len(own) else np.array([ball])
            skin = lambda q: rig.P[(rig.I[:, 0] == q) & (rig.W[:, 0] > 0.6)] - rig.head[q]
            some = lambda q: np.concatenate([skin(q), rig.tail[q][None] - rig.head[q]])
            self.under[s] = {p: (some(p), some(q)) for p, q, _ in rig.fingers.get(s, ())}
            self.toes[s] = (ball, pts, float(pts[:, 2].min()), i)

    def frame(self, f):
        a = int(min(max(f, 0), self.n))
        b, k = min(a + 1, self.n), min(max(f, 0), self.n) - a
        return a, b, k

    def act(self, t, Act):
        rig, what = self.rig, self.what
        a, b, k = self.frame(float(self.clock(min(max(t, 0.0), self.long))))
        out = Act(rig)
        mix = lambda q: q[a] * (1 - k) + q[b] * k if q.ndim == 2 or q.ndim == 1 else blend(q[a], q[b], k)
        much, lean = what.get("much", {}), what.get("lean", 0.0)
        most = much.get("all", 1.0)
        G = {rig.names[0]: weigh(mix(self.D["Body"]), much.get("Body", most))}
        out.extra = G[rig.names[0]], mix(self.body) * most + (0, 0, -what.get("low", 0.0))
        for q in self.names[1:]:
            i = rig.at[ours(rig, q)]
            up = rig.parent[i]
            while rig.names[up] not in G and rig.parent[up] >= 0:
                up = rig.parent[up]
            top = G.get(rig.names[up], G[rig.names[0]])
            g = weigh(mix(self.D[q]), much.get(q, much.get(q[:3], most)))
            if lean and not q.startswith(("Arm", "L_", "R_")):
                g = rot("X", lean * (0.4 if q in ("Head", "Crown") else 1.0)) @ g
            if q.startswith("Arm") and what.get("wide") and not q.endswith("Clav"):
                g = g @ rot("Y", (-1 if q[3] == "L" else 1) * what["wide"])
            G[rig.names[i]] = g
            out.R[i] = top.T @ g
        near = rig.rules["carry"].get("fingerNear", 0)
        for s, f in self.feet.items():
            H, toe = mix(f[0]), mix(f[1])
            ball, pts, low, i = self.toes[s]
            place = ball + mix(f[2]) * (1, 1, 0)
            ankle = place + H @ (rig.head[i] - ball)
            bend = math.degrees(math.asin(np.clip(-(H.T @ toe)[2, 1], -1, 1)))    # how far its toes are bent against its foot, up
            curl = float(np.clip(-bend / near if near else 0, -1.6, 0.8))
            lies = (ankle + (pts - rig.head[i]) @ H.T)[:, 2].min()
            far = rig.rules["carry"].get("fingerFar", 0)
            for p, q, axis in rig.fingers.get(s, ()):                            # and what its toes reach down to
                A = rot(axis, -curl * near)
                B = A @ rot(axis, -curl * far)
                up, knuckle = ankle[2], rig.head[p] - rig.head[i]
                near_, tip = self.under[s][p]
                lies = min(lies, up + ((knuckle + near_ @ A.T) @ H.T)[:, 2].min(), up + ((knuckle + A @ (rig.head[q] - rig.head[p]) + tip @ B.T) @ H.T)[:, 2].min())
            ankle = ankle + (0, 0, min(low, 0.01) + float(mix(f[4])) - lies)
            out.own[s] = (1.0, ankle, H, curl)
            out.down[s] = bool(f[3][a] and f[3][b])
        self.reach(out)
        return self.behind.on(out, t) if self.behind else out

    def once(self, t, Act, idle):
        """Something done once, on the spot: out of how it stands about and back into it, on the feet it stands on."""
        from film import mixed
        w = lambda k: min(1.0, max(0.0, k)) ** 2 * (3 - 2 * min(1.0, max(0.0, k)))
        into, out_ = self.what.get("ease", (0.26, 0.55))
        rest, a = idle.act(0.0, Act), self.act(t, Act)
        k = w(t / into) * w((self.long - t) / out_)
        if self.what.get("bow"):                                               # it reaches further down as it strikes than the person did
            land = self.what["land"]
            by = self.what["bow"] * w((t - 0.55 * land) / (0.5 * land)) * w((self.long - t) / (self.long - land) / 0.8)
            back = [b for b in ("Belly", "Trunk1", "Spine1", "Spine2", "Chest", "Trunk2") if b in self.names]
            a.extra = rot("X", 0.4 * by) @ a.extra[0], a.extra[1] - np.array((0, 0.006 * by, 0.007 * by)) * self.size
            for b in back:
                a.turn(b, "X", 0.6 * by / len(back))
        if self.what.get("stretch"):                                           # {"L": 0.28}: that arm is so much longer just as it strikes
            land = self.what["land"]
            for s, more in self.what["stretch"].items():
                for b in ("Fore", "Hand"):
                    i = self.rig.at[f"Arm{s}_{b}"]
                    a.T[i] += (self.rig.head[i] - self.rig.head[self.rig.parent[i]]) * more * (w((t - 0.6 * land) / (0.4 * land)) * w((land + 0.45 - t) / 0.45) - 0.25 * w(t / (0.5 * land)) * w((0.9 * land - t) / (0.3 * land)))
        if self.what.get("stays", True):
            a.extra = a.extra[0], a.extra[1] - self.body[0] + rest.extra[1]
            a.own.update({s: rest.own[s] for s in self.feet})
            a.down = dict(rest.down)
        a = mixed(rest, a, k) if k < 1 else a
        a.down = a.down or dict(rest.down)
        self.reach(a)
        return a

    def reach(self, a):
        """Its hips sink as far as they must for its feet to be where they are: a leg never stretches."""
        rig = self.rig
        turn, shift = a.extra
        mid, need = rig.head[0], 0.0
        for s in self.feet:
            chain = [rig.at[q] for q in rig.limbs[s]]
            long = sum(np.linalg.norm(rig.head[p] - rig.head[q]) for p, q in zip(chain, chain[1:])) * 0.985
            d = mid + shift + turn @ (rig.head[chain[0]] - mid) - a.own[s][1]
            flat = math.hypot(d[0], d[1])
            most = math.sqrt(max(long * long - flat * flat, 0.05))
            need = max(need, d[2] - most)
        a.extra = turn, shift - (0, 0, need)


def weigh(M, k):
    if k == 1.0:
        return M
    return blend(np.eye(3), M, k) if k <= 1 else blend(np.eye(3), M, 1.0) @ blend(np.eye(3), M, k - 1)


def of(rig):
    """What this body has recorded, by the names of its clips."""
    if not hasattr(rig, "recorded"):
        import acts
        own = acts.CLIPS.get(rig.who, {})
        like = lambda k: dict(zip(("long", "land"), own[k][1:])) if k in own and len(own[k]) > 2 else {"long": own[k][1]} if k in own and k != "Idle" else {}      # as long as its own act, and it strikes when that does
        rig.recorded = {k: Moves(rig, {"again": k == "Idle", **like(k), **v}, k) for k, v in rig.rules.get("moves", {}).items()}
    return rig.recorded
