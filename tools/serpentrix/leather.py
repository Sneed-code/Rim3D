"""Builds the Serpentrix's leather wings: a scaled arm, four long clawed fingers and the skin between them (docs/design/serpentrix.md).

They ride the same nineteen bones as the harpy's feathered ones (tools/harpy/wings.py), laid out by the numbers of FlightPose.cpp's
kLeather tables: guides 1, 3, 5 and 7 are fingers, 0, 2, 4 and 6 the skin before and between them. Metres; x outward, y back, z up.
"""
import numpy as np

SEATS = [(0, 0.25), (2, 0.0), (2, 0.0), (2, 0.0), (2, 0.0), (2, 0.0), (2, 0.5), (2, 1.0)]
LENGTH = np.array([0.62, 1.00, 0.86, 1.20, 1.02, 1.34, 1.05, 1.14])
JOINTS = np.array([(0, 0, 0), (0.22, 0.07, 0.10), (0.70, -0.04, 0.24), (1.02, 0.02, 0.20)], float)
TURN = np.array([-10, 2, 14, 27, 40, 54, 66, 78], float)
FINGERS = (1, 3, 5, 7)
GUIDES = 8
BONES = ["wing_01", "wing_02", "wing_03"] + [f"quill_{i}" for i in range(8)] + [f"quilltip_{i}" for i in range(8)]
PARENT = [-1, 0, 1] + [2 if s[0] == 2 else s[0] for s in SEATS] + [3 + i for i in range(8)]
SHEET = (-0.10, 2.26, -0.11, 1.07)       # what of the spread wing the painted sheet covers: x and y from, to (twice as wide as high)
DEFAULTS = {"length": 1.0, "scallop": 1.0, "arm": 1.0, "detail": 1.0}
UP = np.array([0, 0, 1.0])
GAP = 0.0015                              # the skin's half thickness


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def frame(ahead, up=UP):
    y = unit(ahead)
    z = unit(up - y * (up @ y))
    return np.stack([np.cross(y, z), y, z], 1)


def rest():
    """The bones of the spread wing: heads (19, 3) and turns (19, 3, 3)."""
    H, R = [], []
    for i in range(3):
        H.append(JOINTS[i])
        R.append(frame(JOINTS[i + 1] - JOINTS[i]))
    for g, (b, f) in enumerate(SEATS):
        H.append(JOINTS[b] + (JOINTS[b + 1] - JOINTS[b]) * f)
        a = np.radians(TURN[g])
        R.append(frame(np.array([np.sin(a), np.cos(a), 0])))
    for g in range(8):
        H.append(H[3 + g] + R[3 + g][:, 1] * LENGTH[g] * 0.5)
        R.append(R[3 + g])
    return np.array(H), np.array(R)


HEAD, FRAME = rest()


def finger(g, t, s):
    """The middle line of a finger, t from its root (0) to past its claw's root (1): bones are never quite straight."""
    L = LENGTH[g] * (1 + (s["length"] - 1))
    along, across = FRAME[3 + g][:, 1], FRAME[3 + g][:, 0]
    t = np.asarray(t, float)[..., None]
    arch = {1: 0.030, 3: 0.045, 5: 0.060, 7: 0.085}[g]                  # bent back towards the body, most toward the end
    return HEAD[3 + g] + along * L * t - across * arch * L * (t ** 2.1 * 1.25 - t * 0.35) + UP * 0.035 * L * np.sin(np.pi * t) * (0.6 + 0.4 * t)


def edge_root(q, s):
    """Where the skin springs from, on the arm or the hand, for a place q (0 to 7) along the hind edge."""
    q = np.asarray(q, float)
    out = np.zeros(q.shape + (3,))
    a = np.clip(q, 0, 1)
    # 0 to 1: from the upper arm out along the forearm to just before the wrist.
    w = np.clip(a * 0.90 + 0.06, 0, 1)
    n = 2 * w
    first = JOINTS[0] + (JOINTS[1] - JOINTS[0]) * np.clip(n / 0.7, 0, 1)[..., None]
    second = JOINTS[1] + (JOINTS[2] - JOINTS[1]) * np.clip((n - 0.7) / 1.3, 0, 1)[..., None]
    out = np.where((n < 0.7)[..., None], first, second)
    wrist = JOINTS[2]
    hand = JOINTS[2] + (JOINTS[3] - JOINTS[2]) * ss(5.0, 7.0, q)[..., None]
    return np.where((q > 1)[..., None], np.where((q > 5)[..., None], hand, wrist), out)


