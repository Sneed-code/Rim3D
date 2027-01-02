"""One tiefling's head from its fitted shape: ears, skin raised round the horns, horns, skin sheets, eyes, lashes, brows.
    python3 person.py 0 4     -> /tmp/tf_<n>/ (sheets) and scene_<n>.npz (all but the hair)"""
import sys, os, json, numpy as np, cv2, pickle
from fit import *
from fit import _g
sys.path.insert(0, L.R + 'tools/races')
sys.path.insert(0, L.R + 'tools/makehuman')
import mh_eyes as ME, hide as HD, figure as FG, parts as PT, wrinkles as WR
from hide import step, noise, cells, blur
from scipy.interpolate import PchipInterpolator, CubicSpline
lin = lambda c: np.where(np.asarray(c) <= .04045, np.asarray(c) / 12.92, ((np.asarray(c, float) + .055) / 1.055) ** 2.4)
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)

X0 = lambda n: int(n % 8 * 2172 / 8)
# --- what the pictures say, enlarged crops ref<n>.png (three times the sheet; the side view starts at 813) ---
# horns: middle line (front column, front row, side column, side row) and width, root to tip
HORNS = {
    0: dict(line=[(628, 392, 1190, 340), (697, 320, 1275, 268), (742, 238, 1402, 190), (717, 175, 1468, 125), (704, 130, 1512, 83), (733, 104, 1550, 66), (771, 98, 1589, 64)], width=[112, 112, 92, 66, 45, 26, 3], rings=11, tone=(.36, .29, .285)),
    4: dict(line=[(395, 385, 1118, 340), (322, 297, 1212, 262), (245, 250, 1330, 228), (165, 300, 1440, 268), (113, 385, 1505, 350), (113, 480, 1508, 445), (143, 552, 1462, 524), (180, 585, 1412, 538), (206, 578, 1384, 502)], width=[108, 122, 122, 122, 112, 96, 74, 52, 14], rings=24, tone=(.37, .31, .30)),
}
def seen_(n, fr, sd, w, rings, tone):
    "places read off the whole sheet shown 2000 wide: front line, side line, widths"
    k, x0 = 2172 / 2000, X0(n); return dict(line=[((a * k - x0) * 3, b * k * 3, 813 + (c * k - x0) * 3, (d * k - 362) * 3) for (a, b), (c, d) in zip(fr, sd)], width=[v * k * 3 for v in w], rings=rings, tone=tone)
BROWN, BLACK, WINE, NIGHT = (.37, .31, .30), (.165, .16, .19), (.37, .22, .26), (.24, .26, .38)
HORNS.update({
    1: seen_(1, [(365, 105), (345, 75), (315, 72), (290, 95), (283, 130), (293, 160), (313, 165), (322, 148)], [(352, 430), (385, 408), (430, 407), (470, 430), (482, 465), (462, 497), (435, 500), (422, 478)], [38, 42, 42, 36, 30, 22, 14, 4], 30, BROWN),
    2: seen_(2, [(703, 105), (716, 88), (727, 68), (732, 48)], [(618, 432), (640, 415), (668, 397), (691, 380)], [30, 25, 14, 2], 7, WINE),
    3: seen_(3, [(845, 100), (838, 75), (832, 50), (830, 28), (820, 12)], [(873, 425), (888, 395), (905, 370), (930, 348), (958, 333)], [30, 27, 21, 13, 2], 20, BLACK),
    5: seen_(5, [(1462, 100), (1467, 90), (1473, 75), (1476, 60)], [(1362, 437), (1368, 425), (1375, 412), (1381, 398)], [26, 22, 13, 2], 5, WINE),
    6: seen_(6, [(1605, 100), (1600, 75), (1590, 50), (1582, 30), (1577, 12)], [(1603, 430), (1617, 400), (1640, 375), (1675, 352), (1715, 336)], [31, 28, 21, 13, 2], 17, NIGHT),
    7: seen_(7, [(1855, 110), (1830, 95), (1813, 78), (1818, 62), (1840, 57)], [(1855, 432), (1890, 415), (1930, 408), (1965, 395), (1976, 375)], [33, 29, 21, 12, 2], 15, BROWN)})
# ears, front crop (column, row) of tip, lobe, upper root, and SIDE's five
EARS = {0: dict(e_tip=(779, 521), e_lobe=(688, 682), e_root=(692, 560)), 4: dict(e_tip=(227, 485), e_lobe=(326, 665), e_root=(318, 545))}
EARS.update({n: {k: ((a * 1.086 - X0(n)) * 3, b * 1.086 * 3) for k, (a, b) in zip(('e_tip', 'e_lobe', 'e_root'), v)} for n, v in {
    1: [(490, 150), (478, 208), (470, 165)], 2: [(743, 147), (722, 202), (720, 165)], 3: [(813, 150), (838, 208), (840, 170)], 5: [(1491, 158), (1472, 208), (1470, 170)], 6: [(1728, 167), (1708, 212), (1706, 180)], 7: [(1982, 167), (1957, 213), (1955, 180)]}.items()})
LOOK = {
    1: dict(skin=(.32, .40, .62), lip=(.32, .32, .47), iris=(.60, .10, .05), beard=1., brow=(.004, .0036, .004), age=.45, freck=0., hair=(.018, .017, .02)),
    2: dict(skin=(.76, .52, .48), lip=(.70, .40, .38), iris=(.42, .44, .44), beard=.18, brow=(.035, .012, .006), age=.35, freck=1., hair=(.16, .07, .04)),
    3: dict(skin=(.45, .30, .47), lip=(.36, .21, .33), iris=(.64, .36, .06), beard=.10, brow=(.006, .005, .006), age=.50, freck=0., hair=(.45, .36, .45)),
    5: dict(skin=(.59, .225, .22), lip=(.46, .15, .16), iris=(.60, .44, .10), beard=0., brow=(.010, .005, .004), age=.28, freck=0., hair=(.45, .30, .28)),
    6: dict(skin=(.39, .47, .67), lip=(.27, .25, .36), iris=(.62, .07, .05), beard=0., brow=(.004, .0036, .004), age=.25, freck=0., hair=(.02, .02, .025)),
    7: dict(skin=(.75, .51, .50), lip=(.60, .31, .32), iris=(.44, .46, .47), beard=0., brow=(.018, .009, .006), age=.25, freck=.8, hair=(.09, .055, .04)),
    0: dict(skin=(.64, .345, .30), lip=(.60, .275, .25), iris=(.72, .35, .05), beard=.42, brow=(.005, .0038, .0034), age=.55, freck=0., hair=(.018, .015, .014)),
    4: dict(skin=(.66, .465, .525), lip=(.59, .29, .35), iris=(.40, .42, .46), beard=0., brow=(.008, .0052, .0045), age=.30, freck=0., hair=(.028, .019, .016)),
}

import fiend as FD
HORNS = {**{n: [h] for n, h in HORNS.items()}, **FD.HORNS}; LOOK.update(FD.LOOK); CAL = json.load(open(L.R + 'tools/races/tiefling/tones.json')) if os.path.exists(L.R + 'tools/races/tiefling/tones.json') else {}; [LOOK[int(n)].update({k: tuple(v) for k, v in d.items()}) for n, d in CAL.items()]; EARS.update({n: dict(zip(('e_tip', 'e_lobe', 'e_root'), v)) for n, v in FD.EARS.items()})


def f3(pc, n, a): return pc.x(X0(n) + a[0] / 3), pc.z(a[1] / 3)
def s3(pc, n, a): return pc.y(X0(n) + (a[2] - 813) / 3), pc.zs(362 + a[3] / 3)


def hornline(n, j=0):
    "in metres, on the body's left (+x)"
    pc = Pic(n); P = []
    for a in HORNS[n][j]['line']: x, z = f3(pc, n, a); y, zz = s3(pc, n, a); P.append([abs(x), y, .65 * z + .35 * zz])
    P[0] = [P[0][0] - .010, P[0][1] - .005, P[0][2]]; P[1] = [P[1][0] - .004, P[1][1] - .002, P[1][2]]
    return np.array(P), np.array(HORNS[n][j]['width']) / 3 * pc.s / 2


def ears(P, n):
    "MakeHuman's pointed ear, then turned and drawn to the picture's own"
    pt = L.MR.shapes(L.H, 'drow', 'm')['ears']; P = P + pt * .8
    core = P[:S][earpart(P)]; dd = cKDTree(core).query(P)[0]; w = np.clip(1 - dd / .012, 0, 1); w = w * w * (3 - 2 * w); w[S:] = 0
    pc = Pic(n); a, b = [], []
    for k in ('e_tip', 'e_lobe', 'e_root', 'e_low', 'e_up'):
        y, zs = pc.g(*SIDE[n]['at'][dict(e_low='e_back').get(k, k)]); q = P[IDS[k]].copy(); g = np.array([q[0], y, zs])
        if k in EARS[n]: x, z = f3(pc, n, EARS[n][k]); g[0] = abs(x); g[2] = .5 * g[2] + .5 * z
        else: g[0] = np.nan
        a.append(q); b.append(g)
    a, b = np.array(a), np.array(b); i = np.isnan(b[:, 0]); b[i, 0] = a[i, 0] + np.nanmean(b[~i, 0] - a[~i, 0])
    ca, cb = a.mean(0), b.mean(0); X, Y = a - ca, b - cb; U, sv, Vt = np.linalg.svd(Y.T @ X); R = U @ np.diag([1, 1, np.linalg.det(U @ Vt)]) @ Vt; k = np.clip((sv * [1, 1, np.linalg.det(U @ Vt)]).sum() / (X ** 2).sum(), .8, 1.35)
    M = k * R + np.linalg.solve(X.T @ X + 3e-5 * np.eye(3), X.T @ (Y - k * X @ R.T)).T; print('ear size %.2f' % k, 'left mm', np.round(np.linalg.norm(X @ M.T + cb - b, axis=1) * 1000, 1))
    left = P[:, 0] > 0; Q_ = P.copy(); m = left & (w > 0); Q_[m] += (((P[m] - ca) @ M.T + cb) - P[m]) * w[m, None]
    lb = np.clip((ca @ np.eye(3) * 0 + cb - Q_)[:, 2] / .018, 0, 1) * w * left; x0 = Q_[IDS['e_root'], 0]; Q_[:, 0] -= np.clip(Q_[:, 0] - x0, 0, None) * .38 * lb; Q_[:, 2] += .10 * (cb[2] - Q_[:, 2]) * lb      # slim lobes that lie nearer the head
    d = (Q_ - P); d = d + d[MIRA] * [-1, 1, 1] * (~left)[:, None]; return P + d


