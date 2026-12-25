"""Sculpts a harpy's bird leg round any pawn's own leg (docs/design/harpies.md).

Input: the pawn's skin points and leg joints, in metres, standing in the rest pose on z = 0, facing -Y. Output: one dense
mesh per leg, toes to mid-shin, with per-vertex colour data, and one mesh for the talons. The scales are not a picture: the leg is a bundle of tendon "ropes",
one per toe, that run from the shin to the talon; each carries overlapping plates along its back and pebbles between.

    python3 legs.py body.npz out.npz [settings.json]
"""
import json
import sys

import numpy as np
from scipy.spatial import cKDTree
from skimage.measure import marching_cubes

DEFAULTS = {
    "scaleLine": 0.62,     # how far up the shin the scales reach (0 ankle, 1 knee)
    "scaleSize": 1.0,      # plate length
    "footSize": 1.06,       # toes and talons together, against the leg
    "toeLength": 1.0,
    "toeSpread": 1.0,
    "toeThick": 1.0,
    "talonLength": 1.0,
    "talonCurve": 1.0,
    "seed": 7,
    "voxel": 0.0011,
}

# Toe: angle from straight ahead (degrees, + is outward), length to the talon, thickness at the root, joints as shares of
# the length, and where its tendon lies round the shin (degrees from the front, + is outward).
TOES = [
    {"name": "middle", "angle": 3, "length": 0.215, "root": 0.0275, "tip": 0.0220, "joints": (0.36, 0.66, 0.93), "shin": 4},
    {"name": "inner", "angle": -33, "length": 0.182, "root": 0.0265, "tip": 0.0212, "joints": (0.45, 0.92), "shin": -52},
    {"name": "outer", "angle": 37, "length": 0.190, "root": 0.0260, "tip": 0.0205, "joints": (0.34, 0.64, 0.92), "shin": 58},
    {"name": "back", "angle": 192, "length": 0.118, "root": 0.0245, "tip": 0.0205, "joints": (0.55, 0.92), "shin": 196},
]
# Tendons that carry no toe: they fill the shin's sides and heel.
FILL = [(-104, 0.0118), (112, 0.0122), (152, 0.0125), (238, 0.0118)]


# How high a toe's middle line runs over its own thickness, by the share of its length: up over the first knuckle, down to
# the ground at the last, where the talon starts.
ARCH = ((0.16, 0.0300), (0.36, 0.0275), (0.52, 0.0150), (0.68, 0.0125), (0.82, 0.0040), (0.93, 0.0030), (1.0, 0.0060))


def toe_place(toe, s):
    """A toe laid out: which way it points, where its root is ahead of the foot's middle, its length and thicknesses."""
    thick = s["toeThick"] * s["footSize"]
    fan = toe["angle"] * s["toeSpread"] if abs(toe["angle"]) < 90 else toe["angle"]
    a = np.radians(fan)
    return dict(ahead=np.array([np.sin(a), -np.cos(a)]), h=0.016 if toe["name"] == "back" else 0.020,
                length=toe["length"] * s["toeLength"] * s["footSize"], root=toe["root"] * thick, tip=toe["tip"] * thick)


