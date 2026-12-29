"""One tiefling's head from its fitted shape: ears, skin raised round the horns, horns, skin sheets, eyes, lashes, brows.
    python3 person.py 0 4     -> /tmp/tf_<n>/ (sheets) and scene_<n>.npz (all but the hair)"""
import sys, os, json, numpy as np, cv2, pickle
from fit import *
from fit import _g
sys.path.insert(0, L.R + 'tools/races')
import hide as HD, figure as FG, parts as PT, wrinkles as WR
from hide import step, noise, cells, blur
from scipy.interpolate import PchipInterpolator, CubicSpline
lin = lambda c: np.where(np.asarray(c) <= .04045, np.asarray(c) / 12.92, ((np.asarray(c, float) + .055) / 1.055) ** 2.4)
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)

# --- what the pictures say, enlarged crops ref<n>.png (three times the sheet; the side view starts at 813) ---
# horns: middle line (front column, front row, side column, side row) and width, root to tip
HORNS = {
    0: dict(line=[(628, 392, 1190, 340), (697, 320, 1275, 268), (742, 238, 1402, 190), (717, 175, 1468, 125), (704, 130, 1512, 83), (733, 104, 1550, 66), (771, 98, 1589, 64)], width=[112, 112, 92, 66, 45, 26, 3], rings=11, tone=(.36, .29, .285)),
    4: dict(line=[(395, 385, 1118, 340), (322, 297, 1212, 262), (245, 250, 1330, 228), (165, 300, 1440, 268), (113, 385, 1505, 350), (113, 480, 1508, 445), (143, 552, 1462, 524), (180, 585, 1412, 538), (206, 578, 1384, 502)], width=[108, 122, 122, 122, 112, 96, 74, 52, 14], rings=24, tone=(.37, .31, .30)),
}
# ears, front crop (column, row) of tip, lobe, upper root, and SIDE's five
EARS = {0: dict(e_tip=(779, 521), e_lobe=(688, 682), e_root=(692, 560)), 4: dict(e_tip=(227, 485), e_lobe=(326, 665), e_root=(318, 545))}
LOOK = {
    0: dict(skin=(.60, .275, .23), lip=(.60, .275, .25), iris=(.62, .33, .05), beard=.42, brow=(.005, .0038, .0034), age=.55, freck=0., hair=(.018, .015, .014)),
    4: dict(skin=(.60, .385, .43), lip=(.56, .265, .30), iris=(.40, .42, .46), beard=0., brow=(.008, .0052, .0045), age=.30, freck=0., hair=(.028, .019, .016)),
}
X0 = lambda n: int(n * 2172 / 8)


def f3(pc, n, a): return pc.x(X0(n) + a[0] / 3), pc.z(a[1] / 3)
def s3(pc, n, a): return pc.y(X0(n) + (a[2] - 813) / 3), pc.zs(362 + a[3] / 3)


def hornline(n):
    "in metres, on the body's left (+x)"
    pc = Pic(n); P = []
    for a in HORNS[n]['line']: x, z = f3(pc, n, a); y, zz = s3(pc, n, a); P.append([abs(x), y, .65 * z + .35 * zz])
    P[0] = [P[0][0] - .010, P[0][1] - .005, P[0][2]]; P[1] = [P[1][0] - .004, P[1][1] - .002, P[1][2]]
    return np.array(P), np.array(HORNS[n]['width']) / 3 * pc.s / 2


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
    d = (Q_ - P); d = d + d[MIRA] * [-1, 1, 1] * (~left)[:, None]; return P + d


class Horn:
    def __init__(o, n):
        p, r = hornline(n); back = unit(unit(p[0] - p[1]) * .5 - unit(p[0] - [0, -.045, p[0][2] - .02])); p = np.r_[[p[0] + back * .034, p[0] + back * .016], p]; r = np.r_[r[0] * .96, r[0], r]; l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]; o.len = l[-1]; o.cs = CubicSpline(l / l[-1], p); o.r = PchipInterpolator(l / l[-1], r); o.n = n
    def root(o, P):
        "where it leaves the skin: the first place of its line outside the head"
        q = P[:S]; n = Q.normals(q); t = np.linspace(0, .5, 300); x = o.cs(t); tr = cKDTree(q); d, i = tr.query(x); out = ((x - q[i]) * n[i]).sum(1); k = np.nonzero(out < 0)[0]; return t[k[-1]] if len(k) else 0.