class Horn:
    def __init__(o, n, j=0):
        p, r = hornline(n, j); o.h = HORNS[n][j]; o.sides = (o.h['side'],) if 'side' in o.h else (1, -1); back = unit(unit(p[0] - p[1]) * .5 - unit(p[0] - [0, -.045, p[0][2] - .02])); p = np.r_[[p[0] + back * .034, p[0] + back * .016], p]; r = np.r_[r[0] * .96, r[0], r]; l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]; o.len = l[-1]; o.cs = CubicSpline(l / l[-1], p); o.r = PchipInterpolator(l / l[-1], r); o.n = n; o.pts, o.rs = p, r
    def seat(o, P):
        "past its root a horn stands clear of the head: its line is pushed out until its own thickness fits"
        q = P[:S]; n = Q.normals(q); tr = cKDTree(q); p = o.pts.copy(); sf = np.nonzero(abs(q[:, 0]) > .02)[0]; j = sf[np.argsort(np.linalg.norm((q[sf] - p[2]) * [1, .45, 1], axis=1))[:6]]; a, na = q[j].mean(0), unit(n[j].mean(0)); go = unit(unit(p[3] - a) + .6 * na); p[2] = a - na * .10 * o.rs[2]; p[1] = p[2] - (go * .3 + na * .7) * .016; p[0] = p[2] - (go * .3 + na * .7) * .034
        for _ in range(8):
            i = tr.query(p, k=4)[1]; nn = unit(n[i].mean(1)); d = ((p - q[i].mean(1)) * nn).sum(1); far = np.linalg.norm(p - q[i].mean(1), axis=1) < .05; w = np.r_[0, 0, .0, .80, np.ones(len(p) - 4)][:len(p)]; p = p + nn * (np.clip(w * o.rs * 1.02 - d, 0, None) * far * (w > 0) * .7)[:, None]
        print('horn moved out mm', np.round(np.linalg.norm(p - o.pts, axis=1) * 1000)[2:].astype(int)); l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]; o.len = l[-1]; o.cs = CubicSpline(l / l[-1], p); o.r = PchipInterpolator(l / l[-1], o.rs)
    def root(o, P):
        "where it leaves the skin: the first place of its line outside the head"
        q = P[:S]; n = Q.normals(q); t = np.linspace(0, .5, 300); x = o.cs(t); tr = cKDTree(q); d, i = tr.query(x); out = ((x - q[i]) * n[i]).sum(1); k = np.nonzero(out < 0)[0]; return t[k[-1]] if len(k) else 0.


def smin(a, b, k):
    h = np.clip(k - abs(a - b), 0, None) / k; return np.minimum(a, b) - h * h * k / 4


def raised(P, hn):
    "skin and horn run into each other in one round sweep: head and horn as one solid with a soft joint, and the skin lies on it"
    P = P.copy(); q = P[:S].copy(); n = L.H.smooth(Q.normals(q), 3); n = unit(n); hn.t0 = t0 = hn.root(P); r = float(hn.r(t0)); hn.k = 1.7 * r; hn.skin0 = (cKDTree(q), q, n); t = np.linspace(0, min(.5, t0 + .055 / hn.len + .06), 160); line, rl = hn.cs(t), hn.r(t); tr = cKDTree(line); h = np.zeros(S); mine = np.ones(S) if len(hn.sides) > 1 else step(-.004, .004, q[:, 0] * hn.sides[0]); f = np.where(q[:, :1] < 0, [-1, 1, 1], [1, 1, 1])
    for _ in range(14):
        d, i = tr.query((q + n * h[:, None]) * f); h = np.clip(h - .7 * smin(h, d - rl[i], hn.k), 0, .012)
    h = L.H.smooth(h[:, None], 1)[:, 0] * mine; P[:S] = q + n * h[:, None]; a_ = .012 / hn.len; hn.o, hn.ax, hn.rr = hn.cs(t0 + .4 * a_), unit(hn.cs(t0 + a_) - hn.cs(max(t0 - a_, 0))), r; print('root swells mm', round(h.max() * 1000, 1)); return P


def horn_mesh(hn, seed, side, rows=520, around=128):
    "ringed bark: swellings with a pale worn rim each, long fibres, pits; the root wears skin"
    h = hn.h; stump, twist = h.get('stump'), h.get('twist'); rng = np.random.default_rng(seed); t = np.linspace(.02, 1, rows); u = (t - hn.t0) / (1 - hn.t0)
    line = hn.cs(t); a = np.linspace(0, 2 * np.pi, around, endpoint=False); T = unit(np.gradient(line, axis=0)); s = np.zeros_like(line); s[0] = unit(np.cross(T[0], [0, 1, 0]))
    for i in range(1, rows): s[i] = unit(s[i - 1] - T[i] * (s[i - 1] @ T[i]))
    b = np.cross(T, s); N = h['rings']; edges = np.cumsum(rng.uniform(.6, 1.4, N) * np.linspace(1.25, .75, N)); edges = edges / edges[-1] * .93; edges = np.r_[-.6, -np.cumsum(rng.uniform(.6, 1.2, 5) * edges[0])[::-1], 0, edges]; N = len(edges) - 1
    A, U = np.meshgrid(a, u); tilt = .010 * np.sin(A + rng.uniform(0, 6)) + .006 * np.sin(2 * A + rng.uniform(0, 6)) + .004 * np.sin(5 * A + 9 * U); V = np.clip(U + tilt, -.59, 1)
    k = np.clip(np.searchsorted(edges, V.ravel(), 'right') - 1, 0, N).reshape(V.shape); lo = edges[k]; hi = np.r_[edges, 1.02][k + 1]; x = (V - lo) / (hi - lo)
    if twist: w_ = twist * U - side * A / (2 * np.pi) + 9 + .03 * np.sin(3 * A); k = np.clip(np.floor(w_).astype(int) - 5, 0, N); x = w_ - np.floor(w_)
    amp = np.r_[rng.uniform(.6, 1.3, N + 1)][k] * (1 - PT.step(.70, .97, U)); bulge = amp * (.055 * np.sin(np.pi * np.clip(x, 0, 1)) ** .7 - .045 * np.exp(-(np.minimum(x, 1 - x) / .06) ** 2) + .040 * np.exp(-((x - .90) / .055) ** 2)) * (1 if not twist else 2.6 * PT.step(-.05, .12, U))
    p0 = np.stack([np.cos(A) * .02 * np.linspace(1, .6, rows)[:, None], np.sin(A) * .02 * np.linspace(1, .6, rows)[:, None], U * hn.len], -1).reshape(-1, 3)
    n_ = lambda c, sd, o=1, m=(1, 1, 1): noise(p0 * np.array(m), c, sd + seed * 17 + side, o).reshape(A.shape)
    fib = n_(.0022, 3, 3, (1, 1, .10)); fib2 = n_(.0010, 5, 2, (1, 1, .16)); pit = n_(.0035, 7, 3); big = n_(.012, 9, 2); crk = np.exp(-(np.abs(n_(.006, 11, 2, (1, 1, .35))) / .06) ** 2)
    skin = 1 - PT.step(-.06, .05, U + .035 * big + .03 * fib)
    rough = (1 if not stump else .35) * (.020 * fib + .008 * fib2 + .014 * pit + .030 * big - .020 * crk * (U < .8)) * (1 - .92 * skin) * (1 - .55 * PT.step(.75, .95, U))
    r = hn.r(t)[:, None] * (1 + bulge * (1 - .25 * skin) + rough); r *= 1 + .10 * np.exp(-(np.angle(np.exp(1j * (A - np.pi / 2))) / .5) ** 2) * (1 - PT.step(.6, 1, U)); r[-1] *= .3
    if stump:      # broken off: the wall is a ragged rim, inside it the porous core
        cut = 1 - .05 + .05 * noise(np.stack([np.cos(A[0]), np.sin(A[0]), 0 * A[0]], -1) * 2.2, 1., 5, 3) + .05 * noise(np.stack([np.cos(A[0]), np.sin(A[0]), 0 * A[0]], -1) * 4, 1., 6, 2) * .3; K = int(rows * .80); vv = np.linspace(0, 1, rows - K)
        ui = np.where(np.arange(rows)[:, None] < K, np.linspace(.02, 1, K)[np.minimum(np.arange(rows), K - 1)][:, None] * cut[None], 0); inr = np.r_[np.ones(K), 1 - vv ** .8]
    p = line[:, None] + (np.cos(A) * r)[..., None] * s[:, None] + (np.sin(A) * r)[..., None] * b[:, None]
    if stump:
        for i in range(K): p[i] = hn.cs(ui[i]) + (p[int(i / K * (rows - 1))] - line[int(i / K * (rows - 1))])
        top = p[K - 1].copy(); cc = top.mean(0); spg = noise(np.random.default_rng(3).normal(0, 1, (1, 3)) + np.stack([np.cos(A) * inr[:, None], np.sin(A) * inr[:, None], 0 * A], -1).reshape(-1, 3) * float(hn.rr), .0034, 8, 3).reshape(A.shape)
        for i in range(K, rows): p[i] = cc + (top - cc) * inr[i] + T[-1] * (-.004 * np.sin(np.pi * min(inr[i], 1)) + .0017 * spg[i] * min(1, 6 * (1 - inr[i])))[:, None]
        U = np.where(np.arange(rows)[:, None] < K, U * .6, .5); t = np.where(np.arange(rows) < K, t * rows / K * .9, 1.); fib = np.where(np.arange(rows)[:, None] < K, fib, 0); skin = np.where(np.arange(rows)[:, None] < K, skin, 0)
    tr, q0, n0 = hn.skin0; f = np.array([side, 1, 1]); out = np.cos(A)[..., None] * s[:, None] + np.sin(A)[..., None] * b[:, None]; dh = lambda x: (lambda i: ((x - q0[i]) * n0[i]).sum(-1).mean(-1))(tr.query(x * f, k=4)[1]) if 0 else (lambda i: (((x * f)[..., None, :] - q0[i]) * n0[i]).sum(-1).mean(-1))(tr.query(x * f, k=4)[1])
    near = np.nonzero(t < hn.t0 + max(.022 / hn.len, .10) + .04)[0]; pn = p[near]; e_ = np.zeros(pn.shape[:2])
    for _ in range(10): e_ = np.clip(e_ - .7 * smin(np.maximum(dh(pn + out[near] * e_[..., None]), 0), e_, hn.k), 0, .012)
    if stump: e_ *= step(.5, .2, near / K)[:, None]
    e_ *= (dh(pn) > -.001); p[near] = pn + out[near] * (e_ - .0002)[..., None]; hd = np.full(A.shape, .1); hd[near] = dh(p[near])
    base = lin(h['tone']); cav = np.clip(bulge / .05, -1, 1); rim = np.exp(-((x - .90) / .06) ** 2) * amp
    c = base * (1 + .30 * cav + .30 * fib + .18 * pit + .22 * big)[..., None]; c = c + (lin((.70, .62, .60)) - c) * np.clip(.72 * rim * (.6 + .6 * n_(.004, 21, 2)) + .16 * np.clip(fib2, 0, 1), 0, .8)[..., None]
    c = c + (lin((.13, .095, .10)) - c) * np.clip(.40 * np.exp(-(np.minimum(x, 1 - x) / .05) ** 2) * amp + .45 * crk * (U < .8) + .40 * PT.step(.72, 1., U), 0, .85)[..., None]
    if stump: co = np.arange(rows) >= K - 2; bone = lin((.80, .72, .58)) * np.clip(1.0 + 1.1 * spg, .16, 1.25)[..., None]; c[co] = bone[co]
    sk = lin(np.array(LOOK[hn.n]['skin']) * [.62, .55, .60]); c = c + (sk - c) * (.50 * skin * (1 - .5 * np.clip(crk + .5 * np.clip(-fib, 0, 1), 0, 1)))[..., None]
    F = [(i * around + j, i * around + (j + 1) % around, (i + 1) * around + (j + 1) % around, (i + 1) * around + j) for i in range(rows - 1) for j in range(around)]
    p = p.reshape(-1, 3) * [side, 1, 1]; F = F if side < 0 else [f[::-1] for f in F]; F = [f[::-1] for f in F]
    return dict(mat='horn', p=p, faces=F, col=np.clip(c, .002, 1).reshape(-1, 3), rough=.46, coat=.10, grain=1500, up=hd.reshape(-1), out=(out * f).reshape(-1, 3))