def hind_edge(q, s):
    """The skin's free edge: hung from claw to claw in hollows."""
    q = np.asarray(q, float)
    end = {g: finger(g, 0.955, s) for g in FINGERS}
    inner = HEAD[3] + FRAME[3][:, 1] * LENGTH[0] * s["length"]
    knots = [(0.0, inner), (1.0, end[1]), (3.0, end[3]), (5.0, end[5]), (7.0, end[7])]
    out = np.zeros(q.shape + (3,))
    for (qa, a), (qb, b) in zip(knots[:-1], knots[1:]):
        m = (q >= qa) & (q <= qb)
        t = ((q - qa) / (qb - qa))[..., None]
        p = a + (b - a) * t
        back = edge_root(q, s) - p
        deep = {0.0: 0.13, 1.0: 0.15, 3.0: 0.17, 5.0: 0.20}[qa] * s["scallop"]
        # Hollows are deepest a little outside the middle.
        out = np.where(m[..., None], p + back * deep * np.clip(4 * t * (1 - t), 0, 1) ** 0.8 * (1 + 0.25 * (t - 0.5)), out)
    return out


def finger_line(q, r, s):
    """Along a finger or between two: the straight way from root to edge, bowed with the fingers beside it."""
    a, b = edge_root(q, s), hind_edge(q, s)
    p = a + (b - a) * r[..., None]
    for (qa, qb) in ((1, 3), (3, 5), (5, 7)):
        m = (q >= qa) & (q <= qb)
        t = ((q - qa) / (qb - qa))[..., None]
        bow = 0
        for g, share in ((qa, 1 - t), (qb, t)):
            straight = finger(g, 0.0, s) + (finger(g, 0.955, s) - finger(g, 0.0, s)) * r[..., None]
            bow = bow + (finger(g, r * 0.955, s) - straight) * share
        p = np.where(m[..., None], p + bow, p)
    t = np.clip(q, 0, 1)[..., None]
    straight = finger(1, 0.0, s) + (finger(1, 0.955, s) - finger(1, 0.0, s)) * r[..., None]
    p = np.where((q < 1)[..., None], p + (finger(1, r * 0.955, s) - straight) * t, p)
    # A little belly between the bones even at rest, so that the skin never looks like a board.
    k = np.where(q < 1, q, np.mod(q - 1, 2) / 2)
    belly = 4 * k * (1 - k) * np.sin(np.pi * np.clip(r, 0, 1) ** 0.8) * np.where(q < 1, 0.045, 0.030)
    return p + UP * belly[..., None]


def skin_weights(q, r):
    """Up to eight bones a point. Across: the mid guide swells the skin in a curve. Along: root half to tip half; the arm holds its root."""
    n = len(q)
    W = np.zeros((n, 19))
    k = np.where(q < 1, 0.0, np.minimum(1 + 2 * np.floor((q - 1) / 2), 5)).astype(int)
    row = np.arange(n)
    share = np.zeros((n, 8))
    inner = q < 1
    t = np.clip(q, 0, 1)
    share[row[inner], 0] = (1 - ss(0, 1, t))[inner]
    share[row[inner], 1] = ss(0, 1, t)[inner]
    o = ~inner
    t = np.clip((q - k) / 2, 0, 1)
    mid = 4 * t * (1 - t)
    share[row[o], k[o]] += ((1 - mid) * (1 - t))[o]
    share[row[o], k[o] + 1] += mid[o]
    share[row[o], k[o] + 2] += ((1 - mid) * t)[o]
    h = ss(0.28, 0.72, r)[:, None]
    W[:, 3:11] = share * (1 - h)
    W[:, 11:19] = share * h
    # The root: on the arm's bones.
    arm = np.zeros((n, 19))
    a = np.clip(q, 0, 1) * 0.90 + 0.06
    e = ss(0.28, 0.42, a)
    wr = ss(0.90, 1.0, a) * 0.5 * (q <= 1) + (q > 1) * 0.5
    arm[:, 0], arm[:, 1], arm[:, 2] = (1 - e), e * (1 - wr), e * wr
    hand = ss(1.0, 6.0, q)
    arm[:, 1] *= 1 - hand
    arm[:, 2] = np.where(q > 1, 1 - arm[:, 1], arm[:, 2])
    hold = (np.where(q <= 1.0, 1 - ss(0.02, 0.38, r), (1 - ss(0.0, 0.10, r))))[:, None]
    W = W * (1 - hold) + arm * hold
    return W / W.sum(1, keepdims=True)