def raised(P, hn):
    "the skin swells towards the horn and climbs a little up its sides"
    P = P.copy(); q = P[:S]; n = Q.normals(q); t0 = hn.root(P); o = hn.cs(t0 + .01); ax = unit(hn.cs(t0 + .06) - hn.cs(max(t0 - .02, 0))); r = float(hn.r(t0)); D = np.zeros((S, 3))
    line = hn.cs(np.linspace(.09, 1, 120)); rl = hn.r(np.linspace(.09, 1, 120)); dl, il = cKDTree(line).query(q * [1, 1, 1] * np.where(q[:, :1] < 0, [-1, 1, 1], [1, 1, 1])); gap = np.maximum(dl - rl[il], 0)
    for sg in (1, -1):
        f = np.array([sg, 1, 1]); v = q - o * f; a = ax * f; h = v @ a; rad = np.linalg.norm(v - h[:, None] * a, axis=1); near = (np.linalg.norm(v, axis=1) < 5 * r) * (q[:, 0] * sg > 0)
        up = .27 * r * np.exp(-(gap / (.40 * r)) ** 1.4); D += (.35 * a + .75 * n) * (up * near)[:, None]
    P[:S] += L.H.smooth(D, 2); hn.t0 = t0; hn.o, hn.ax, hn.rr = o, ax, r; return P


def horn_mesh(hn, seed, side, rows=520, around=128):
    "ringed bark: swellings with a pale worn rim each, long fibres, pits; the root wears skin"
    h = HORNS[hn.n]; rng = np.random.default_rng(seed); t = np.linspace(.02, 1, rows); u = (t - hn.t0) / (1 - hn.t0)
    line = hn.cs(t); a = np.linspace(0, 2 * np.pi, around, endpoint=False); T = unit(np.gradient(line, axis=0)); s = np.zeros_like(line); s[0] = unit(np.cross(T[0], [0, 1, 0]))
    for i in range(1, rows): s[i] = unit(s[i - 1] - T[i] * (s[i - 1] @ T[i]))
    b = np.cross(T, s); N = h['rings']; edges = np.cumsum(rng.uniform(.6, 1.4, N) * np.linspace(1.25, .75, N)); edges = edges / edges[-1] * .93; edges = np.r_[-.6, -np.cumsum(rng.uniform(.6, 1.2, 5) * edges[0])[::-1], 0, edges]; N = len(edges) - 1
    A, U = np.meshgrid(a, u); tilt = .010 * np.sin(A + rng.uniform(0, 6)) + .006 * np.sin(2 * A + rng.uniform(0, 6)) + .004 * np.sin(5 * A + 9 * U); V = np.clip(U + tilt, -.59, 1)
    k = np.clip(np.searchsorted(edges, V.ravel(), 'right') - 1, 0, N).reshape(V.shape); lo = edges[k]; hi = np.r_[edges, 1.02][k + 1]; x = (V - lo) / (hi - lo)
    amp = np.r_[rng.uniform(.6, 1.3, N + 1)][k] * (1 - PT.step(.70, .97, U)); bulge = amp * (.055 * np.sin(np.pi * np.clip(x, 0, 1)) ** .7 - .045 * np.exp(-(np.minimum(x, 1 - x) / .06) ** 2) + .040 * np.exp(-((x - .90) / .055) ** 2))
    p0 = np.stack([np.cos(A) * .02 * np.linspace(1, .6, rows)[:, None], np.sin(A) * .02 * np.linspace(1, .6, rows)[:, None], U * hn.len], -1).reshape(-1, 3)
    n_ = lambda c, sd, o=1, m=(1, 1, 1): noise(p0 * np.array(m), c, sd + seed * 17 + side, o).reshape(A.shape)
    fib = n_(.0022, 3, 3, (1, 1, .10)); fib2 = n_(.0010, 5, 2, (1, 1, .16)); pit = n_(.0035, 7, 3); big = n_(.012, 9, 2); crk = np.exp(-(np.abs(n_(.006, 11, 2, (1, 1, .35))) / .06) ** 2)
    skin = 1 - PT.step(-.06, .05, U + .035 * big + .03 * fib)
    rough = (.020 * fib + .008 * fib2 + .014 * pit + .030 * big - .020 * crk * (U < .8)) * (1 - .65 * skin) * (1 - .55 * PT.step(.75, .95, U))
    r = hn.r(t)[:, None] * (1 + bulge * (1 - .25 * skin) + rough); r *= 1 + .10 * np.exp(-(np.angle(np.exp(1j * (A - np.pi / 2))) / .5) ** 2) * (1 - PT.step(.6, 1, U)); r[-1] *= .3
    p = line[:, None] + (np.cos(A) * r)[..., None] * s[:, None] + (np.sin(A) * r)[..., None] * b[:, None]
    base = lin(h['tone']); cav = np.clip(bulge / .05, -1, 1); rim = np.exp(-((x - .90) / .06) ** 2) * amp
    c = base * (1 + .30 * cav + .30 * fib + .18 * pit + .22 * big)[..., None]; c = c + (lin((.70, .62, .60)) - c) * np.clip(.72 * rim * (.6 + .6 * n_(.004, 21, 2)) + .16 * np.clip(fib2, 0, 1), 0, .8)[..., None]
    c = c + (lin((.13, .095, .10)) - c) * np.clip(.40 * np.exp(-(np.minimum(x, 1 - x) / .05) ** 2) * amp + .45 * crk * (U < .8) + .40 * PT.step(.72, 1., U), 0, .85)[..., None]
    sk = lin(np.array(LOOK[hn.n]['skin']) * [.62, .55, .60]); c = c + (sk - c) * (.50 * skin * (1 - .5 * np.clip(crk + .5 * np.clip(-fib, 0, 1), 0, 1)))[..., None]
    F = [(i * around + j, i * around + (j + 1) % around, (i + 1) * around + (j + 1) % around, (i + 1) * around + j) for i in range(rows - 1) for j in range(around)]
    p = p.reshape(-1, 3) * [side, 1, 1]; F = F if side < 0 else [f[::-1] for f in F]; F = [f[::-1] for f in F]
    return dict(mat='horn', p=p, faces=F, col=np.clip(c, .002, 1).reshape(-1, 3), rough=.46, coat=.10, grain=1500)