blurred = lambda c, i: c[i].mean(1)
def grown(horns, P, skin, hn, s, d):
    "skin creeps up the root in fingers, dark where it ends"
    im = cv2.imread(d + '/colour.png'); im = lin(np.clip(s.bare, 0, 1)) if hasattr(s, 'bare') else lin(im[s.have][:, ::-1] / 255.) if im is not None else None; pick = np.nonzero(cKDTree(np.concatenate([hn.cs(np.linspace(0, min(.3, hn.t0 + .05 / hn.len), 60)) * [a, 1, 1] for a in (1, -1)])).query(s.p, distance_upper_bound=.07)[0] < .07)[0][::3]; ts = cKDTree(s.p[pick]) if im is not None else None
    npk = np.nonzero(cKDTree(np.concatenate([hn.cs(np.linspace(0, min(.3, hn.t0 + .05 / hn.len), 60)) * [a, 1, 1] for a in (1, -1)])).query(s.p, distance_upper_bound=.07)[0] < .07)[0][::2]; tn = cKDTree(s.p[npk]); nt = Tex(s, P).n[npk]; pt = s.p[npk]
    for h in horns:
        near = np.nonzero(h['up'] < .03)[0]; g = (lambda i: ((h['p'][near][:, None] - pt[i]) * nt[i]).sum(2).mean(1))(tn.query(h['p'][near], k=5)[1]); jag = .0008 * noise(h['p'][near], .0070, 74, 2); m = step(.0125, .0035, h['up'][near] + jag)
        mv = np.zeros((len(h['p']) // 128, 128), 'f4'); mv.reshape(-1)[near] = np.clip(g + .0014, -.002, .008) * m; mv = cv2.GaussianBlur(np.concatenate([mv, mv, mv], 1), (0, 0), 6)[:, 128:256]; h['p'] = h['p'] - h['out'] * mv.reshape(-1, 1)      # it dives under the skin at a grazing angle, along a ragged line
        p = h['p']; w = h['up'] + .0022 * noise(p * [1, 1, 1], .0070, 71, 2) + .0008 * noise(p, .0016, 72, 2); a = 1 - step(.006, .021, w); e = np.exp(-((w - .017) / .005) ** 2); sk = lin(np.array(skin) * [.66, .56, .62])
        if ts: sk = blurred(im[pick], ts.query(p, k=12)[1]); sk = np.where((sk.mean(1) < .72 * lin(np.array(skin)).mean() * .6)[:, None], lin(np.array(skin)) * .55, sk) * (1 - .30 * step(.004, .016, w))[:, None]
        else: sk = np.tile(sk, (len(p), 1))
        h['col'] = np.clip(h['col'] + (sk * (1 + .20 * noise(p, .003, 73, 2))[:, None] - h['col']) * (.92 * a)[:, None], .002, 1) * (1 - .22 * e)[:, None]


# ---------------------------------------------------------------- skin
RING = {}
class Tex:
    def __init__(o, s, P):
        q = P[:S]; n = Q.normals(q); on = lambda v: np.einsum('tk,tk...->t...', s.share, v[s.corner]); o.p = on(q).astype('f4'); o.n = unit(on(n)); o.on = on
def landmarks(P, n):
    C, W = fetch('m' if n in MAN else 'f'); return np.einsum('kj,kji->ki', W, P[C])


def measures(P, n):
    "the head's own marks for the fine lines (wrinkles.py): half width and row, 1300 a metre, eyes at row 0"
    m = landmarks(P, n); ez = m[[33, 133, 263, 362], 2].mean(); g = lambda *k: tuple(np.mean([[abs(m[j, 0]) * 1300, (ez - m[j, 2]) * 1300] for j in k], 0))
    lm = np.load(f'{T}marks_{n}.npy'); pc = Pic(n); b = lambda *k: tuple(np.mean([[abs(pc.x(lm[j, 0])) * 1300, (ez - pc.z(lm[j, 1])) * 1300] for j in k], 0))
    chin = g(152)
    return dict(eye=0., k=1300, eye_in=g(133, 362), eye_out=g(33, 263), lid_low=g(145, 374), wing=g(129, 358), low=[g(61, 291)], brow=[b(107, 336), b(66, 296), b(105, 334), b(63, 293), b(70, 300)], lowedge=[g(17)], up=[g(0)], peak=g(37, 267), mid=dict(chin=[(0, chin[1] - 4, 0)] * 3), off=[(-2000, 0), (2000, 0)], chin=chin, tip=g(4), sub=g(2)), ez


def mm_(P, f, ids, r):
    "1 round these points, on both sides"
    return np.exp(-(cKDTree(P[ids]).query(f.p * [0, 1, 1] + abs(f.p) * [1, 0, 0])[0] / r) ** 4)


def skin(s, P, n, horns, d, st, much=1.):
    "colour, roughness and fine relief of the head, by where each texel lies"
    k = LOOK[n]; f = Tex(s, P); q = s.q; N = len(q); c = lambda *v: np.array(v, 'f4'); men = n in MAN; u, v = s.at[:, 0], 1 - s.at[:, 1]
    rel = cv2.imread(L.R + 'assets/people_skin/relief.png', cv2.IMREAD_UNCHANGED)[..., 0].astype('f4') / 255; X = ((u - .70) / .26 * 2048 - .5).astype('f4'); Y = (abs(v - .5166) / .26 * 2048 - .5).astype('f4'); on = (X > 2) & (X < 2045) & (Y >= -1) & (Y < 1200) & (s.p[:, 2] > .60) & (s.on_head > .5)
    re = np.full(N, .5, 'f4'); X1 = np.where(on, X, 0); re_ = np.zeros(N, 'f4')
    for a in range(0, N, 32000 * 32): b = min(N, a + 32000 * 32); m = b - a; w = 1024; pad = (-m) % w; xx = np.r_[X1[a:b], np.zeros(pad, 'f4')].reshape(-1, w); yy = np.r_[np.clip(Y[a:b], 0, 2046), np.zeros(pad, 'f4')].reshape(-1, w); re_[a:b] = cv2.remap(rel, xx, yy, cv2.INTER_CUBIC).ravel()[:m]
    re = np.where(on, .5 + (re_ - .5) * k.get('pores', 1), .5); eyeball = np.exp(-(((q[:, 0].__abs__() - 3.1) / 1.0) ** 2 + ((q[:, 2] + .1) / .45) ** 2) ** 2) ; re = .5 + (re - .5) * (1 - eyeball)
    near = lambda pts, w: np.exp(-(s.near(pts) / w) ** 2)
    h_, ez = measures(P, n); xy = np.c_[abs(f.p[:, 0]) * 1300, (ez - f.p[:, 2]) * 1300]; face = np.clip((-f.n[:, 1] - .05) / .3, 0, 1) * (s.on_head > .3) * (s.ears < .5) * (f.p[:, 1] < P[IDS['e_root'], 1] - .015)
    lip = blur(s, s.lips, .0013)
    fam = WR.families(h_, men); calm = (1 - mm_(P, f, [IDS['wing']], .016)) * (1 if men else step(4, 1, q[:, 2])); wr = calm * WR.depth(xy, fam, face * (1 - lip) * (1 - eyeball), s.p, noise) * (.55 + .5 * k['age'])
    neckl = WR.depth(xy, WR.neck(h_), np.clip((-f.n[:, 1]) / .3, 0, 1) * (f.p[:, 2] < P[IDS['chin'], 2] - .02), s.p, noise) * .55
    # pores where the scan has none: neck, scalp, ears, body
    por, own = cells(s, .00115, 3); po2, _ = cells(s, .0021, 5); off = np.where(on, 1 - np.clip(abs(re - .5) * 0 + 1, 0, 1), 1.); off = np.where(on & (Y < 700), .75, 1.)
    body_ = (s.on_head < .4) * 1.6 + 1; fine = -.000045 * step(.35, 0, por) * off - .00005 * step(.30, 0, po2) * off + .00007 * noise(s.p, .0045, 6, 3)
    mm = lambda pts, w: near(pts, w)
    fine = fine * body_; h = (re - .5) * .00032 + wr * (.42 if men else .20) + neckl * .6 + fine
    # --- colour
    sk = c(*k['skin']); C = np.tile(sk, (N, 1)); mix = lambda C, t, a: C + (np.asarray(t, 'f4') - C) * np.clip(a, 0, 1)[:, None]
    red = sk * c(1.10, .80, .82); deep = sk * c(.72, .60, .66); pale = np.minimum(sk * 1.13 + .03, 1); cool = sk * c(.86, .97, 1.08)
    cl = .5 + (.32 + .43 * s.on_head) * k.get('blotch', 1) * noise(s.p, .028, 15, 4, .6); cl2 = .5 + .5 * noise(s.p, .007, 16, 4, .6); cl3 = .5 + .5 * noise(s.p, .0022, 17, 2)
    C = mix(C, pale, .34 * step(.45, .95, cl) + .10 * step(.6, 1, cl2)); C = mix(C, deep, .34 * step(.5, .98, 1 - cl) + .10 * step(.62, 1, 1 - cl2) + .06 * step(.7, 1, cl3))
    nose = mm([(0, -2.4, -3.0), (.9, -1.5, -3.4)], 1.0); chk = mm([(3.6, .6, -2.9), (5.0, 2.2, -2.7)], 1.7)
    C = mix(C, red, .24 * nose + .20 * chk * (.6 + .6 * cl2) + .22 * s.ears + .25 * mm([(0, -1, -9.6), (1.4, -.4, -9.6)], 1.3)); C = mix(C, pale, .28 * mm([(0, -.8, 3.4), (2.6, -.2, 3.6)], 2.0) + .20 * mm([(0, -2.0, -1.2), (0, -1.6, .2)], .5))
    under = mm([(1.7, .1, -.9), (3.2, -.1, -1.35), (4.5, 1.1, -.9)], .62); lidm = mm([(1.6, .3, .35), (3.1, 0., .85), (4.6, 1.3, .55)], .55); C = mix(C, deep * c(1.02, .92, 1.10), .42 * under + .45 * lidm); C = mix(C, deep, .30 * mm([(1.25, .2, .3), (1.35, .3, -1.)], .5) + .22 * mm([(5.6, 4.4, -5.0), (6., 6., -6.5)], 1.8))
    C = mix(C, cool, .22 * mm([(1.6, 0, -5.4), (3.0, 1., -7.8), (1.2, -.2, -9.2)], 1.6))
    fr, fo = cells(s, .0042, 33); 
    if k['freck']:
        fr2, own2 = cells(s, .0028, 35); fr3, own3 = cells(s, .0050, 37); pick = lambda o_, a: step(a, a + .25, np.sin(o_ * 127.1) * .5 + .5); where = np.clip(1.1 * mm([(3.6, .6, -2.4), (2.0, -.6, -2.0), (0, -1.8, -1.6), (5.2, 2., -2.6)], 1.9) + .35 * face * step(-9, 0, q[:, 2]) + .15, 0, 1); C = mix(C, sk * c(.66, .50, .44), k['freck'] * .62 * where * np.clip(.75 * step(.30, .12, fr2) * pick(own2, .45) + .6 * step(.26, .10, fr3) * pick(own3, .6), 0, 1))
    # moles, a few
    rng = np.random.default_rng(40 + n); 
    for _ in range(5): a = np.array([rng.uniform(-6, 6), 0, rng.uniform(-9, 5)]); j = ((q[:, 0] - a[0]) ** 2 + (q[:, 2] - a[2]) ** 2) ** .5; rr = rng.uniform(.05, .09); C = mix(C, sk * c(.42, .34, .36), .7 * np.exp(-(j / rr) ** 4) * face * k.get('moles', 1))
    # stubble: dark roots under the skin and a cold shade
    if k['beard']:
        bd = np.clip(mm([(0, -1., -5.1), (1.8, -.4, -5.4), (3.2, .9, -6.6), (3.4, 1.2, -8.6), (5.2, 4., -8.6), (6.2, 6.5, -6.2), (6.4, 7.2, -4.2)], 1.05) + mm([(0, -.6, -8.4), (0, -.7, -10.4), (2.4, .4, -10.2), (3., 2.2, -11.5)], 1.7) * .6, 0, 1) * (1 - lip) * (s.ears < .5) * step(-12.5, -9.5, q[:, 2]) * (.75 + .25 * noise(s.p, .012, 77, 2)); bd = blur(s, bd, .004); dot, _ = cells(s, .00095, 71); C = mix(C, np.array(k['hair']) ** .8 + sk * .10, .72 * bd * (k['beard'] >= 1)); C = mix(C, sk * c(.62, .70, .78), .24 * k['beard'] * bd * (.7 + .5 * cl2)); C = mix(C, c(.10, .07, .07), .50 * k['beard'] * bd * step(.30, .10, dot) * step(.2, .5, cl3))
    hol = mm([(5.2, 3.2, -5.6), (5.8, 4.6, -4.8), (4.6, 2.0, -7.0)], 1.5); C = mix(C, deep, .40 * hol * (1 if men else .7) + .30 * step(-10, -13, q[:, 2]) * (s.on_head > .3)); C = mix(C, pale, .30 * mm([(4.4, 1.4, -1.9), (5.4, 2.6, -1.7)], 1.0)); C = mix(C, deep, .26 * mm([(1.15, -.5, -.6), (1.25, -.9, -1.7)], .5)); sock = mm([(1.5, .4, .9), (3.0, .2, 1.2), (4.6, 1.1, 1.1)], .55); C = mix(C, deep * .85, .55 * sock)
    # lips: own colour, deeper to the seam and at the edge, paler on the full of the lower one, creased
    m_ = landmarks(P, n); U_, Lo = [78, 191, 80, 81, 82, 13, 312, 311, 310, 415, 308], [78, 95, 88, 178, 87, 14, 317, 402, 318, 324, 308]; seam = np.interp(f.p[:, 0], m_[U_, 0], (m_[U_, 2] + m_[Lo, 2]) / 2); ds = np.abs(f.p[:, 2] - seam); low = f.p[:, 2] < seam; L_ = c(*k['lip']); C = mix(C, np.where(low[:, None], L_ * 1.14 + .02, L_ * .80), .86 * step(.10, .85, lip) * (.90 + .20 * cl3)); C = mix(C, L_ * .42, .85 * np.exp(-(ds / .0010) ** 2) * step(.3, .8, lip)); lc = np.clip((.5 - re) * 6, 0, 1); C = mix(C, L_ * .72, .5 * lc * lip); C = mix(C, pale, .30 * np.exp(-((lip - .10) / .10) ** 2) * face * (lip > .01) * (~low))
    lr = np.concatenate([CubicSpline(np.linspace(0, 1, 9), e)(np.linspace(0, 1, 60)) for r_ in lidring(P, n) for e in r_[:1]]); C = mix(C, sk * c(.22, .15, .16), (.55 if men else .8) * np.exp(-(cKDTree(lr).query(f.p)[0] / .0013) ** 2))
    # nostrils and the corner of the eye
    C = mix(C, deep * .25, .95 * step(-.35, -.75, f.n[:, 2]) * mm([(.75, -1.2, -3.9)], .62)); 
    # round the horns: dark, purple, veined, running out in fingers
    for hn, sg in [(hn, sg) for hn in horns for sg in hn.sides]:
        g = np.array([sg, 1, 1]); w = f.p - hn.o * g; a = hn.ax * g; hh = w @ a; rad = np.linalg.norm(w - hh[:, None] * a, axis=1); e = (rad / hn.rr - 1) + .22 * noise(s.p, .010, 51, 3) + .10 * noise(s.p, .003, 52, 2); on_ = np.linalg.norm(w, axis=1) < 5 * hn.rr; tl = np.linspace(.09, min(1, hn.t0 + .07 / hn.len + .1), 150); lp = hn.cs(tl) * g; dl, il = cKDTree(lp).query(f.p[on_]); e = np.full(N, 9., 'f4'); e[on_] = (dl / hn.r(tl)[il] - 1) * hn.r(tl)[il] / hn.rr; e += .12 * noise(s.p, .010, 51, 3) + .05 * noise(s.p, .003, 52, 2)
        C = mix(C, sk * c(.52, .44, .50), .62 * step(.75, .0, e) * on_); C = mix(C, sk * c(.80, .70, .80), .5 * step(1.5, .4, e) * on_); h += .00014 * np.sin(e * 16 + .5 * noise(s.p, .012, 55, 1)) * step(1.0, .15, e) * on_ + 0 * noise(s.p, .0022, 53, 3) * step(.7, 0, e) * on_ - .00010 * step(.35, 0, abs(noise(s.p, .007, 54, 2))) * step(.6, 0, e) * on_
    if 'fiend' in k: C, h = FD.hide_(s, f, P, n, landmarks(P, n), horns, C, h, sk, k['fiend'], much)
    cav = np.clip((h - blur(s, h, .0022)) / .00022, -1, 1); C = C * (1 + .13 * np.minimum(cav, 0) + .05 * np.maximum(cav, 0))[:, None]
    lum = 1 + .06 * noise(s.p, .0013, 19, 2); C = C * lum[:, None]
    # brow: the skin under the hairs is shaded too
    for sg in (1, -1): A_, B_ = [np.array([[sg * abs(pc_x(n, a)), pc_z(n, b)] for a, b in e]) for e in BROW[n]]; t_ = np.linspace(0, 1, 60); up_, lo_ = PchipInterpolator(np.linspace(0, 1, 5), A_)(t_), PchipInterpolator(np.linspace(0, 1, 4), B_)(t_); md = (up_ + lo_) / 2; hw_ = np.linalg.norm(up_ - lo_, axis=1) / 2; d_, i_ = cKDTree(md).query(f.p[:, [0, 2]]); C = mix(C, np.array(k['brow']) + sk * .30, .30 * k.get('roots', 1) * step(1.25, .55, d_ / np.maximum(hw_[i_], .0012)) * face)
    s.bare = C.astype('f4')
    if 'scalp' in k or 1:    # hair roots
        c_, HL = hairline(np.load(f'{T}bare_{n}.npy'), Pic(n), HAIRLINE[n], n); d_ = unit(f.p - c_); az_ = np.degrees(np.arctan2(abs(d_[:, 0]), -d_[:, 1])); el_ = np.degrees(np.arcsin(np.clip(d_[:, 2], -1, 1))); sc = step(*((-2, 9) if men else (-6, 6)), el_ - np.interp(az_, *HL) + 3 * noise(s.p, .006, 61, 3)) * (s.ears < .3) * (s.on_head > .5); C = mix(C, np.array(k['hair']) ** .45, (.85 if n != 9 else 0) * k.get('roots', 1) * sc * (.75 + .35 * cl3)); az = 0 * az_; hl = 6.8 - 1.0 * np.exp(-((np.abs(q[:, 0]) - 0) / 1.6) ** 2) * (n not in MAN); sc = step(-.4, 1.0, q[:, 2] - np.interp(np.abs(q[:, 0]) + np.clip(q[:, 1], 0, 20) * .55, [0, 3, 6, 8, 9.5, 11, 14], [hl.max(), 7.2, 6.6, 4.6, .5, 1., -4]) + .5 * noise(s.p, .006, 61, 2)) * (s.ears < .3) * (s.on_head > .5) * (q[:, 2] > -9); sc = 0
    rough = np.clip(.50 - .10 * nose - .06 * chk - .05 * mm([(0, -.8, 3.4), (2.6, -.2, 3.6)], 2.0) - .13 * lip + .05 * cl2 + .10 * under * 0 - .05 * cav, .25, .8)
    C, h, rough, cl = FG.dressed(st, s, f, C, h, rough, k['skin'])
    os.makedirs(d, exist_ok=True); HD.save(s, lin(np.clip(C, 0, 1)).astype('f4'), d + '/colour.png'); HD.save(s, rough, d + '/rough.png'); cv2.imwrite(d + '/normal.png', (HD.normalmap(s, f, h)[..., ::-1] * 255 + .5).astype('u1')); return f


# ---------------------------------------------------------------- eyes, lashes, brows
UPL = [33, 246, 161, 160, 159, 158, 157, 173, 133]; LOL = [33, 7, 163, 144, 145, 153, 154, 155, 133]
UPR = [263, 466, 388, 387, 386, 385, 384, 398, 362]; LOR = [263, 249, 390, 373, 374, 380, 381, 382, 362]


def _rims():
    "the lids' own edge on the mesh: the loop of points in front of the wet edge, left eye, by angle"
    wet = set(range(13352, 13379)); nb = set()
    for f in F.tolist():
        for a, b in zip(f, f[1:] + f[:1]):
            if a in wet and 6784 <= b <= 6850: nb.add(b)
            if b in wet and 6784 <= a <= 6850: nb.add(a)
    return np.array(sorted(nb))
RIM = _rims()
HAIRLINE = {0: 372, 4: 358, 1: 345, 2: 366, 3: 335, 5: 352, 6: 350, 7: 366}      # its row in the middle, ref<n>.png


def lidring(P, n, count=9):
    "the free edge of the lids of the left and right eye, outer corner to inner: upper, lower"
    out = []
    for sd in (0, 1):
        q = P[RIM if sd == 0 else MIRA[RIM]]; x = abs(q[:, 0]); o, i = np.argmax(x), np.argmin(x); w = (x - x[i]) / (x[o] - x[i]); line = q[i, 2] + (q[o, 2] - q[i, 2]) * w; two = []
        for up in (1, 0):
            k = [j for j in range(len(q)) if j not in (o, i) and (q[j, 2] > line[j]) == bool(up)]; k = [o] + sorted(k, key=lambda j: -x[j]) + [i]; e = q[k]; l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(e, axis=0), axis=1))]; two.append(np.stack([np.interp(np.linspace(0, l[-1], count), l, e[:, a]) for a in range(3)], 1))
        out.append(tuple(two))
    return out