def pose_toes(p, ankle, settings, curl, spread=0.0, only=None):
    """The toes bent at their joints: curl degrees at each joint (down is +), spread degrees between them. p: points, metres.
    only: the name of the one toe that moves; the toes' moves by themselves add up to all of them at once."""
    s = {**DEFAULTS, **(settings or {})}
    foot = np.array([ankle[0], ankle[1] - 0.024])
    p = np.asarray(p, float)
    q = p[:, :2] - foot
    places = [toe_place(t, s) for t in TOES]
    # Whose toe a point is on; between two toes a little of both, or the skin there would tear.
    reach = np.array([q @ t["ahead"] for t in places]) / 0.004
    share = np.exp(reach - reach.max(0))
    share /= share.sum(0)
    out = p.copy()
    for k, (toe, t) in enumerate(zip(TOES, places)):
        if only and toe["name"] != only:
            continue
        m = share[k] > 1e-3
        side = np.array([-t["ahead"][1], t["ahead"][0]])
        rest = q[m] @ t["ahead"]
        x, y, z = rest.copy(), q[m] @ side, p[m, 2].copy()
        for j in reversed(toe["joints"]):
            at = t["h"] + t["length"] * j
            high = np.interp(j, *zip(*ARCH)) * s["footSize"] + t["root"] + (t["tip"] - t["root"]) * j
            a = np.radians(curl) * smoothstep(at - 0.013, at + 0.013, rest)
            dx, dz = x - at, z - high
            x, z = at + np.cos(a) * dx + np.sin(a) * dz, high - np.sin(a) * dx + np.cos(a) * dz
        turn = np.radians(np.sign(toe["angle"]) * spread if abs(toe["angle"]) < 90 and abs(toe["angle"]) > 9 else 0) * smoothstep(0.02, 0.09, rest)
        x, y = np.cos(turn) * x - np.sin(turn) * y, np.sin(turn) * x + np.cos(turn) * y
        # (side is to the left of ahead for a toe pointing at -y: + is the outer side)
        to = np.column_stack([foot + x[:, None] * t["ahead"] + y[:, None] * side, z])
        out[m] += share[k][m][:, None] * (to - p[m])
    # Only the foot: the calf bulges back over the hind toe.
    foot_only = 1 - smoothstep(ankle[2] + 0.035, ankle[2] + 0.070, p[:, 2])
    return p + (out - p) * foot_only[:, None]


RAISE, FORWARD = 0.115, 0.100      # metres: how far the raised ankle stands above the flat foot's, and how far the toes go ahead of it


def raise_ankle(p, ankle, settings=None, amount=1.0):
    """The foot of a bird of prey: the ankle off the ground, a slim shank leaning forward from the heel to the toes, and a hind
    toe that carries a bigger claw. The ankle stays where it is and the toes go down, so the pawn stands higher by RAISE."""
    s = {**DEFAULTS, **(settings or {})}
    p = np.asarray(p, float)
    hind = next(t for t in TOES if t["name"] == "back")
    ahead = toe_place(hind, s)["ahead"]
    foot = np.array([ankle[0], ankle[1] - 0.024])
    q = p.copy()
    # The hind toe and its claw, grown from the toe's root.
    along = (p[:, :2] - foot) @ ahead
    grown = smoothstep(0.045, 0.080, along) * (1 - smoothstep(ankle[2] + 0.025, ankle[2] + 0.045, p[:, 2]))
    root = np.array([*(foot + ahead * 0.030), 0.0])
    q += (root + (p - root) * 1.26 - p) * grown[:, None]
    # Down and ahead: the toes and the hind toe's root go the whole way, the shank above them less and less up to the heel.
    down = np.clip((ankle[2] + 0.086 - p[:, 2]) / 0.066, 0, 1) ** 1.1
    front = smoothstep(0.045, 0.070, -along) * (1 - smoothstep(ankle[2] + 0.040, ankle[2] + 0.065, p[:, 2]))
    down = np.maximum(down, front)
    middle = 4 * down * (1 - down)
    q[:, :2] += (np.asarray(ankle)[:2] - p[:, :2]) * (0.22 * middle)[:, None]
    # The heel's knob, behind the joint.
    behind = smoothstep(0.0, 0.03, p[:, 1] - ankle[1])
    q[:, 1] += 0.024 * behind * np.exp(-((p[:, 2] - ankle[2] - 0.076) / 0.020) ** 2)
    q[:, 1] -= FORWARD * down
    q[:, 2] -= RAISE * down
    return p + (q - p) * amount