# ---------------------------------------------------------------- skin
RING = {}
class Tex:
    def __init__(o, s, P):
        q = P[:S]; n = Q.normals(q); on = lambda v: np.einsum('tk,tk...->t...', s.share, v[s.corner]); o.p = on(q).astype('f4'); o.n = unit(on(n))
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


def skin(s, P, n, hn, d, st):
    "colour, roughness and fine relief of the head, by where each texel lies"
    k = LOOK[n]; f = Tex(s, P); q = s.q; N = len(q); c = lambda *v: np.array(v, 'f4'); men = n in MAN; u, v = s.at[:, 0], 1 - s.at[:, 1]
    rel = cv2.imread(L.R + 'assets/people_skin/relief.png', cv2.IMREAD_UNCHANGED)[..., 0].astype('f4') / 255; X = ((u - .70) / .26 * 2048 - .5).astype('f4'); Y = (abs(v - .5166) / .26 * 2048 - .5).astype('f4'); on = (X > 2) & (X < 2045) & (Y >= -1) & (Y < 1200) & (s.p[:, 2] > .60) & (s.on_head > .5)
    re = np.full(N, .5, 'f4'); X1 = np.where(on, X, 0); re_ = np.zeros(N, 'f4')
    for a in range(0, N, 32000 * 32): b = min(N, a + 32000 * 32); m = b - a; w = 1024; pad = (-m) % w; xx = np.r_[X1[a:b], np.zeros(pad, 'f4')].reshape(-1, w); yy = np.r_[np.clip(Y[a:b], 0, 2046), np.zeros(pad, 'f4')].reshape(-1, w); re_[a:b] = cv2.remap(rel, xx, yy, cv2.INTER_CUBIC).ravel()[:m]
    re = np.where(on, re_, .5); eyeball = np.exp(-(((q[:, 0].__abs__() - 3.1) / 1.0) ** 2 + ((q[:, 2] + .1) / .45) ** 2) ** 2) ; re = .5 + (re - .5) * (1 - eyeball)
    near = lambda pts, w: np.exp(-(s.near(pts) / w) ** 2)
    h_, ez = measures(P, n); xy = np.c_[abs(f.p[:, 0]) * 1300, (ez - f.p[:, 2]) * 1300]; face = np.clip((-f.n[:, 1] - .05) / .3, 0, 1) * (s.on_head > .3) * (s.ears < .5) * (f.p[:, 1] < P[IDS['e_root'], 1] - .015)
    lip = blur(s, s.lips, .0007)
    fam = WR.families(h_, men); calm = (1 - mm_(P, f, [IDS['wing']], .016)) * (1 if men else step(4, 1, q[:, 2])); wr = calm * WR.depth(xy, fam, face * (1 - lip) * (1 - eyeball), s.p, noise) * (.55 + .5 * k['age'])
    neckl = WR.depth(xy, WR.neck(h_), np.clip((-f.n[:, 1]) / .3, 0, 1) * (f.p[:, 2] < P[IDS['chin'], 2] - .02), s.p, noise) * .55
    # pores where the scan has none: neck, scalp, ears, body
    por, own = cells(s, .00115, 3); po2, _ = cells(s, .0021, 5); off = np.where(on, 1 - np.clip(abs(re - .5) * 0 + 1, 0, 1), 1.); off = np.where(on & (Y < 700), .75, 1.)
    fine = -.000045 * step(.35, 0, por) * off - .00005 * step(.30, 0, po2) * off + .00007 * noise(s.p, .0045, 6, 3)
    mm = lambda pts, w: near(pts, w)
    h = (re - .5) * .00032 + wr * (.42 if men else .20) + neckl * .6 + fine
    # --- colour
    sk = c(*k['skin']); C = np.tile(sk, (N, 1)); mix = lambda C, t, a: C + (np.asarray(t, 'f4') - C) * np.clip(a, 0, 1)[:, None]
    red = sk * c(1.10, .80, .82); deep = sk * c(.72, .60, .66); pale = np.minimum(sk * 1.13 + .03, 1); cool = sk * c(.86, .97, 1.08)
    cl = .5 + .5 * noise(s.p, .028, 15, 4, .6); cl2 = .5 + .5 * noise(s.p, .007, 16, 4, .6); cl3 = .5 + .5 * noise(s.p, .0022, 17, 2)
    C = mix(C, pale, .20 * step(.45, .95, cl) + .10 * step(.6, 1, cl2)); C = mix(C, deep, .16 * step(.5, .98, 1 - cl) + .10 * step(.62, 1, 1 - cl2) + .06 * step(.7, 1, cl3))
    nose = mm([(0, -2.4, -3.0), (.9, -1.5, -3.4)], 1.0); chk = mm([(3.6, .6, -2.9), (5.0, 2.2, -2.7)], 1.7)
    C = mix(C, red, .34 * nose + .32 * chk * (.6 + .6 * cl2) + .5 * s.ears + .25 * mm([(0, -1, -9.6), (1.4, -.4, -9.6)], 1.3)); C = mix(C, pale, .28 * mm([(0, -.8, 3.4), (2.6, -.2, 3.6)], 2.0) + .20 * mm([(0, -2.0, -1.2), (0, -1.6, .2)], .5))
    under = mm([(1.7, .1, -.9), (3.2, -.1, -1.35), (4.5, 1.1, -.9)], .62); lidm = mm([(1.6, .3, .35), (3.1, 0., .85), (4.6, 1.3, .55)], .55); C = mix(C, deep * c(1.02, .92, 1.10), .42 * under + .45 * lidm); C = mix(C, deep, .30 * mm([(1.25, .2, .3), (1.35, .3, -1.)], .5) + .22 * mm([(5.6, 4.4, -5.0), (6., 6., -6.5)], 1.8))
    C = mix(C, cool, .22 * mm([(1.6, 0, -5.4), (3.0, 1., -7.8), (1.2, -.2, -9.2)], 1.6))
    fr, fo = cells(s, .0042, 33); 
    if k['freck']: C = mix(C, sk * c(.55, .42, .36), .75 * k['freck'] * step(.42, .60, fr) * 0 + .7 * k['freck'] * step(.30, .16, 1 - fr) * chk)
    # moles, a few
    rng = np.random.default_rng(40 + n); 
    for _ in range(5): a = np.array([rng.uniform(-6, 6), 0, rng.uniform(-9, 5)]); j = ((q[:, 0] - a[0]) ** 2 + (q[:, 2] - a[2]) ** 2) ** .5; rr = rng.uniform(.05, .09); C = mix(C, sk * c(.42, .34, .36), .7 * np.exp(-(j / rr) ** 4) * face)
    # stubble: dark roots under the skin and a cold shade
    if k['beard']:
        bd = np.clip(mm([(0, -1., -5.1), (1.8, -.4, -5.4), (3.2, .9, -6.6), (3.4, 1.2, -8.6), (5.2, 4., -8.6), (6.2, 6.5, -6.2), (6.4, 7.2, -4.2)], 1.05) + mm([(0, -.6, -8.4), (0, -.7, -10.4), (2.4, .4, -10.2), (3., 2.2, -11.5)], 1.7) * .6, 0, 1) * (1 - lip) * (s.ears < .5) * step(-12.5, -9.5, q[:, 2]) * (.75 + .25 * noise(s.p, .012, 77, 2)); bd = blur(s, bd, .004); dot, _ = cells(s, .00095, 71); C = mix(C, sk * c(.62, .70, .78), .42 * k['beard'] * bd * (.7 + .5 * cl2)); C = mix(C, c(.10, .07, .07), .75 * k['beard'] * bd * step(.30, .10, dot) * step(.2, .5, cl3))
    # lips: own colour, deeper to the seam and at the edge, paler on the full of the lower one, creased
    m_ = landmarks(P, n); U_, Lo = [78, 191, 80, 81, 82, 13, 312, 311, 310, 415, 308], [78, 95, 88, 178, 87, 14, 317, 402, 318, 324, 308]; seam = np.interp(f.p[:, 0], m_[U_, 0], (m_[U_, 2] + m_[Lo, 2]) / 2); ds = np.abs(f.p[:, 2] - seam); low = f.p[:, 2] < seam; L_ = c(*k['lip']); C = mix(C, np.where(low[:, None], L_ * 1.12 + .015, L_ * .92), .92 * step(.12, .75, lip)); C = mix(C, L_ * .42, .85 * np.exp(-(ds / .0010) ** 2) * step(.3, .8, lip)); lc = np.clip((.5 - re) * 6, 0, 1); C = mix(C, L_ * .72, .5 * lc * lip); C = mix(C, pale, .30 * np.exp(-((lip - .10) / .10) ** 2) * face * (lip > .01) * (~low))
    lr = np.concatenate([CubicSpline(np.linspace(0, 1, 9), e)(np.linspace(0, 1, 60)) for r_ in lidring(P, n) for e in r_[:1]]); C = mix(C, sk * c(.22, .15, .16), (.55 if men else .8) * np.exp(-(cKDTree(lr).query(f.p)[0] / .0013) ** 2))
    # nostrils and the corner of the eye
    C = mix(C, deep * .25, .95 * step(-.35, -.75, f.n[:, 2]) * mm([(.75, -1.2, -3.9)], .62)); 
    # round the horns: dark, purple, veined, running out in fingers
    for sg in (1, -1):
        g = np.array([sg, 1, 1]); w = f.p - hn.o * g; a = hn.ax * g; hh = w @ a; rad = np.linalg.norm(w - hh[:, None] * a, axis=1); e = (rad / hn.rr - 1) + .22 * noise(s.p, .010, 51, 3) + .10 * noise(s.p, .003, 52, 2); on_ = np.linalg.norm(w, axis=1) < 5 * hn.rr; tl = np.linspace(.09, 1, 150); lp = hn.cs(tl) * g; dl, il = cKDTree(lp).query(f.p[on_]); e = np.full(N, 9., 'f4'); e[on_] = (dl / hn.r(tl)[il] - 1) * hn.r(tl)[il] / hn.rr; e += .22 * noise(s.p, .010, 51, 3) + .10 * noise(s.p, .003, 52, 2)
        C = mix(C, sk * c(.50, .42, .50), .85 * step(.62, .02, e) * on_); C = mix(C, sk * c(.80, .70, .80), .5 * step(1.5, .4, e) * on_); h += .00022 * noise(s.p, .0022, 53, 3) * step(.8, 0, e) * on_ - .0004 * step(.35, 0, abs(noise(s.p, .007, 54, 2))) * step(.7, 0, e) * on_
    cav = np.clip((h - blur(s, h, .0022)) / .00022, -1, 1); C = C * (1 + .13 * np.minimum(cav, 0) + .05 * np.maximum(cav, 0))[:, None]
    lum = 1 + .06 * noise(s.p, .0013, 19, 2); C = C * lum[:, None]
    if 'scalp' in k or 1:    # hair roots
        az = np.abs(np.arctan2(q[:, 0], -(q[:, 1] - 8))); hl = 6.8 - 1.0 * np.exp(-((np.abs(q[:, 0]) - 0) / 1.6) ** 2) * (n not in MAN); sc = step(-.4, 1.0, q[:, 2] - np.interp(np.abs(q[:, 0]) + np.clip(q[:, 1], 0, 20) * .55, [0, 3, 6, 8, 9.5, 11, 14], [hl.max(), 7.2, 6.6, 4.6, .5, 1., -4]) + .5 * noise(s.p, .006, 61, 2)) * (s.ears < .3) * (s.on_head > .5) * (q[:, 2] > -9); C = mix(C, np.array(k['hair']) ** .45, .80 * sc * (.75 + .35 * cl3))
    rough = np.clip(.51 - .10 * nose - .06 * chk - .05 * mm([(0, -.8, 3.4), (2.6, -.2, 3.6)], 2.0) - .13 * lip + .05 * cl2 + .10 * under * 0 - .05 * cav, .25, .8)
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
    q = P[EYE[sd]]; c = (q.max(0) + q.min(0)) / 2; m = (ring[sd][0][4] + ring[sd][1][4]) / 2; c[2] = m[2] + .0004; c[0] = .5 * c[0] + .5 * (ring[sd][0][0][0] + ring[sd][0][-1][0]) / 2; return c, np.ptp(q[:, 0]) / 2, np.concatenate(ring[sd])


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
    D[:, 1] -= (.0013 if men else .0014) * g((m[[37, 0, 267]] + m[[82, 13, 312]]) / 2, .0032) + (.0016 if men else .0015) * g((m[[84, 17, 314, 181, 405]] + m[[87, 14, 317, 178, 402]]) / 2, .0036); D[:, 2] += (.0016 if men else .0028) * g(m[[61, 291]], .0065); P = P.copy(); P[:S] += D; return P