def eyeplace(P, ring, sd):
    "the ball's middle and radius: it lies against the middle of the lids"
    c, R = ME.ball(P, 1 if sd == 0 else -1); return c, R, np.concatenate(ring[sd])


def seat(P):
    b = L.base('f'); P = P.copy()
    for s in (1, -1): P[ME.BALL[s]] = b[ME.BALL[s]] + P[ME.RIM[s]].mean(0) - b[ME.RIM[s]].mean(0)
    return ME.seated(L.H, P)


def draped(P, ring, gap=.0007):
    "lids lie over the ball: skin in front of it is pushed out to its surface"
    P = P.copy()
    for _ in range(3):
        n = Q.normals(P[:S]); D = np.zeros((S, 3))
        for sd in (0, 1):
            c, R, w = eyeplace(P, ring, sd); v = P[:S] - c; d = np.linalg.norm(v, axis=1); on = (d < R + gap) & (d > R * .72) & (v[:, 1] < -.25 * R) & (n[:, 1] < -.05); D[on] += (v / d[:, None] * (R + gap - d)[:, None])[on]
        P[:S] += .6 * D + .4 * L.H.smooth(D, 1)
    return P


def shut(P, over=.0005):
    "no slit between the lips, right to the corners: the two inner edges meet half way"
    import rails as RA
    way = lambda a: np.array(RA.path(IDS[a], RA.CORNER, np.where(RA.LIPS, 1, 50.))); lu, ll = way('up_low'), way('low_top'); P = P.copy(); q = P[:S]; D = np.zeros((S, 3)); par = lambda e: (lambda c: c / c[-1])(np.r_[0, np.cumsum(np.linalg.norm(np.diff(e, axis=0), axis=1))]); worst = 0
    for m in (np.arange(len(P)), MIRA):
        u, l = m[lu], m[ll]; pu, pl = par(q[u]), par(q[l]); other = lambda x, px, y, py: np.stack([np.interp(px, py, q[y][:, a]) for a in range(3)], 1) - q[x]
        gu, gl = other(u, pu, l, pl) / 2, other(l, pl, u, pu) / 2; worst = max(worst, abs(gu[:, 2]).max() * 2000); gu[:, 0] = gl[:, 0] = 0; gu[:, 2] -= over / 2 * (pu < .97); gl[:, 2] += over / 2 * (pl < .97); gu[:, 1] = gl[:, 1] = 0
        du, iu = cKDTree(q[u]).query(q); dl, il = cKDTree(q[l]).query(q); side = (q[:, 0] * np.sign(q[u[3], 0]) > -1e-6); near = np.minimum(du, dl) < .02; D += np.where((du < dl)[:, None], gu[iu], gl[il]) * (np.exp(-(np.minimum(du, dl) / .0042) ** 2) * side * near)[:, None]
    P[:S] += D; print('lips apart mm', round(worst, 2)); return P