def prop_heel(p, ankle, settings=None, amount=1.0):
    """The heel held up by the back claw, like a high heel: the front toes as raise_ankle has them, but the hind toe stays up on the
    shank, bends over and stands its claw straight down on the ground under the heel (sneed's drawing, 2026-12-23)."""
    s = {**DEFAULTS, **(settings or {})}
    p = np.asarray(p, float)
    hind = toe_place(next(t for t in TOES if t["name"] == "back"), s)
    ahead, base = hind["ahead"], 0.044
    foot = np.array([ankle[0], ankle[1] - 0.024])
    side = np.array([-ahead[1], ahead[0]])
    x, y = (p[:, :2] - foot) @ ahead, (p[:, :2] - foot) @ side
    z = p[:, 2] - ankle[2]
    # Down and ahead, as raise_ankle; at the back the shank holds on longer, so the toe there keeps its root high.
    down = np.clip((0.086 - z) / 0.066, 0, 1) ** 1.1
    down = np.maximum(down, smoothstep(0.045, 0.070, -x) * (1 - smoothstep(0.040, 0.065, z)))
    held = np.interp(z, (-0.052, -0.030, 0.000, 0.020, 0.090), (1.0, 0.76, 0.28, 0.10, 0.0))
    back = smoothstep(-0.015, 0.032, x)
    toe = smoothstep(base - 0.006, base + 0.010, x) * (1 - smoothstep(0.028, 0.040, z))
    down = down + (held - down) * back
    down = down + (PROP_ROOT - down) * toe
    q = p.copy()
    middle = 4 * down * (1 - down) * (1 - toe) * (1 - 0.6 * back)
    q[:, :2] += (np.asarray(ankle)[:2] - p[:, :2]) * (0.22 * middle)[:, None]
    q[:, 1] += 0.020 * smoothstep(0.0, 0.03, p[:, 1] - ankle[1]) * np.exp(-((z - 0.076) / 0.020) ** 2)
    # The hind toe along a bent line: out from the shank, over the knuckle and down; the claw's own hook ends it upright.
    t = np.linspace(0, 0.30, 301)
    turn = np.radians(PROP_BEND[0] * smoothstep(0.004, 0.062, t) - PROP_BEND[1] * smoothstep(0.075, 0.135, t))
    step = (t[1] - t[0]) * (PROP_LONG[0] + (PROP_LONG[1] - PROP_LONG[0]) * smoothstep(0.065, 0.085, t))
    line = np.stack([np.cumsum(np.cos(turn)) * step, -np.cumsum(np.sin(turn)) * step], 1)
    at = np.clip(x - base, 0, 0.30)
    # Stouter than the flat foot's: it carries her. Its knuckle sits in the shank.
    stout = 1.10 + 0.28 * smoothstep(0.070, 0.095, at)
    over = (p[:, 2] - PROP_MID) * stout
    wide = y * (stout - 1)
    bx = base - 0.012 + np.interp(at, t, line[:, 0]) + np.interp(at, t, np.sin(turn)) * over
    bz = PROP_MID + np.interp(at, t, line[:, 1]) + np.interp(at, t, np.cos(turn)) * over
    q[:, :2] += ((bx - x) * toe)[:, None] * ahead
    q[:, :2] += (wide * toe)[:, None] * side
    q[:, 2] += (bz - p[:, 2]) * toe
    q[:, 1] -= FORWARD * down
    q[:, 2] -= PROP_RAISE * down
    return p + (q - p) * amount


# Where on the shank the propping toe roots (share of the way down), its middle line's height at rest, its and its claw's length
# against the flat foot's, and its turn down and the claw's back out (degrees).
PROP_ROOT, PROP_MID, PROP_LONG, PROP_BEND = 0.06, 0.045, (0.46, 1.08), (86, 30)
PROP_RAISE = 0.168


