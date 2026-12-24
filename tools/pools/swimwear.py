"""Swimwear made on any body by a rule (docs/design/pools.md "Swimwear"): a one-piece suit for women, trunks for men.

Like the harpies' scraps (tools/harpy/scraps.py) it is built by the garment pipeline (tools/makehuman/mh_garments.py) on each of
its slider bodies: the skin's own surface, cut along smooth lines, drawn a few millimetres off the skin and pulled taut. Where the
lines run is measured once, on the plain bodies (`measure`), and kept for every point of the skin's picture in swimwear_cut.json
with its place on that plain body, so that every body gives the same points in the same order. The suits have a sheet of their
own: the front on its left half, the back on its right, each unrolled round the body.

    build(points, tris, joints, arms, uv, cut)   the garment as {"p", "f", "uv", "hang"}   (swimsuit.py and swimtrunks.py call it)
    python3 tools/pools/swimwear.py measure      writes swimwear_cut.json   (needs tools/mocap/pair/setup.sh's bodies, PAIR_WORK)
    python3 tools/pools/swimwear.py paint <out>  the colour and normal sheets

Metres, z up, the body faces -y, its left is +x.
"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
CUT = os.path.join(HERE, "swimwear_cut.json")
SUITS = ("Swimsuit", "SwimTrunks")
KEY = 20000


def keys(uv):
    return [tuple(q) for q in np.round(np.asarray(uv, float) * KEY).astype(int).tolist()]


def smin(a, b, k):
    """The smaller of the two, the corner between them rounded over about k metres."""
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def lines(P, J, suit):
    """How far inside the suit each skin point lies (metres, below 0 outside), on a plain body."""
    x, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]
    hip, knee, arm = J["thigh_l"], J["calf_l"], J["upperarm_l"]
    mid = P[(x < .01) & (z > hip[2] - .16) & (z < hip[2] + .02)]
    crotch = mid[:, 2].min()
    if suit == "SwimTrunks":
        waist = hip[2] + .085 + .012 * np.clip((y - hip[1]) / .1, -1, 1)          # a little higher behind
        hem = hip[2] + (knee[2] - hip[2]) * .52
        return np.minimum(waist - z, z - hem)
    xs, sh = abs(arm[0]), arm[2]
    front = np.clip((arm[1] + .005 - y) / .05 + .5, 0, 1)                      # 1 before the shoulder's top, 0 behind it
    # The neck: a round scoop in front, a deeper one behind; the straps are what is left between it and the armholes.
    deep = .300 - .150 * front * front * (3 - 2 * front)
    e = np.hypot(x / (xs * .47), np.minimum(z - (sh + .055), 0) / (deep + .055))
    neck = (e - 1) * xs * .47
    armhole = (xs * .80 + np.clip((sh - .055 - z) / .07, 0, 1) ** 2 * .09) - x
    # The legs: cut up over the hip, less behind.
    out = np.clip(x - .034, 0, 1)
    rise = np.where(y < hip[1] + .01, 1.05, .62)
    leg = (z - (crotch - .010 + out * rise)) * .72
    return smin(smin(neck, armhole, .02), np.where(z < hip[2] + .16, leg, 9.0), .015)


def unrolled(X, back, box):
    """Where a point of the plain body lies on the sheet. Each half shows its side of the body straight on; the flanks are
    folded out sideways and the underside downwards, so nothing lies on top of anything else, legs included."""
    side, dy = np.abs(X[:, 0]), X[:, 1] - box["mid"]
    turned = np.clip(1 + np.where(back, -dy, dy) / .10, 0, 1.4)          # past 1: a flank's triangle reaching over the fold
    w = np.clip((side - .06) / .08, 0, 1)
    u = np.sign(X[:, 0]) * (side + .09 * turned * w * w * (3 - 2 * w)) * np.where(back, -1, 1)
    under = np.clip((box["low"] + .06 - X[:, 2]) / .05, 0, 1) * np.clip(1 - side / .10, 0, 1) if box["high"] - box["low"] > .5 else 0
    v = (X[:, 2] - under * .06 * turned - box["low"] + .06) / (box["high"] - box["low"] + .06)
    return np.stack([.25 + .5 * back + np.clip(u * .62, -.24, .24), np.clip(v, 0, 1) * .97 + .015], 1)


def build(P, T, J, arms=None, uv=None, cut="Swimsuit"):
    P, T = np.asarray(P, float), np.asarray(T)
    with open(CUT, encoding="utf-8") as f:
        spec = json.load(f)[cut]
    known = {(q[0], q[1]): (q[2] / 1e4, q[3] / 1e3, q[4] / 1e3, q[5] / 1e3) for q in spec["points"]}
    got = np.array([known.get(q, (-1.0, 0.0, 0.0, 0.0)) for q in keys(uv)])
    d, X = got[:, 0], got[:, 1:]
    # The skin's triangles cut along d = 0, new points at fixed shares of the edges.
    points, where, faces = [], {}, []

    # The front's and the back's points are kept apart: they meet at the side seams.
    def own(i, back):
        if (i, i, back) not in where:
            where[(i, i, back)] = len(points)
            points.append((i, i, 0.0, back))
        return where[(i, i, back)]

    def between(i, j, back):
        k = (min(i, j), max(i, j), back)
        if k not in where:
            where[k] = len(points)
            points.append((k[0], k[1], d[k[0]] / (d[k[0]] - d[k[1]]), back))
        return where[k]

    for tri in T[(d[T] > 0).any(1) & (d[T] > -.5).all(1)]:
        poly = []
        back = bool(X[tri, 1].mean() > spec["mid"])
        for a, b in zip(tri, np.roll(tri, -1)):
            if d[a] > 0:
                poly.append(own(a, back))
            if (d[a] > 0) != (d[b] > 0):
                poly.append(between(a, b, back))
        faces += [(poly[0], poly[k], poly[k + 1]) for k in range(1, len(poly) - 1)]
    A = np.array([q[0] for q in points])
    B = np.array([q[1] for q in points])
    t = np.array([q[2] for q in points])[:, None]
    F = np.array(faces)
    skin = P[A] * (1 - t) + P[B] * t
    deep = np.maximum(d[A], 0) * (1 - t[:, 0]) + np.maximum(d[B], 0) * t[:, 0]
    deep[A != B] = 0.0
    # Points that lie on one place (the skin's picture has seams) move as one.
    _, one = np.unique(np.round(skin, 5), axis=0, return_inverse=True)
    one = one.ravel()
    m = one.max() + 1
    share = np.bincount(one, minlength=m)[:, None]
    pull = lambda v: np.stack([np.bincount(one, v[:, k], m) for k in range(3)], 1) / share
    n = np.cross(skin[F[:, 1]] - skin[F[:, 0]], skin[F[:, 2]] - skin[F[:, 0]])
    N = np.zeros((m, 3))
    for k in range(3):
        np.add.at(N, one[F[:, k]], n)
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    S, D = pull(skin), np.bincount(one, deep, m) / share[:, 0]
    pairs = np.unique(np.sort(np.concatenate([one[F[:, [0, 1]]], one[F[:, [1, 2]]], one[F[:, [2, 0]]]]), axis=1), axis=0)
    count = np.maximum(np.bincount(pairs.ravel(), minlength=m), 1)[:, None]
    out = N.copy()
    if cut == "SwimTrunks":
        hem = np.clip((J["thigh_l"][2] - S[:, 2]) / .16, 0, 1)
        gap = .0035 + .0125 * hem ** 1.3
        axis = np.stack([np.sign(S[:, 0]) * abs(J["thigh_l"][0]) * 1.02, np.full(m, J["thigh_l"][1]), S[:, 2]], 1)
        away = S - axis
        away[:, 2] = 0
        away /= np.maximum(np.linalg.norm(away, axis=1, keepdims=True), 1e-6)
        inner = np.clip(-away[:, 0] * np.sign(S[:, 0]), 0, 1)                   # between the legs there is no room to hang loose
        gap = gap * (1 - .72 * inner * hem)
        N = N * (1 - hem[:, None]) + away * hem[:, None]
        N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
        rounds, least = 14, .0028
    else:
        gap = np.full(m, .0022)
        rounds, least = 16, .0016
    Q = S + N * gap[:, None]
    rim = D < 1e-6
    def spread(v, widest=False):
        """The mean of a point's neighbours, or the largest."""
        if widest:
            r = v.copy()
            np.maximum.at(r, pairs[:, 0], v[pairs[:, 1]])
            np.maximum.at(r, pairs[:, 1], v[pairs[:, 0]])
            return r
        r = np.zeros_like(v)
        np.add.at(r, pairs[:, 0], v[pairs[:, 1]])
        np.add.at(r, pairs[:, 1], v[pairs[:, 0]])
        return r / count.reshape([-1] + [1] * (v.ndim - 1))

    # Cloth pulled taut: smoothed far beyond what the skin does, then moved out by broad, soft swells wherever the skin would come
    # through, so nothing small under it shows.
    free = np.clip(D / .012, 0, 1)
    for _ in range(rounds):
        Q = Q + (spread(Q) - Q) * (.6 * free)[:, None]
    for _ in range(4):
        push = np.maximum(least * np.clip(D / .004, .2, 1) - ((Q - S) * out).sum(1), 0)
        for _ in range(2):
            push = spread(push, True)
        for _ in range(3):
            push = np.maximum(spread(push), push * .5)
        Q = Q + out * push[:, None]
    # A turned edge: the cloth's own thickness, folded back onto the skin.
    Q[rim] = S[rim] + N[rim] * (.0030 if cut == "Swimsuit" else gap[rim][:, None] + .0006)
    p = Q[one]
    edges = {}
    for a, b, c in F:
        for i, j in ((a, b), (b, c), (c, a)):
            edges[(one[i], one[j])] = (i, j)
    border = [e for k, e in sorted(edges.items()) if (k[1], k[0]) not in edges]
    ids = sorted({i for e in border for i in e})
    to = {i: len(p) + k for k, i in enumerate(ids)}
    inside = skin[ids] + N[one[ids]] * (.0004 if cut == "Swimsuit" else (gap[one[ids]] - .0022)[:, None])
    F = [tuple(q) for q in F.tolist()] + [(j, i, to[i], to[j]) for i, j in border]
    p = np.concatenate([p, inside])
    at = unrolled(X[A] * (1 - t) + X[B] * t, np.array([q[3] for q in points]), spec)
    return {"p": p, "f": F, "uv": np.concatenate([at, at[ids]]), "hang": np.zeros(len(p))}