def lipped(P, n):
    "a rounder pair of lips, and corners that don't hang"
    m = landmarks(P, n); q = P[:S]; D = np.zeros((S, 3)); g = lambda pts, r: np.exp(-(cKDTree(pts).query(q)[0] / r) ** 2); men = n in MAN
    up_ = (m[[37, 0, 267]] + m[[82, 13, 312]]).mean(0) / 2; se = np.interp(q[:, 0], np.sort(m[[61, 13, 291], 0]), m[[61, 13, 291], 2][np.argsort(m[[61, 13, 291], 0])]); wide_ = abs(m[291, 0] - m[61, 0]) / 2; near_ = np.exp(-(np.clip(abs(q[:, 2] - se) - .006, 0, None) / .005) ** 2) * np.clip(1.15 - (abs(q[:, 0]) / wide_) ** 2, 0, 1) * (abs(q[:, 1] - m[13, 1]) < .02); D[:, 2] += (.30 if men else .20) * (q[:, 2] - se) * near_ * (abs(q[:, 2] - se) < .02); D[:, 2] += .0011 * g(m[[37, 267]], .0030) - .0006 * g(m[[0]], .0026)
    D[:, 1] -= (.0042 if men else .0044) * g((m[[37, 0, 267]] + m[[82, 13, 312]]) / 2, .0032) + (.0026 if men else .0028) * g((m[[84, 17, 314, 181, 405]] + m[[87, 14, 317, 178, 402]]) / 2, .0036); D[:, 2] += (.0004 if men else .0008) * g(m[[61, 291]], .0065); P = P.copy(); P[:S] += D; return P