def catmull(points, step=0.0012):
    """A smooth line through the points (columns past the third, such as the radius, are carried along)."""
    p = np.asarray(points, float)
    p = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]])
    out = []
    for a, b, c, d in zip(p, p[1:], p[2:], p[3:]):
        n = max(2, int(np.linalg.norm((c - b)[:3]) / step))
        t = np.linspace(0, 1, n, endpoint=False)[:, None]
        out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
    out.append(p[-2][None])
    return np.concatenate(out)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Noise:
    """Cheap smooth 3D value noise."""

    def __init__(self, seed):
        self.t = np.random.default_rng(seed).random(4096).astype("f4") * 2 - 1

    def __call__(self, p, size):
        q = np.asarray(p) / size
        i = np.floor(q).astype(int)
        f = q - i
        f = f * f * (3 - 2 * f)
        out = 0
        for c in range(8):
            o = np.array([c & 1, c >> 1 & 1, c >> 2 & 1])
            j = i + o
            h = (j[:, 0] * 73856093 ^ j[:, 1] * 19349663 ^ j[:, 2] * 83492791) & 4095
            out = out + self.t[h] * np.prod(np.where(o, f, 1 - f), axis=1)
        return out


class Shin:
    """The pawn's own shin as a radius by height and direction, so the leg fits whatever build the body has."""

    def __init__(self, skin, knee, ankle):
        self.knee, self.ankle = np.asarray(knee, float), np.asarray(ankle, float)
        d = self.knee - self.ankle
        self.slope = d[:2] / d[2]
        z = skin[:, 2]
        near = np.linalg.norm(skin[:, :2] - self.axis(z), axis=1) < 0.1
        s = skin[near & (z > self.ankle[2]) & (z < self.knee[2])]
        c = self.axis(s[:, 2])
        a = np.arctan2(s[:, 0] - c[:, 0], -(s[:, 1] - c[:, 1]))
        self.r = np.linalg.norm(s[:, :2] - c, axis=1)
        self.tree = cKDTree(np.c_[np.cos(a) * 0.05, np.sin(a) * 0.05, s[:, 2]])

    def axis(self, z):
        return self.ankle[:2] + (np.asarray(z) - self.ankle[2])[..., None] * self.slope

    def radius(self, angle, z):
        q = np.stack([np.cos(angle) * 0.05, np.sin(angle) * 0.05, np.broadcast_to(z, np.shape(angle))], -1)
        d, i = self.tree.query(q, k=5)
        w = 1 / (d + 1e-3) ** 2
        return (self.r[i] * w).sum(-1) / w.sum(-1)

    def at(self, angle, z, out):
        """A point `out` metres off the skin (negative: under it)."""
        r = self.radius(np.asarray(angle, float), np.asarray(z, float)) + out
        c = self.axis(z)
        return np.stack([c[..., 0] + np.sin(angle) * r, c[..., 1] - np.cos(angle) * r, np.broadcast_to(z, np.shape(r))], -1)