# ---- measured and painted once, in the cloud ---------------------------------------------------------------------------------
def plain(suit):
    """The plain body the lines are measured on: skin points, triangles, joints, the arms' points, places on the picture."""
    sys.path.insert(0, os.path.join(HERE, "..", "mocap", "pair"))
    import body as mh
    man = suit == "SwimTrunks"
    b = mh.body(1.0 if man else .94, gender=1. if man else 0., muscle=.55, weight=.5, height=.5, prop=.65, cup=.5)
    s = b["parts"][0]
    f = s["f"]
    T = np.concatenate([f[:, [0, 1, 2]], f[:, [0, 2, 3]]])
    U = np.concatenate([s["uv"][:, [0, 1, 2]], s["uv"][:, [0, 2, 3]]])
    at = np.zeros((len(s["v"]), 2))
    at[T.ravel()[::-1]] = s["tc"][U.ravel()[::-1]]
    J = {n: b["head"][i] for i, n in enumerate(mh.BONES)}
    arm = [i for i, n in enumerate(mh.BONES) if n.startswith(("upperarm", "lowerarm", "hand", "thumb", "index", "middle", "ring", "pinky"))]
    return s["v"], T, J, s["W"][:, arm].sum(1) > .5, at, (U, s["tc"])


def measure():
    out = {"comment": "For each point of the skin's picture: u, v (x 20000), how far inside the suit it lies (tenths of a millimetre), x, y, z on the plain body (mm); written by tools/pools/swimwear.py measure."}
    for suit in SUITS:
        P, T, J, arms, uv, _ = plain(suit)
        used = np.unique(T)
        d = lines(P, J, suit)
        d[arms] = np.minimum(d[arms], -.004)
        near = used[d[used] > -.09]
        rows = {k: [int(round(v * 1e4)) or 1] + np.round(q * 1000).astype(int).tolist() for k, v, q in zip(keys(uv[near]), d[near].tolist(), P[near])}
        on = P[used[d[used] > -.03]]
        out[suit] = {"mid": round(float(J["thigh_l"][1] if suit == "SwimTrunks" else J["spine_02"][1] - .01), 4), "low": round(float(on[:, 2].min()), 4),
                     "high": round(float(on[:, 2].max()), 4), "points": [[*k, *v] for k, v in sorted(rows.items())]}
        print(suit, len(rows), "points")
    with open(CUT, "w", encoding="utf-8") as f:
        json.dump(out, f, separators=(",", ":"))
        f.write("\n")