def carved(P, n):
    "the pictures' cheekbones, hollow cheeks and jaw line, which landmarks can't see"
    m = landmarks(P, n); q = P[:S]; nn = Q.normals(q); D = np.zeros(S); k = 1.5 if n in MAN else 1.0; g = lambda p, r: np.exp(-(((q * np.where(q[:, :1] < 0, [-1, 1, 1], [1, 1, 1]) - p) / np.array(r)) ** 2).sum(1)); at = lambda *i: np.mean([m[j] * [np.sign(m[j, 0]), 1, 1] for j in i], 0)
    D -= .0048 * k * g((at(205, 425) * .45 + at(215, 435) * .55), (.013, .020, .017)); D += .0044 * k * g(at(117, 346, 123, 352), (.014, .018, .008)); ch = P[IDS['chin']]; jaw = at(172, 397); D += .0012 * k * g(jaw, (.012, .022, .010)); D -= .0045 * k * g(jaw - [.004, -.004, .024], (.022, .026, .013)); D += .0012 * k * g(at(105, 334, 107, 336) - [0, 0, .003], (.018, .012, .005))
    br = np.concatenate([[pc_x(n, a), pc_z(n, b)] for a, b in BROW[n][1]]).reshape(-1, 2); br[:, 0] = abs(br[:, 0]); ax = np.c_[abs(q[:, 0]), q[:, 2]]; db = cKDTree(CubicSpline(np.linspace(0, 1, len(br)), br)(np.linspace(0, 1, 40))).query(ax)[0]; fr = np.clip((-nn[:, 1] - .1) / .4, 0, 1) * (q[:, 1] < P[IDS['e_root'], 1] - .02)
    D += (.0044 if n in MAN else .0024) * np.exp(-(db / .0085) ** 2) * fr
    lidl = np.array([m[j] * [np.sign(m[j, 0]), 1, 1] for j in (246, 161, 160, 159, 158, 157, 173, 466, 388, 387, 386, 385, 384, 398)])[:, [0, 2]]; dl = cKDTree(lidl).query(ax)[0]; fold = np.exp(-((dl / (dl + db + 1e-6) - .62) / .22) ** 2) * (dl + db < .030) * (ax[:, 1] > lidl[:, 1].mean() - .002); D += (.0030 if n in MAN else .0022) * fold * fr      # the skin under the brow hangs over the lid
    pt = lambda i, dx=0., dz=0.: m[i] * [np.sign(m[i, 0]), 1, 1] + [dx, 0, dz]; br_ = np.array([m[i] for i in (168, 6, 197, 195, 5)]); br_ = CubicSpline(np.linspace(0, 1, 5), br_)(np.linspace(0, 1, 30)); da = np.linalg.norm((q - br_[cKDTree(br_[:, 1:]).query(q[:, 1:])[1]]) * [0, 1, 1], axis=1) < .012; D += .0016 * np.exp(-(q[:, 0] / .0036) ** 2) * da * (cKDTree(br_).query(q)[0] < .012) - (.0016 if n in MAN else .0009) * np.exp(-((abs(q[:, 0]) - .0100) / .0036) ** 2) * (cKDTree(br_).query(q)[0] < .020)
    D += .0014 * np.exp(-(np.linalg.norm(q - m[4], axis=1) / .0055) ** 2) - .0015 * np.exp(-(cKDTree(m[[198, 420, 209, 429, 49, 279]]).query(q)[0] / .0032) ** 2)
    P = P.copy(); P[:S] += L.H.smooth(nn * D[:, None], 1); return jawline(P, n)


JAW = {0: [(186, 660), (186, 690), (182, 728), (174, 764), (159, 800), (130, 824), (74, 848)], 4: [(176, 650), (171, 692), (165, 728), (148, 764), (119, 800), (87, 824), (52, 843)]}      # half width, row in ref<n>.png
BROW = {0: ([(524, 500), (564, 491), (606, 480), (634, 487), (654, 505)], [(526, 524), (570, 516), (612, 506), (654, 509)]), 4: ([(552, 511), (590, 503), (638, 488), (660, 495), (676, 511)], [(554, 531), (596, 520), (644, 505), (676, 513)])}      # upper and lower edge, inner end first
BROW.update(FD.BROW); HAIRLINE.update(FD.HAIRLINE)
for n_ in range(8, 16): lm_ = np.load(f'{T}marks_{n_}.npy') if os.path.exists(f'{T}marks_{n_}.npy') else None; JAW[n_] = None if lm_ is None else [((abs(lm_[a, 0] - lm_[b, 0]) / 2 * 3), (lm_[a, 1] + lm_[b, 1]) / 2 * 3) for a, b in ((361, 132), (288, 58), (397, 172), (365, 136), (379, 150), (378, 149))]
JAW.update({1: [(188, 660), (187, 700), (180, 740), (165, 780), (135, 820), (90, 850)], 2: [(180, 660), (178, 700), (170, 740), (152, 780), (118, 820), (75, 846)], 3: [(177, 650), (172, 690), (163, 725), (145, 760), (112, 795), (66, 828)], 5: [(181, 640), (178, 680), (168, 720), (150, 760), (118, 800), (75, 835)], 6: [(187, 640), (184, 680), (175, 720), (160, 760), (128, 800), (80, 840)], 7: [(185, 640), (181, 680), (174, 720), (158, 760), (128, 800), (80, 840)]})
BROW.update({1: ([(550, 498), (580, 486), (620, 475), (660, 482), (688, 500)], [(552, 510), (590, 503), (635, 492), (688, 502)]), 2: ([(560, 499), (595, 489), (630, 480), (662, 480), (686, 493)], [(562, 512), (600, 505), (645, 495), (686, 495)]), 3: ([(515, 492), (552, 482), (592, 471), (620, 474), (644, 492)], [(517, 506), (555, 499), (600, 487), (644, 494)]), 5: ([(560, 498), (595, 490), (635, 478), (665, 476), (682, 488)], [(562, 514), (600, 504), (640, 490), (682, 490)]), 6: ([(515, 534), (550, 517), (585, 502), (608, 496), (648, 516)], [(517, 547), (555, 536), (600, 518), (648, 519)]), 7: ([(505, 533), (540, 520), (575, 507), (597, 503), (622, 521)], [(507, 546), (545, 540), (590, 521), (623, 523)])})
pc_x = lambda n, a: float(Pic(n).x(X0(n) + a / 3))
pc_z = lambda n, b: float(Pic(n).z(b / 3))
def jawline(P, n):
    "the outline of cheek and jaw as drawn; the middle of the face stays"
    pc = Pic(n); g = np.array(JAW[n], float); z = pc.z(g[:, 1] / 3); want = g[:, 0] / 3 * pc.s; q = P[:S].copy(); back = P[IDS['e_root'], 1] - .004; ch = P[IDS['chin'], 2]; up = z > ch + .001; z, want = z[up], want[up]
    for it in range(3):
        nn = Q.normals(q); have = []
        for z0 in z: m = (abs(q[:, 2] - z0) < .006) & (q[:, 1] < back) & (nn[:, 1] < .5) & (q[:, 2] > ch - .004); have.append(abs(q[m, 0]).max())
        have = np.array(have); f = (want - have); o = np.argsort(z); d = np.interp(q[:, 2], np.r_[z[o][0] - .012, z[o], z[o][-1] + .025], np.r_[0, f[o], 0]); lim = np.interp(q[:, 2], z[o], have[o]); w = np.clip(abs(q[:, 0]) / lim, 0, 1.05) ** 2.5 * np.clip((back + .012 - q[:, 1]) / .02, 0, 1); D = np.zeros((S, 3)); D[:, 0] = np.sign(q[:, 0]) * d * w; q += L.H.smooth(D, 3)
        if it in (0, 2): print('jaw off mm', np.round(f * 1000, 1))
    P = P.copy(); P[:S] = q; return P