def carved(P, n):
    "the pictures' cheekbones, hollow cheeks and jaw line, which landmarks can't see"
    m = landmarks(P, n); q = P[:S]; nn = Q.normals(q); D = np.zeros(S); k = 1. if n in MAN else .55; g = lambda p, r: np.exp(-(((q * np.where(q[:, :1] < 0, [-1, 1, 1], [1, 1, 1]) - p) / np.array(r)) ** 2).sum(1)); at = lambda *i: np.mean([m[j] * [np.sign(m[j, 0]), 1, 1] for j in i], 0)
    D -= .0036 * k * g((at(205, 425) * .45 + at(215, 435) * .55), (.013, .020, .017)); D += .0020 * k * g(at(117, 346, 123, 352), (.014, .018, .008)); ch = P[IDS['chin']]; jaw = at(172, 397); D += .0022 * k * g(jaw, (.012, .022, .010)); D -= .0045 * k * g(jaw - [.004, -.004, .024], (.022, .026, .013)); D += .0012 * k * g(at(105, 334, 107, 336) - [0, 0, .003], (.018, .012, .005))
    P = P.copy(); P[:S] += L.H.smooth(nn * D[:, None], 1); return P


def uneven(P, n, much=1.):
    import mh_uneven as U; W = U.roll(200 + n); f = f'{T}uneven_{"m" if n in MAN else "f"}.pkl'
    if not os.path.exists(f): pickle.dump(U.shapes(L.H, 'm' if n in MAN else 'f'), open(f, 'wb'))
    Sh = pickle.load(open(f, 'rb')); d = sum(Sh[k] * w for k, w in W.items()) * much; print('uneven', {k: round(float(v), 2) for k, v in W.items()}, 'most mm', (np.linalg.norm(d[:S], axis=1).max() * 1000).round(1)); return P + d