def ropes_for(shin, s, rng):
    """Every tendon as a line of (x, y, z, radius), its kind, and each toe's end (where the talon sits)."""
    top = shin.ankle[2] + s["scaleLine"] * (shin.knee[2] - shin.ankle[2])
    ank = shin.ankle[2]
    foot = np.array([shin.ankle[0], shin.ankle[1] - 0.024])
    ropes, ends = [], []

    def down_shin(angle, r, start, wob):
        pts = []
        for k, t in enumerate(np.linspace(0, 1, 7)):
            z = start + (ank + 0.050 - start) * t
            a = np.radians(angle + wob * np.sin(k * 1.7 + angle))
            rr = r * (0.16 + 0.84 * smoothstep(0, 0.45, t))
            pts.append([*shin.at(a, z, -rr * (1.0 - 1.10 * smoothstep(0.03, 0.55, t)) + 0.0009), rr])
        return pts

    for toe in TOES:
        place = toe_place(toe, s)
        root, tip, length, ahead, h = (place[k] for k in ("root", "tip", "length", "ahead", "h"))
        pts = down_shin(toe["shin"], 0.0162, top + rng.uniform(-0.035, 0.030), 5)
        # Over the instep, then out along the ground: high at the root, resting on its pads.
        pts.append([*(foot + ahead * h), ank + 0.014, root * 0.90])
        for f, up in ARCH:
            r = root + (tip - root) * f
            pts.append([*(foot + ahead * (h + length * f)), r + up * s["footSize"], r])
        line = catmull(pts)
        # Knuckles swell, the bone between them is slimmer.
        run = np.linalg.norm(line[:, :2] - foot, axis=1) / length
        flat = line[:, 2] < ank + 0.012
        swell = sum(np.exp(-((run - j) / 0.070) ** 2) for j in toe["joints"])
        line[:, 3] *= np.where(flat, 0.66 + 0.50 * np.clip(swell, 0, 1), 1.0)
        ropes.append((line, "toe", toe["name"]))
        ends.append((line[-1].copy(), ahead, tip, toe["name"]))
        # The pads under the knuckles.
        for j in toe["joints"]:
            c = foot + ahead * (h + length * j)
            r = (root + (tip - root) * j) * 0.74
            # Its knuckle, standing up off the toe's back.
            up = np.interp(j, *zip(*ARCH)) * s["footSize"] + root + (tip - root) * j
            ropes.append((np.array([[*(c - ahead * 0.005), up + r * 0.52, r * 0.80], [*(c + ahead * 0.005), up + r * 0.46, r * 0.78]]), "pad", toe["name"]))
            ropes.append((np.array([[*(c - ahead * 0.006), r * 0.86, r], [*c, r * 0.84, r * 1.05], [*(c + ahead * 0.006), r * 0.86, r]]), "pad", toe["name"]))
    for angle, r in FILL:
        pts = down_shin(angle, r, top + rng.uniform(-0.050, 0.025), 7)
        a = np.radians(angle)
        out = np.array([np.sin(a), -np.cos(a)])
        pts.append([*(foot + out * 0.022), ank + 0.004, r * 1.25])
        pts.append([*(foot + out * 0.016), ank - 0.030, r * 1.1])
        ropes.append((catmull(pts), "fill", ""))
    # The sole's own pad under the ankle.
    ropes.append((np.array([[*foot, 0.026, 0.026], [foot[0], foot[1] - 0.012, 0.026, 0.026]]), "pad", ""))
    # Roots that creep a little way up into the skin. Above them the skin's own material thins the scales out (the same
    # height, scaleLine), so nothing ends in a ring.
    for k in range(17):
        a0 = k * 360 / 17 + rng.uniform(-9, 9)
        start = top + rng.uniform(-0.030, 0.026)
        pts, r0 = [], rng.uniform(0.0040, 0.0068)
        for t in np.linspace(0, 1, 7):
            a = np.radians(a0 + rng.uniform(-7, 7) * (1 - t) ** 0.5)
            rr = r0 * (0.10 + 0.90 * t ** 0.8)
            z = start + (top - 0.075 - start) * t
            pts.append([*shin.at(a, z, -rr * (1.05 - 0.75 * t) + 0.0004), rr])
        ropes.append((catmull(pts), "root", ""))
    return ropes, ends, top