def uneven(P, n, much=.7):
    import mh_uneven as U; W = U.roll(200 + n); f = f'{T}uneven_{"m" if n in MAN else "f"}.pkl'
    if not os.path.exists(f): pickle.dump(U.shapes(L.H, 'm' if n in MAN else 'f'), open(f, 'wb'))
    Sh = pickle.load(open(f, 'rb')); d = sum(Sh[k] * w for k, w in W.items()) * much; print('uneven', {k: round(float(v), 2) for k, v in W.items()}, 'most mm', (np.linalg.norm(d[:S], axis=1).max() * 1000).round(1)); return P + d


def eyes(P, n, ring):
    k = LOOK[n]; out = []
    for sd, e in enumerate(EYE):
        c, R, w = eyeplace(P, ring, sd); m = (w.max(0) + w.min(0)) / 2; sg = 1 if sd == 0 else -1
        U, V = 300, 256; a1 = np.linspace(0, np.pi, U); a1 = np.pi * (a1 / np.pi) ** 1.5; A, H = np.meshgrid(a1, np.linspace(0, 2 * np.pi, V, endpoint=False), indexing='ij'); H = H + 0; ta = .015 * sg
        g = np.stack([np.sin(A) * np.cos(H), -np.cos(A), np.sin(A) * np.sin(H)], -1); g = g @ L.axis((0, 0, 1), np.degrees(ta)).T; rng = np.random.default_rng(6 + sd)
        ia, pa = .475, .160; p = c + g * R * (1 - .045 * np.exp(-(A / (ia * .75)) ** 4))[..., None]     # iris lies a little back, the clear shell stands before it
        pt = np.stack([np.cos(H) * A / ia, np.sin(H) * A / ia, 0 * A], -1); r_ = A / ia; ray = lambda f_, sd_: noise(np.stack([np.cos(H) * f_, np.sin(H) * f_, r_ * .5], -1).reshape(-1, 3), 1., sd_, 3).reshape(A.shape)
        fib = ray(17, 3 + sd) * .6 + ray(34, 5 + sd) * .5; ir = np.array(k['iris']); ct = np.exp(-((r_ - .45 - .05 * ray(6, 8)) / .11) ** 2); 
        I = ir * (.62 + .55 * np.clip(fib, -.8, 1.2))[..., None]; I = I + (np.minimum(ir * 1.9 + .06, 1) - I) * (.55 * ct)[..., None]; I = I * (1 - .82 * PT.step(.80, 1.02, r_))[..., None] * (.80 + .3 * PT.step(.95, .5, r_))[..., None]; I = I * (.55 + .45 * PT.step(.30, .40, r_))[..., None]
        ve = np.exp(-(np.abs(noise((g * .012).reshape(-1, 3), .0042, 31 + sd, 3).reshape(A.shape)) / .045) ** 2) * PT.step(.6, 1.0, A) ; W = np.array([.66, .585, .545]) * (1 - .10 * PT.step(.7, 1.3, A))[..., None]; W = W + (np.array([.50, .16, .13]) - W) * (.42 * ve)[..., None]; W = W + (np.array([.55, .27, .24]) - W) * (.55 * PT.step(.75, 1.25, A) * PT.step(.2, 1., -np.cos(H) * sg * 1.0))[..., None]
        # whites: never white, dim in the lids' shadow, most under the upper one
        dn = lambda e: cKDTree(CubicSpline(np.linspace(0, 1, 9), ring[sd][e])(np.linspace(0, 1, 80))).query(p.reshape(-1, 3))[0].reshape(A.shape); du, dl = dn(0), dn(1); shade = (1 - .62 * np.exp(-(du / .0026) ** 1.3)) * (1 - .28 * np.exp(-(dl / .0014) ** 1.3)); W = W * np.array([.93, .90, .87]) * shade[..., None]; I = I * (1 - .55 * np.exp(-(du / .0030) ** 1.3))[..., None]
        t = PT.step(ia - .035, ia + .045, A)[..., None]; col = I * (1 - t) + W * t; AA = A if not k.get('fiend', {}).get('slit') else np.sqrt((np.sin(A) * np.cos(H) / .36) ** 2 + (np.sin(A) * np.sin(H) / 2.05) ** 2) + 9 * (A > 1.2); col = col * PT.step(pa - .015, pa + .02, AA + .008 * ray(9, 12))[..., None] + .002
        Fc = [(i * V + j, (i + 1) * V + j, (i + 1) * V + (j + 1) % V, i * V + (j + 1) % V) for i in range(U - 1) for j in range(V)]; out.append(dict(mat='eyeball', p=p.reshape(-1, 3), faces=Fc, col=np.clip(col, 0, 1).reshape(-1, 3), rough=.5))
        cp = c + g * (R * (1.004 + .058 * np.exp(-(A / .50) ** 2.6)))[..., None]; out.append(dict(mat='cornea', p=cp.reshape(-1, 3), faces=Fc, col=np.ones((U * V, 3)), rough=.02, clear=1))
        # wet edge along the lower lid
        lw = CubicSpline(np.linspace(0, 1, 9), ring[sd][1])(np.linspace(0, 1, 40))
        if len(lw) > 3:
            tt = np.linspace(0, 1, 60); l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(lw, axis=0), axis=1))]; ln = np.stack([np.interp(tt * l[-1], l, lw[:, j]) for j in range(3)], 1); v = ln - c; ln = c + unit(v) * (R * 1.012); pp, ff, _, _ = PT.tube(ln, np.tile([0, 0, 1.], (60, 1)), np.full(60, .00042), np.full(60, .00042), 10); out.append(dict(mat='wet', p=pp, faces=ff, col=np.ones((len(pp), 3)), rough=.03, clear=1))
        LOOK[n].setdefault('eyec', []).append((c, R))
    return out


def lashes(P, n, ring, seed=3):
    men = n in MAN; rng = np.random.default_rng(seed); O, Rr = [], []
    for sd, sg in ((0, 1), (1, -1)):
        for up, cnt, ln, wd in ((1, 300 if not men else 230, .0098 if not men else .0074, 1.15e-4), (0, 110 if not men else 90, .0050 if not men else .0042, 6.5e-5)):
            e = CubicSpline(np.linspace(0, 1, 9), ring[sd][0 if up else 1][::-1])(np.linspace(0, 1, 50)); l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(e, axis=0), axis=1))]; t = np.sort(rng.random(cnt) ** .85 * .86 + .13); p = np.stack([np.interp(t * l[-1], l, e[:, j]) for j in range(3)], 1); c_, R_, _ = eyeplace(P, ring, sd); p = c_ + unit(p - c_) * (R_ + rng.uniform(.0010, .0021, cnt))[:, None]; p[:, 2] += rng.uniform(-.0002, .0004, cnt) * (1 if up else -1)
            tuft = np.round(t * cnt / 5) * 5 / cnt; fan = np.clip((tuft - .35) / .65, -.4, 1); d = np.c_[sg * fan * .80, -np.ones(cnt) * (.90 if up else .75), (.02 if up else -.42) * np.ones(cnt)] + rng.normal(0, .10, (cnt, 3)); d = unit(d); L_ = ln * (.45 + .65 * np.clip(np.sin(np.clip(t, .05, .92) * 2.5), .1, 1)) * rng.uniform(.7, 1.12, cnt); a = np.linspace(0, 1, 12)[None, :, None]
            O.append(p[:, None] + d[:, None] * L_[:, None, None] * a + np.array([0, 0, 1 if up else -.35]) * L_[:, None, None] * .62 * a ** 2.1); Rr.append(np.linspace(1, .12, 12)[None] ** .8 * wd * np.ones((cnt, 1)))
    return np.concatenate(O), np.concatenate(Rr)


def onskin(P, xz):
    "the skin's front at these (x, z): point and way out, by casting onto the rounded mesh"
    import trimesh
    q = P[:S]; ok = (q[F][:, :, 1] < P[IDS['e_root'], 1]).all(1) & (q[F][:, :, 2] > P[IDS['chin'], 2]).all(1); f = F[ok]; t = np.concatenate([f[:, :3], f[:, [0, 2, 3]]]); t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    m = trimesh.Trimesh(q, t, process=False); o = np.c_[xz[:, 0], np.full(len(xz), -.4), xz[:, 1]]; loc, ir, it = m.ray.intersects_location(o, np.tile([0, 1., 0], (len(o), 1)), multiple_hits=False); p, nn = onskin0(P, xz); p[ir] = loc; vn = Q.normals(q)[t[it]]; nn[ir] = unit(vn.mean(1)); return p, nn


def onskin0(P, xz):
    "the skin's front at these (x, z): point and way out"
    q = P[:S]; n = Q.normals(q); ok = (n[:, 1] < -.05) & (q[:, 2] > P[IDS['chin'], 2] - .05); tr = cKDTree(q[ok][:, [0, 2]]); d, i = tr.query(xz, k=6); w = 1 / (d + 5e-4) ** 2; w /= w.sum(1, keepdims=True); y = (q[ok][i][..., 1] + 0) ; nn = n[ok][i]; pq = q[ok][i]
    yy = pq[..., 1] - (nn[..., 0] * (xz[:, None, 0] - pq[..., 0]) + nn[..., 2] * (xz[:, None, 1] - pq[..., 2])) / np.minimum(nn[..., 1], -.15); return np.c_[xz[:, 0], (yy * w).sum(1), xz[:, 1]], unit((nn * w[..., None]).sum(1))