def eyes(P, n, ring):
    k = LOOK[n]; out = []
    for sd, e in enumerate(EYE):
        c, R, w = eyeplace(P, ring, sd); m = (w.max(0) + w.min(0)) / 2; sg = 1 if sd == 0 else -1
        U, V = 300, 256; a1 = np.linspace(0, np.pi, U); a1 = np.pi * (a1 / np.pi) ** 1.5; A, H = np.meshgrid(a1, np.linspace(0, 2 * np.pi, V, endpoint=False), indexing='ij'); H = H + 0; ta = .015 * sg
        g = np.stack([np.sin(A) * np.cos(H), -np.cos(A), np.sin(A) * np.sin(H)], -1); g = g @ L.axis((0, 0, 1), np.degrees(ta)).T; rng = np.random.default_rng(6 + sd)
        ia, pa = .415, .145; p = c + g * R * (1 - .045 * np.exp(-(A / (ia * .75)) ** 4))[..., None]     # iris lies a little back, the clear shell stands before it
        pt = np.stack([np.cos(H) * A / ia, np.sin(H) * A / ia, 0 * A], -1); r_ = A / ia; ray = lambda f_, sd_: noise(np.stack([np.cos(H) * f_, np.sin(H) * f_, r_ * .5], -1).reshape(-1, 3), 1., sd_, 3).reshape(A.shape)
        fib = ray(17, 3 + sd) * .6 + ray(34, 5 + sd) * .5; ir = np.array(k['iris']); ct = np.exp(-((r_ - .45 - .05 * ray(6, 8)) / .11) ** 2); 
        I = ir * (.62 + .55 * np.clip(fib, -.8, 1.2))[..., None]; I = I + (np.minimum(ir * 1.9 + .06, 1) - I) * (.55 * ct)[..., None]; I = I * (1 - .82 * PT.step(.80, 1.02, r_))[..., None] * (.80 + .3 * PT.step(.95, .5, r_))[..., None]; I = I * (.55 + .45 * PT.step(.30, .40, r_))[..., None]
        ve = np.exp(-(np.abs(noise((g * .012).reshape(-1, 3), .0042, 31 + sd, 3).reshape(A.shape)) / .045) ** 2) * PT.step(.6, 1.0, A) ; W = np.array([.66, .585, .545]) * (1 - .10 * PT.step(.7, 1.3, A))[..., None]; W = W + (np.array([.50, .16, .13]) - W) * (.42 * ve)[..., None]; W = W + (np.array([.55, .27, .24]) - W) * (.55 * PT.step(.75, 1.25, A) * PT.step(.2, 1., -np.cos(H) * sg * 1.0))[..., None]
        t = PT.step(ia - .035, ia + .045, A)[..., None]; col = I * (1 - t) + W * t; col = col * PT.step(pa - .015, pa + .02, A + .008 * ray(9, 12))[..., None] + .002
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
        for up, cnt, ln, wd in ((1, 210 if not men else 170, .0098 if not men else .0072, 8e-5), (0, 90 if not men else 80, .0050 if not men else .0042, 4.6e-5)):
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
        A = np.array([[pc.x(lm[j, 0]), pc.z(lm[j, 1])] for j in up]); B = np.array([[pc.x(lm[j, 0]), pc.z(lm[j, 1])] for j in lo]); B[-1] = A[-1] = (A[-1] + B[-1]) / 2; dx = (A[-1] - A[-2]) * .28; A[-1] += dx; B[-1] += dx
        t5 = np.linspace(0, 1, 5); B = B - (A - B) * (.30 if men else .05) * np.array([1, 1, 1, .7, 0])[:, None]; fa, fb = PchipInterpolator(t5, A), PchipInterpolator(t5, B); cnt = 950 if men else 720; t = rng.beta(1.05, 1.25, cnt * 2); v = rng.random(cnt * 2); keep = rng.random(cnt * 2) < np.clip(t / .10, .25, 1) * (1 - .25 * abs(v - .5) * 2); t, v = t[keep][:cnt], v[keep][:cnt]
        v = .04 + .92 * v; xz = fa(t) * v[:, None] + fb(t) * (1 - v[:, None]); al = unit(np.c_[(fa(np.minimum(t + .03, 1)) + fb(np.minimum(t + .03, 1)) - fa(np.maximum(t - .03, 0)) - fb(np.maximum(t - .03, 0)))]); pr = np.c_[-al[:, 1], al[:, 0]] * sg
        lean = np.where(v < .55, 1.15 - 1.1 * PT.step(.0, .45, t), .55 - 1.05 * PT.step(.0, .5, t)) + rng.normal(0, .14, len(t)); d2 = unit(al + pr * lean[:, None]); ln = (.0088 if men else .0074) * rng.uniform(.65, 1.15, len(t)) * (1 - .35 * t) * np.clip(.55 + t * 3, 0, 1); K = 9; a = np.linspace(0, 1, K); bend = -.30 * pr
        pts = xz[:, None] + (d2[:, None] * a[None, :, None] + bend[:, None] * (a ** 2)[None, :, None] * (v > .5)[:, None, None]) * ln[:, None, None]; p3, nn = onskin(P, pts.reshape(-1, 2)); lift = (.00035 + .0010 * np.sin(a * np.pi * .85))[None].repeat(len(t), 0).ravel(); O.append((p3 + nn * lift[:, None]).reshape(len(t), K, 3)); R.append(np.linspace(1, .25, K)[None] * rng.uniform(4.2e-5, 6.2e-5, (len(t), 1)))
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
            t = np.clip((abs(e[:, 0]) - abs(b[0])) / (abs(a[0]) - abs(b[0])), 0, 1); h = (.0055 if men else .0060) * np.sin(np.pi * t ** .86) ** .70 if up else -(.0030 if men else .0033) * np.sin(np.pi * t ** 1.2) ** .8
            g = e.copy(); g[:, 2] = b[2] + (a[2] - b[2]) * t + h; v = g - c; r = R + .0012; hyp = np.hypot(v[:, 0], v[:, 2]); ok = hyp < r * .85; g[ok, 1] = c[1] - np.sqrt(r * r - hyp[ok] ** 2); A.append(e); G.append(g - e)
        A, G = np.concatenate(A), np.concatenate(G); d, i = cKDTree(A).query(q, k=4); w = 1 / (d + 2e-4) ** 2; w /= w.sum(1, keepdims=True); D += (G[i] * w[..., None]).sum(1) * np.exp(-(d[:, 0] / .0042) ** 2)[:, None]
    P = P.copy(); P[:S] += D; return P