def build(skin, knee, ankle, settings=None):
    s = {**DEFAULTS, **(settings or {})}
    rng = np.random.default_rng(s["seed"])
    noise = Noise(s["seed"])
    shin = Shin(skin, knee, ankle)
    ropes, ends, top = ropes_for(shin, s, rng)
    v = s["voxel"]
    allp = np.concatenate([r[0] for r in ropes])
    lo = (allp[:, :3] - allp[:, 3:]).min(0) - 0.008
    hi = (allp[:, :3] + allp[:, 3:]).max(0) + 0.008
    n = np.ceil((hi - lo) / v).astype(int) + 1
    far = 0.02
    field = np.full(n, far, "f4")

    def splat(line):
        """Distance to one rope, only near it."""
        r = line[:, 3].max() + far
        a = np.maximum(((line[:, :3].min(0) - r - lo) / v).astype(int), 0)
        b = np.minimum(((line[:, :3].max(0) + r - lo) / v).astype(int) + 2, n)
        g = np.full(b - a, far, "f4")
        step = max(1, int(0.0022 / max(np.linalg.norm(np.diff(line[:, :3], axis=0), axis=1).mean(), 1e-6)))
        keep = np.unique(np.r_[np.arange(0, len(line), step), len(line) - 1])
        for q in line[keep]:
            w = q[3] + far * 0.6
            c = np.maximum(((q[:3] - w - lo) / v).astype(int), a)
            d = np.minimum(((q[:3] + w - lo) / v).astype(int) + 2, b)
            if (d <= c).any():
                continue
            ax = [((np.arange(c[k], d[k]) * v + lo[k]) - q[k]).astype("f4") ** 2 for k in range(3)]
            dist = np.sqrt(ax[0][:, None, None] + ax[1][None, :, None] + ax[2][None, None, :]) - q[3]
            t = g[tuple(slice(c[k] - a[k], d[k] - a[k]) for k in range(3))]
            np.minimum(t, dist, out=t)
        return tuple(slice(a[k], b[k]) for k in range(3)), g

    for line, kind, _ in ropes:
        box, g = splat(line)
        f = field[box]
        k = {"toe": 0.0050, "fill": 0.0045, "pad": 0.0065, "root": 0.0022}[kind]
        h = np.clip(0.5 + 0.5 * (f - g) / k, 0, 1)
        field[box] = f * (1 - h) + g * h - k * h * (1 - h)
    # The shin itself inside the bundle: 1.5 mm under the skin at the scale line, filling out below it.
    zs = np.arange(n[2]) * v + lo[2]
    xs, ys = np.arange(n[0]) * v + lo[0], np.arange(n[1]) * v + lo[1]
    ang = np.linspace(-np.pi, np.pi, 73)
    for iz, z in enumerate(zs):
        if z < ankle[2] - 0.02 or z > top - 0.004:
            continue
        rad = shin.radius(ang, np.full_like(ang, max(z, ankle[2] + 0.004)))
        c = shin.axis(z)
        dx, dy = xs[:, None] - c[0], ys[None, :] - c[1]
        # The line where it breaks the skin wanders, or it would be a ring.
        line = 0.018 * np.sin(3 * ang + s["seed"]) + 0.012 * np.sin(7 * ang + 2.1 * s["seed"]) - 0.012
        grow = -0.0015 + 0.0050 * smoothstep(top - 0.01, top - 0.09, z - line)
        d = np.hypot(dx, dy) - np.interp(np.arctan2(dx, -dy), ang, rad + grow)
        f = field[:, :, iz]
        k = 0.004
        h = np.clip(0.5 + 0.5 * (f - d) / k, 0, 1)
        field[:, :, iz] = f * (1 - h) + d * h - k * h * (1 - h)
    # Resting on the ground: soles flatten a little.
    field = np.maximum(field, (0.0012 - zs)[None, None, :].astype("f4"))
    p, tri, nor, _ = marching_cubes(field, 0.0, spacing=(v, v, v))
    p, tri = p + lo, tri[:, ::-1]
    nor = -nor if np.mean(np.einsum("ij,ij->i", nor, p - p.mean(0))) < 0 else nor
    nor /= np.linalg.norm(nor, axis=1, keepdims=True) + 1e-9
    del field

    # Which tendon each point lies on, how far along it, and round it.
    ids = [i for i, r in enumerate(ropes) if r[1] in ("toe", "fill", "root")]
    best, second = np.full(len(p), 9.0), np.full(len(p), 9.0)
    along, side, width, on = (np.zeros(len(p)) for _ in range(4))
    for i in ids:
        line = ropes[i][0]
        d, j = cKDTree(line[:, :3]).query(p, workers=-1)
        d = d - line[j, 3]
        run = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line[:, :3], axis=0), axis=1))]
        tang = np.gradient(line[:, :3], axis=0)
        tang /= np.linalg.norm(tang, axis=1, keepdims=True) + 1e-9
        c = np.c_[shin.axis(line[:, 2]), line[:, 2]]
        out = line[:, :3] - c
        out[line[:, 2] < ankle[2] + 0.02] = (0, 0, 1)
        out[:, 2] += 0.0
        out -= tang * np.einsum("ij,ij->i", out, tang)[:, None]
        out /= np.linalg.norm(out, axis=1, keepdims=True) + 1e-9
        for _ in range(3):
            out = np.stack([np.convolve(np.pad(out[:, k], 8, "edge"), np.ones(17) / 17, "valid") for k in range(3)], 1)
        out /= np.linalg.norm(out, axis=1, keepdims=True) + 1e-9
        q = p - line[j, :3]
        ph = np.arctan2(np.einsum("ij,ij->i", q, np.cross(tang[j], out[j])), np.einsum("ij,ij->i", q, out[j]))
        near = d < best
        second = np.where(near, best, np.minimum(second, d))
        for arr, val in ((along, run[j] + np.einsum("ij,ij->i", q, tang[j])), (side, ph), (width, line[j, 3]), (on, np.full(len(p), i))):
            arr[near] = val[near]
        best = np.where(near, d, best)
    on = on.astype(int)

    # Plates: overlapping rings along each tendon's back. Pebbles: everywhere else.
    pitch = np.clip(width * 0.50, 0.0040, 0.0105) * s["scaleSize"]
    lane = np.array([(np.sin((i + 1) * 91.7 + s["seed"]) * 9137.13) % 1 for i in range(len(ropes))])[on]
    wob = noise(p, 0.013) * 0.16 + (np.abs(side) ** 2) * 0.16
    # A changing pitch would tear the rings, so each tendon keeps its mean pitch.
    u = np.zeros(len(p))
    for i in ids:
        m = on == i
        if m.any():
            u[m] = along[m] / np.mean(pitch[m])
            pitch[m] = np.mean(pitch[m])
    u = u + lane + wob
    ring = np.floor(u)
    fr = u - ring
    r2 = np.abs(np.sin(ring * 12.9898 + on * 78.233)) * 43758.5453 % 1
    half = np.radians(78) * (0.86 + 0.24 * r2)
    # Every third or so plate is split in two, off the middle.
    split = np.where(r2 > 0.62, (r2 - 0.81) * 2.2, 9.0)
    edge_side = np.minimum(half - np.abs(side), np.abs(side - split)) * width
    edge_ring = np.minimum(fr, 1 - fr) * pitch
    plate = smoothstep(0.0, 0.0011, edge_side) * smoothstep(0.0, 0.0010, edge_ring)
    lean = 0.35 + 0.65 * fr ** 1.3                      # rises towards the toe, then drops over the next plate
    groove_gap = smoothstep(0.0, 0.0035, second - best)
    is_plate = (np.abs(side) < half) & (best < 0.006) & (ropes_kind(ropes, on) != 2)
    amount = np.clip(width / 0.016, 0.35, 1.25)
    h_plate = 0.0021 * plate * lean * amount * (0.35 + 0.65 * groove_gap)
    # Pebble centres, evenly strewn over the skin.
    size = 0.0040 * s["scaleSize"]
    pick = rng.permutation(len(p))[: int(len(p) * 0.25)]
    cell = np.floor(p[pick] / size).astype(int)
    _, first = np.unique(cell, axis=0, return_index=True)
    seeds = p[pick][first]
    d, k = cKDTree(seeds).query(p, k=2, workers=-1)
    gap = d[:, 1] - d[:, 0]
    dome = smoothstep(0.0, 0.0011, gap) * (0.55 + 0.45 * smoothstep(0.0, 0.003, gap))
    sole = smoothstep(-0.25, -0.75, nor[:, 2]) * (p[:, 2] < 0.05)
    h_peb = 0.0010 * dome * (1 + 0.5 * sole)
    skinny = smoothstep(top + 0.02, top - 0.06, p[:, 2])       # flat at the top, where it comes out of the skin
    height = np.where(is_plate, h_plate, h_peb) * (0.25 + 0.75 * skinny)
    fine = noise(p, 0.0021) * 0.00016 + noise(p, 0.006) * 0.0003
    q = p + nor * (height + fine)[:, None]
    q[:, 2] = np.maximum(q[:, 2], 0.0)
    cid = np.where(is_plate, ring * 31 + on * 977, k[:, 0] * 7 + 13).astype(np.int64)
    tone = (np.sin(cid * 12.9898) * 43758.5453) % 1
    relief = np.where(is_plate, plate * (0.5 + 0.5 * fr), dome * 0.8)
    leg = {"p": q, "tri": tri, "tone": tone, "relief": relief * (0.45 + 0.55 * groove_gap), "plate": is_plate.astype("f4"),
           "sole": sole, "top": smoothstep(top - 0.05, top + 0.03, p[:, 2])}
    return leg, talons(ends, s), top