def brows(P, n, seed=5):
    "hair by hair inside the picture's own brow: up at the inner end, lying outward, the two rows meeting"
    lm = np.load(f'{T}marks_{n}.npy'); pc = Pic(n); rng = np.random.default_rng(seed); O, R = [], []; men = n in MAN
    for sg, up, lo in ((1, [336, 296, 334, 293, 300], [285, 295, 282, 283, 276]), (-1, [107, 66, 105, 63, 70], [55, 65, 52, 53, 46])):
        A, B = [np.array([[sg * abs(pc_x(n, a)), pc_z(n, b)] for a, b in e]) for e in BROW[n]]
        t5 = np.linspace(0, 1, 5); t4 = np.linspace(0, 1, 4); fa, fb = PchipInterpolator(t5, A), PchipInterpolator(t4, B); cnt = 820 if men else 600; t = rng.beta(1.05, 1.25, cnt * 2); v = rng.random(cnt * 2); keep = rng.random(cnt * 2) < np.clip(t / .10, .25, 1) * (1 - .25 * abs(v - .5) * 2); t, v = t[keep][:cnt], v[keep][:cnt]
        v = .04 + .92 * v; xz = fa(t) * v[:, None] + fb(t) * (1 - v[:, None]); al = unit(np.c_[(fa(np.minimum(t + .03, 1)) + fb(np.minimum(t + .03, 1)) - fa(np.maximum(t - .03, 0)) - fb(np.maximum(t - .03, 0)))]); pr = np.c_[-al[:, 1], al[:, 0]] * sg
        lean = np.where(v < .55, 1.15 - 1.1 * PT.step(.0, .45, t), .55 - 1.05 * PT.step(.0, .5, t)) + rng.normal(0, .14, len(t)); d2 = unit(al + pr * lean[:, None]); ln = (.0088 if men else .0074) * rng.uniform(.65, 1.15, len(t)) * (1 - .35 * t) * np.clip(.55 + t * 3, 0, 1); K = 9; a = np.linspace(0, 1, K); bend = -.30 * pr
        pts = xz[:, None] + (d2[:, None] * a[None, :, None] + bend[:, None] * (a ** 2)[None, :, None] * (v > .5)[:, None, None]) * ln[:, None, None]; p3, nn = onskin(P, pts.reshape(-1, 2)); lift = (.00035 + .0010 * np.sin(a * np.pi * .85))[None].repeat(len(t), 0).ravel(); O.append((p3 + nn * lift[:, None]).reshape(len(t), K, 3)); R.append(np.linspace(1, .25, K)[None] * rng.uniform(4.2e-5, 7.0e-5, (len(t), 1)))
    return np.concatenate(O), np.concatenate(R)


def fuzz(s, f, seed=9, count=9000):
    "the fine down that lights up the outline"
    rng = np.random.default_rng(seed); ok = np.nonzero((s.on_face > .5) & (s.lips < .2) & (f.n[:, 1] < .5))[0]; i = rng.choice(ok, count); p, n = f.p[i], f.n[i]; d = unit(n * .35 + np.array([0, .25, -.7]) + rng.normal(0, .25, (count, 3))); a = np.linspace(0, 1, 5)[None, :, None]; L_ = rng.uniform(.001, .0026, count)[:, None, None]; return p[:, None] + d[:, None] * L_ * a + n[:, None] * .0002, np.tile(np.linspace(1, .2, 5) * 9e-6, (count, 1))


def opened(P, n):
    "the pictures' glow hides the lids' own line: both are drawn to an open eye's curve, fullest over the iris, corners kept, lying on the ball"
    men = n in MAN; D = np.zeros((S, 3)); q = P[:S]; ring = lidring(P, n)
    for sd, (U_, Lo) in enumerate(lidring(P, n, 40)):
        a, b = U_[0], U_[-1]; c, R, _ = eyeplace(P, ring, sd); A, G, B = [], [], []
        for e, up in ((U_, 1), (Lo, 0)):
            t = np.clip((abs(e[:, 0]) - abs(b[0])) / (abs(a[0]) - abs(b[0])), 0, 1); h = (.0050 if men else .0057) * np.sin(np.pi * t ** .86) ** .70 if up else -(.0030 if men else .0033) * np.sin(np.pi * t ** 1.2) ** .8
            g = e.copy(); g[:, 2] = b[2] + (a[2] - b[2]) * t + h; v = g - c; r = R + .0012; hyp = np.hypot(v[:, 0], v[:, 2]); ok = hyp < r * .85; g[ok, 1] = c[1] - np.sqrt(r * r - hyp[ok] ** 2); A.append(e); G.append(g - e)
        A, G = np.concatenate(A), np.concatenate(G); d, i = cKDTree(A).query(q, k=4); w = 1 / (d + 2e-4) ** 2; w /= w.sum(1, keepdims=True); D += (G[i] * w[..., None]).sum(1) * np.exp(-(d[:, 0] / .0042) ** 2)[:, None]
    P = P.copy(); P[:S] += D; return P


def wider(P, k=.10):
    "eyes a touch larger, ball and all"
    P = P.copy()
    for e in EYE: c = P[e].mean(0); q = P[:S]; w = np.exp(-(np.linalg.norm((q - c) * [1, .7, 1.2], axis=1) / .024) ** 2) * (np.sign(q[:, 0]) == np.sign(c[0])); P[:S] += (q - c) * [1, .3, .8] * (k * w)[:, None]; P[e] = c + (P[e] - c) * (1 + .6 * k)
    return P


def build(n, tex=True, size=4096, much=1.):
    import time; t0 = time.time(); P = ears(np.load(f'{T}face_{n}.npy'), n); hs = [Horn(n, j) for j in range(len(HORNS[n]))]; P = carved(P, n)
    for hn in hs: n > 7 and hn.seat(P); P = raised(P, hn)
    P = wider(P)
    for _ in range(2): P = opened(seat(P), n)
    P = ME.folded(L.H, seat(P), **ME.LIDS['m' if n in MAN else 'f'])      # the shared rule for every race's eyes (tools/makehuman/mh_eyes.py): iris in the middle of the lids, lids round the ball, a fold over them
    P = shut(shut(uneven(lipped(P, n), n))); ring = lidring(P, n); P = draped(P, ring); np.save(f'{T}bare_{n}.npy', P); st = FG.Stand(n); P = st.body(P); s = HD.sheet(size); HD.texel(s) if 0 else None
    if not hasattr(s, 'texel'): im = np.full((s.size, s.size, 3), np.nan, 'f4'); im[s.have] = s.p; s.texel = float(np.nanmedian(np.linalg.norm(im[2000:2400, 1:] - im[2000:2400, :-1], axis=2)))
    d = f'/tmp/tf_{n}'; f = skin(s, P, n, hs, d, st, much) if tex else Tex(s, P); print('skin', round(time.time() - t0)); ring = lidring(P, n); prt = eyes(P, n, ring); fk = LOOK[n].get('fiend', {}); lm = landmarks(P, n)
    for j, hn in enumerate(hs): hm = [horn_mesh(hn, 1 + n + 20 * j, a) for a in hn.sides]; grown(hm, P, LOOK[n]['skin'], hn, s, d); prt += hm
    if fk.get('bumps') and much > .05: prt.append(FD.spurs(P, n, lm, hs, much, LOOK[n]['skin'], fk['bumps']))
    if fk.get('fangs') and much > .05: prt.append(FD.fangs(lm, much, n in MAN))
    prt = prt + FG.tail(st, P, LOOK[n]['skin'], n)
    D = dict(p=P[:S], faces=F, uv=np.asarray(L.H.uv)[L.H.uv_faces].reshape(-1, 4, 2), parts=len(prt)); 
    for i, q in enumerate(prt): D[f'part{i}'] = np.array(q, object)
    for i, (H, r, col, kind) in enumerate([(*lashes(P, n, ring), (.012, .009, .008), 0), (*brows(P, n), LOOK[n]['brow'], 0), (*fuzz(s, f), (.75, .62, .58), 0)]): D[f'hair{i}'] = H.astype('f4'); D[f'hairr{i}'] = r.astype('f4'); D[f'haircol{i}'] = np.array(col)
    np.savez(f'{T}scene_{n}.npz', **D); np.save(f'{T}head_{n}.npy', P); np.save(f'{T}lm_{n}.npy', landmarks(P, n)); ln = lambda f: np.concatenate([f(hn, np.linspace(hn.t0, 1, 80)) for hn in hs]); pickle.dump(dict(line=ln(lambda hn, t: hn.cs(t)), rad=ln(lambda hn, t: hn.r(t) + .0065 * np.clip(1 - np.linspace(0, 1, 80) / .5, 0, 1) ** .5)), open(f'{T}horn_{n}.pkl', 'wb')); print(n, 'built', round(time.time() - t0))


if __name__ == '__main__':
    for n in map(int, [a for a in sys.argv[1:] if a.isdigit()]): build(n, 'notex' not in sys.argv, next((int(a[5:]) for a in sys.argv if a.startswith('size=')), 4096), next((float(a[5:]) for a in sys.argv if a.startswith('much=')), 1.))