def paint(folder, size=2048):
    """The sheets: knitted cloth, an edging, seams with their stitches and, on the trunks, a waistband with its cord."""
    import cv2
    os.makedirs(folder, exist_ok=True)
    for suit in SUITS:
        P, T, J, arms, uv, _ = plain(suit)
        made = build(P, T, J, arms, uv, suit)
        T = np.array([q for q in made["f"] if len(q) == 3])
        P, tc = made["p"], made["uv"]
        d = lines(P, J, suit)
        d = np.where(np.isfinite(d), d, 0)
        pos = np.full((size, size, 4), -9, np.float32)
        for tri in T:
            q = tc[tri] * size
            q[:, 1] = size - q[:, 1]
            x0, y0 = np.floor(q.min(0)).astype(int) - 2
            x1, y1 = np.ceil(q.max(0)).astype(int) + 3
            gx, gy = np.meshgrid(np.arange(max(x0, 0), min(x1, size)) + .5, np.arange(max(y0, 0), min(y1, size)) + .5)
            e1, e2 = q[1] - q[0], q[2] - q[0]
            det = e1[0] * e2[1] - e1[1] * e2[0]
            if abs(det) < 1e-9 or not gx.size:
                continue
            b = ((gx - q[0, 0]) * e2[1] - (gy - q[0, 1]) * e2[0]) / det
            c = ((gy - q[0, 1]) * e1[0] - (gx - q[0, 0]) * e1[1]) / det
            on = (b > -.02) & (c > -.02) & (b + c < 1.02)
            v = P[tri][0] + b[..., None] * (P[tri][1] - P[tri][0]) + c[..., None] * (P[tri][2] - P[tri][0])
            val = np.dstack([v, d[tri[0]] + b * (d[tri[1]] - d[tri[0]]) + c * (d[tri[2]] - d[tri[0]])])
            pos[gy[on].astype(int), gx[on].astype(int)] = val[on]
        x, y, z, din = (pos[..., k] for k in range(4))
        has = x > -8
        rng = np.random.default_rng(3)

        def soft(scale):
            g = cv2.resize(rng.random((scale, scale)).astype(np.float32), (size, size), interpolation=cv2.INTER_CUBIC)
            return np.clip(g, 0, 1)
        # Knit: rows and stitches 1.1 mm apart, over the body's own heights and round it.
        round_ = np.arctan2(x - np.where(suit == "SwimTrunks", np.sign(x) * abs(J["thigh_l"][0]), 0), -(y - J["thigh_l"][1])) * .13
        knit = np.sin(z / .0011 * np.pi) * np.sin((round_ + .0003 * np.sin(z / .0022 * np.pi)) / .0011 * np.pi)
        height = .00012 * knit
        tone = .93 + .05 * soft(24) + .04 * soft(160) + .025 * knit
        col = np.dstack([tone, tone, tone])
        dark = np.zeros((size, size), np.float32)
        band = .034 if suit == "SwimTrunks" else .009
        waist = (J["thigh_l"][2] + .02 < z) if suit == "SwimTrunks" else np.ones_like(has)
        trim = has & (din < band) & waist
        hem = has & ~waist & (din < .022)
        height = height + np.where(trim, .0007, 0) + np.where(hem, .0005, 0)
        if suit == "SwimTrunks":
            rib = np.sin(round_ / .0032 * np.pi)
            height = np.where(trim, .0007 + .0005 * rib, height)
            seamat = np.abs(np.abs(np.arctan2(x, -(y - J["thigh_l"][1]))) - np.pi / 2) * .17
            outer = np.abs(x) > abs(J["thigh_l"][0]) + .03
            side = has & (seamat < .011) & ~trim & outer
            col = np.where(side[..., None], col * 1.0 + .0, col * [.46, .46, .48])
            col = np.where(trim[..., None], np.dstack([tone * .30] * 3), col)
            seam = has & (np.abs(seamat - .012) < .0009) & ~trim & outer
            tie = has & (np.abs(np.abs(x) - .006 - .35 * np.maximum(0, J["thigh_l"][2] + .07 - z) * .5) < .0024) & (y < J["thigh_l"][1]) & (z > J["thigh_l"][2] - .015)
            col = np.where(tie[..., None], np.dstack([.90 + .08 * np.sin((z + x) / .0012 * np.pi)] * 3), col)
            height = np.where(tie, height + .0014, height)
        else:
            col = np.where(trim[..., None], col * [.40, .42, .46], col)
            # A lighter panel down each side, cut in one curve from under the arm to the hip.
            turn = np.abs(np.abs(np.arctan2(x, -(y - J["spine_02"][1] - .01))) - 1.62)
            curve = .50 + .13 * np.cos((z - J["spine_03"][2]) / .20 * np.pi)
            panel = has & (turn < curve) & ~trim
            col = np.where(panel[..., None], col, col * [.55, .56, .60])
            seam = has & (np.abs(turn - curve) < .009) & ~trim
        for at in ((band - .0026,), (.018,)) if suit == "SwimTrunks" else ((band - .0022,),):
            line = has & (np.abs(din - at[0]) < .0006) & (np.sin((round_ + z) / .0017 * np.pi) > -.35)
            col = np.where(line[..., None], col * 1.35, col)
            height = np.where(line, height + .0002, height)
        dark = cv2.GaussianBlur(seam.astype(np.float32), (0, 0), 1.0)
        col = np.clip(col * (1 - .45 * dark)[..., None], 0, 1)
        height = height - .0006 * dark
        # Pulled folds: faint ridges that run from the hips and the arms.
        height = height + (.0011 if suit == "SwimTrunks" else .0004) * np.sin((z * .8 + np.abs(x) * 1.6) / .021 * np.pi + 3 * soft(9)) * soft(12) * ~trim
        # How many texels a metre has here, for the slope.
        mpp = max(1e-5, float(np.median(np.linalg.norm(np.diff(pos[..., :3], axis=1), axis=2)[has[:, 1:] & has[:, :-1]])))
        fill = np.where(has, height, 0).astype(np.float32)
        gx = cv2.Sobel(fill, cv2.CV_32F, 1, 0, ksize=3) / 8 / mpp
        gy = cv2.Sobel(fill, cv2.CV_32F, 0, 1, ksize=3) / 8 / mpp
        ok = cv2.erode(has.astype(np.uint8), np.ones((5, 5))) > 0
        N = np.dstack([-gx * ok, gy * ok, np.ones_like(gx)])
        N /= np.linalg.norm(N, axis=2, keepdims=True)
        u8 = lambda a: (np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)
        # The islands' colours run on past their edges, so no seam of the picture shows.
        base, known = np.where(has[..., None], col, 0).astype(np.float32), has.astype(np.float32)
        for _ in range(10):
            w = cv2.blur(known, (3, 3))
            grown = cv2.blur(base * known[..., None], (3, 3)) / np.maximum(w, 1e-6)[..., None]
            new = (known < .5) & (w > 1e-4)
            base[new], known[new] = grown[new], 1.0
        # Past that the nearest island's: a face from one leg's piece to the other's crosses the gap between them.
        _, near = cv2.distanceTransformWithLabels((known < .5).astype(np.uint8), cv2.DIST_L2, 5, labelType=cv2.DIST_LABEL_PIXEL)
        own = np.zeros((near.max() + 1, 3), np.float32)
        own[near[known > .5]] = base[known > .5]
        base = own[near]
        cv2.imwrite(os.path.join(folder, suit + "_BaseColor.jpg"), u8(base)[:, :, ::-1], [cv2.IMWRITE_JPEG_QUALITY, 93])
        cv2.imwrite(os.path.join(folder, suit + "_Normal.png"), u8(N * .5 + .5)[:, :, ::-1])
        print(suit, "painted,", round(mpp * 1000, 3), "mm a texel")


if __name__ == "__main__":
    measure() if sys.argv[1] == "measure" else paint(sys.argv[2])