def grid(cols, rows, base=0):
    k = np.arange(cols * rows).reshape(rows, cols) + base
    return np.stack([k[:-1, :-1], k[:-1, 1:], k[1:, 1:], k[1:, :-1]], -1).reshape(-1, 4)


def membrane(s):
    d = s["detail"]
    per = max(3, int(round(14 * d)))
    rows = max(4, int(round(30 * d))) + 1
    q = np.unique(np.concatenate([np.linspace(0, 1, per + 1), np.linspace(1, 3, per + 1), np.linspace(3, 5, per + 1), np.linspace(5, 7, per + 1)]))
    r = np.linspace(0, 1, rows) ** 0.9
    R, Q = np.meshgrid(r, q, indexing="ij")
    Qf, Rf = Q.ravel(), R.ravel()
    p = finger_line(Qf, Rf, s)
    quads = grid(len(q), rows)
    # A rolled hem along the free edge.
    quads = quads[:, ::-1]
    return dict(p=p, quads=quads, w=skin_weights(Qf, Rf), q=Qf, r=Rf, part=np.zeros(len(p)), uv=sheet(p))


def sheet(p):
    x0, x1, y0, y1 = SHEET
    return np.stack([(p[:, 0] - x0) / (x1 - x0), (p[:, 1] - y0) / (y1 - y0)], 1)


def tube(line, rad, around, w, part, turnover=1.0, flat=1.0, along0=0.0):
    """Round a line. uv in metres (x round, y along) for the scale tile."""
    line = np.asarray(line, float)
    tang = unit(np.gradient(line, axis=0))
    side = unit(np.cross(tang, UP))
    up = np.cross(side, tang)
    a = np.linspace(0, 2 * np.pi, around + 1)
    rad = np.asarray(rad, float)
    P = line[:, None] + rad[:, None, None] * (np.cos(a)[None, :, None] * side[:, None] * flat + np.sin(a)[None, :, None] * up[:, None])
    run = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))] + along0
    turns = max(1, round(2 * np.pi * float(np.median(rad)) / 0.12))
    uv = np.stack([np.broadcast_to(a / (2 * np.pi) * turns, P.shape[:2]), np.broadcast_to(run[:, None] / 0.12, P.shape[:2])], -1)
    n = around + 1
    return dict(p=P.reshape(-1, 3), quads=grid(n, len(line)), w=np.repeat(w, n, 0), part=np.full(len(line) * n, part), uv=uv.reshape(-1, 2),
                q=np.zeros(len(line) * n), r=np.repeat(np.linspace(0, 1, len(line)), n))


def claw(at, ahead, down, L, r, w, rings, around):
    t = np.linspace(0, 1, rings)
    line = at + ahead * L * (t - 0.18 * t ** 2)[:, None] + down * L * 0.62 * (t ** 2)[:, None]
    m = tube(line, r * (1 - t) ** 0.72 * (1 + 0.10 * np.exp(-(t / 0.12) ** 2)) + 0.0004, around, np.repeat(w[None], rings, 0), 2, flat=0.72)
    return m


def arm_weights(f):
    """f: 0 to 3 along the arm's three parts."""
    w = np.zeros((len(f), 19))
    for i, v in enumerate(f):
        b = min(int(v), 2)
        t = v - b
        w[i, b] = 1
        if t < 0.22 and b > 0:
            w[i, b], w[i, b - 1] = 0.5 + t / 0.44, 0.5 - t / 0.44
        if t > 0.78 and b < 2:
            w[i, b], w[i, b + 1] = 1 - (t - 0.78) / 0.44, (t - 0.78) / 0.44
    return w