def build(n, tex=True, size=4096):
    import time; t0 = time.time(); P = ears(np.load(f'{T}face_{n}.npy'), n); hn = Horn(n); P = raised(carved(P, n), hn)
    for _ in range(2): P = opened(P, n)
    P = shut(shut(uneven(lipped(P, n), n))); ring = lidring(P, n); P = draped(P, ring); st = FG.Stand(n); P = st.body(P); s = HD.sheet(size); HD.texel(s) if 0 else None
    if not hasattr(s, 'texel'): im = np.full((s.size, s.size, 3), np.nan, 'f4'); im[s.have] = s.p; s.texel = float(np.nanmedian(np.linalg.norm(im[2000:2400, 1:] - im[2000:2400, :-1], axis=2)))
    d = f'/tmp/tf_{n}'; f = skin(s, P, n, hn, d, st) if tex else Tex(s, P); print('skin', round(time.time() - t0)); ring = lidring(P, n); prt = eyes(P, n, ring) + [horn_mesh(hn, 1 + n, 1), horn_mesh(hn, 1 + n, -1)] + FG.tail(st, P, LOOK[n]['skin'], n)
    D = dict(p=P[:S], faces=F, uv=np.asarray(L.H.uv)[L.H.uv_faces].reshape(-1, 4, 2), parts=len(prt)); 
    for i, q in enumerate(prt): D[f'part{i}'] = np.array(q, object)
    for i, (H, r, col, kind) in enumerate([(*lashes(P, n, ring), (.012, .009, .008), 0), (*brows(P, n), LOOK[n]['brow'], 0), (*fuzz(s, f), (.75, .62, .58), 0)]): D[f'hair{i}'] = H.astype('f4'); D[f'hairr{i}'] = r.astype('f4'); D[f'haircol{i}'] = np.array(col)
    np.savez(f'{T}scene_{n}.npz', **D); np.save(f'{T}head_{n}.npy', P); pickle.dump(dict(o=hn.o, ax=hn.ax, r=hn.rr, t0=hn.t0, line=hn.cs(np.linspace(hn.t0, 1, 80)), rad=hn.r(np.linspace(hn.t0, 1, 80))), open(f'{T}horn_{n}.pkl', 'wb')); print(n, 'built', round(time.time() - t0))


if __name__ == '__main__':
    for n in map(int, [a for a in sys.argv[1:] if a.isdigit()]): build(n, 'notex' not in sys.argv)