def ropes_kind(ropes, on):
    kinds = np.array([{"toe": 0, "fill": 1, "root": 2, "pad": 3}[r[1]] for r in ropes])
    return kinds[on]


def talons(ends, s, rows=56, around=36):
    """Curved, side-flattened, keeled underneath, sunk in a cuff of toe skin."""
    P, T, A = [], [], []
    base = 0
    for end, ahead, tip, name in ends:
        length = (0.104 if name != "back" else 0.090) * s["talonLength"] * s["footSize"] * (1.12 if name == "middle" else 1.0)
        r0 = tip * 0.96
        bend = np.radians(104) * s["talonCurve"]
        # Leaves the toe rising slightly, comes down on its point; solved so the tip meets the ground.
        t = np.linspace(0, 1, rows)
        start = np.radians(26)
        best = None
        for start in np.radians(np.linspace(75, -10, 60)):
            a = start - bend * t ** 1.10
            step = length / (rows - 1)
            x, z = np.r_[0, np.cumsum(np.cos(a[:-1]) * step)], np.r_[0, np.cumsum(np.sin(a[:-1]) * step)]
            miss = abs(end[2] + z[-1] - 0.0015) + 9 * max(0, -(end[2] + z.min()) - 0.001)
            if best is None or miss < best[0]:
                best = (miss, a, x, z)
        _, a, x, z = best
        x = x - 0.010
        rad = r0 * (1 - t ** 1.55) ** 0.86 + 0.0004
        ph = np.linspace(0, 2 * np.pi, around, endpoint=False)
        sx = np.sin(ph) * 0.74 * (1 - 0.18 * np.maximum(0, -np.cos(ph)))
        sz = np.where(np.cos(ph) > 0, np.cos(ph) * 1.10, np.cos(ph) * 0.78)
        side = np.array([-ahead[1], ahead[0]])
        rows_p = []
        for i in range(rows):
            up = np.array([-np.sin(a[i]), np.cos(a[i])])
            wave = 1 + 0.012 * np.sin(t[i] * 60 + 3 * np.sin(ph)) * (1 - t[i])
            c = np.array([x[i], z[i]])
            for k in range(around):
                fz = c + up * sz[k] * rad[i] * wave[k]
                rows_p.append([*(end[:2] + ahead * fz[0] + side * sx[k] * rad[i] * wave[k]), end[2] + fz[1]])
        P.append(np.array(rows_p))
        i, k = np.meshgrid(np.arange(rows - 1), np.arange(around), indexing="ij")
        q = np.stack([i * around + k, i * around + (k + 1) % around, (i + 1) * around + (k + 1) % around, (i + 1) * around + k], -1).reshape(-1, 4)
        T.append(np.r_[q[:, :3], q[:, [0, 2, 3]]] + base)
        A.append(np.repeat(t, around))
        base += rows * around
    return {"p": np.concatenate(P), "tri": np.concatenate(T), "along": np.concatenate(A)}


if __name__ == "__main__":
    src = np.load(sys.argv[1])
    settings = json.load(open(sys.argv[3])) if len(sys.argv) > 3 else {}
    leg, claw, top = build(src["skin"], src["knee"], src["ankle"], settings)
    np.savez(sys.argv[2], top=top, **{"leg_" + k: a for k, a in leg.items()}, **{"claw_" + k: a for k, a in claw.items()})
    print("leg", len(leg["p"]), "points,", len(leg["tri"]), "triangles; scales from", round(float(top), 3), "m")