def wing(settings=None):
    """The whole wing: points, quads, weights (n, 19), part (0 skin, 1 scaled arm and fingers, 2 claw), uv."""
    s = {**DEFAULTS, **(settings or {})}
    d = s["detail"]
    parts = [membrane(s)]
    around = max(5, int(round(16 * d ** 0.5)))
    # The arm: shoulder muscle, a bulge before and after the elbow, sinews to the wrist.
    f = np.linspace(0, 3, max(9, int(round(44 * d))))
    line = np.stack([np.interp(f, range(4), JOINTS[:, i]) for i in range(3)], 1)
    for _ in range(2):      # joints are round
        line[1:-1] = (line[:-2] + 2 * line[1:-1] + line[2:]) / 4
    rad = np.interp(f, [0, .25, .6, .92, 1.0, 1.10, 1.35, 1.7, 1.92, 2.0, 2.12, 2.5, 2.92, 3.0],
                    [.036, .046, .048, .037, .038, .036, .041, .029, .026, .030, .025, .0185, .0185, .0195]) * s["arm"]
    parts.append(tube(line, rad, around, arm_weights(f), 1))
    small = max(4, int(round(10 * d ** 0.5)))
    for g in FINGERS:
        n = max(6, int(round(36 * d)))
        t = np.linspace(0, 0.985, n)
        # Two knuckles a finger; thin between, and thinner to the end.
        r = (0.0165 if g != 7 else 0.018) * (1 - 0.62 * t ** 0.8) * (1 + 0.38 * np.exp(-((t - 0.34) / 0.022) ** 2) + 0.34 * np.exp(-((t - 0.67) / 0.018) ** 2) + 0.25 * np.exp(-(t / 0.03) ** 2))
        line = finger(g, t, s)
        w = np.zeros((n, 19))
        h = ss(0.28, 0.72, t)
        w[:, 3 + g], w[:, 11 + g] = 1 - h, h
        if g == 7:
            k = 1 - ss(0, 0.05, t)
            w = w * (1 - 0.5 * k[:, None])
            w[:, 2] += 0.5 * k
        parts.append(tube(line, r * s["arm"] ** 0.5, small, w, 1, along0=g * 0.31))
        tip = np.zeros(19)
        tip[11 + g] = 1
        ahead = unit(line[-1] - line[-2])
        parts.append(claw(line[-1] - ahead * 0.004, ahead, unit(-FRAME[3 + g][:, 0] + UP * -0.5), 0.062, 0.0078, tip, max(4, int(9 * d ** 0.5)), max(4, small - 2)))
    # The thumb at the wrist: a short finger and a big hook, for climbing and holding on.
    ahead = unit(np.array([0.30, -0.90, 0.32]))
    on = np.zeros(19)
    on[2] = 1
    n = max(4, int(round(9 * d)))
    t = np.linspace(0, 1, n)
    line = JOINTS[2] + np.array([0.0, -0.012, 0.006]) + ahead * 0.105 * t[:, None] + UP * 0.012 * np.sin(np.pi * t)[:, None]
    parts.append(tube(line, 0.0185 * (1 - 0.35 * t) * (1 + 0.22 * np.exp(-((t - 0.55) / 0.12) ** 2)), small, np.repeat(on[None], n, 0), 1, along0=0.77))
    parts.append(claw(line[-1] - ahead * 0.004, ahead, unit(np.array([0.55, 0.15, -0.85])), 0.088, 0.0122, on, max(4, int(12 * d ** 0.5)), max(5, small)))
    out = {k: [] for k in ("p", "quads", "w", "part", "uv", "q", "r")}
    at = 0
    for m in parts:
        for k in out:
            out[k].append(m[k] + at if k == "quads" else m[k])
        at += len(m["p"])
    out = {k: np.concatenate(v) for k, v in out.items()}
    # No point keeps more than eight bones.
    w = out["w"]
    least = np.sort(w, 1)[:, -8][:, None]
    w = np.where(w >= np.maximum(least, 0.004), w, 0)
    out["w"] = w / w.sum(1, keepdims=True)
    return out


def posed(points, w, heads, turns):
    """Moves the mesh as the game does. turns: (19, 3, 3)."""
    m = np.einsum("nij,nkj->nik", turns, FRAME)
    out = np.zeros_like(points)
    for b in range(19):
        k = w[:, b] > 0
        out[k] += w[k, b:b + 1] * ((points[k] - HEAD[b]) @ m[b].T + heads[b])
    return out


if __name__ == "__main__":
    for d in (1.0, 0.5, 0.25, 0.1):
        m = wing({"detail": d})
        print("detail", d, len(m["p"]), "points", 2 * len(m["quads"]), "triangles a wing; most bones a point", int((m["w"] > 0).sum(1).max()))
