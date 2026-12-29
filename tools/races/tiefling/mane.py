"""Hair of the first two: loose black curls, and a high bun with a thick plait over the shoulder.
    python3 mane.py 0 4   -> hair_<n>.npz       (needs person.py's head_<n>.npy and horn_<n>.pkl)
braid() is the orc women's (tools/races/orc/hairf.py)."""
import sys, pickle, numpy as np
from fit import *
from scipy.interpolate import CubicSpline
HAIRLINE = {0: 372, 4: 358, 1: 345, 2: 366, 3: 335, 5: 352, 6: 350, 7: 366}
from fiend import HAIRLINE as _HL; HAIRLINE.update(_HL)
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)
sm = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
X0 = lambda n: int(n % 8 * 2172 / 8)


class Skull:
    def __init__(o, n):
        o.n, o.pc = n, Pic(n); P = np.load(f'{T}head_{n}.npy'); o.P = P; o.q = q = P[:S]; o.nv = Q.normals(q); h = pickle.load(open(f'{T}horn_{n}.pkl', 'rb')); o.horn = h
        o.eye = np.mean([P[e][:, 2].mean() for e in EYE]); root = P[IDS['e_root']]; o.c = np.array([0, root[1] - .002, o.eye + .022]); ear = earpart(P); o.ear = ear
        F_ = np.concatenate([F[:, [0, 1, 2]], F[:, [0, 2, 3]]]); F_ = F_[(q[F_][:, :, 2] > o.eye - .16).all(1) & ~ear[F_].any(1)]; d = unit(q[F_].mean(1) - o.c); a, e = np.degrees(np.arctan2(abs(d[:, 0]), -d[:, 1])), np.degrees(np.arcsin(d[:, 2])); near = ((o.nv[F_].mean(1) * d).sum(1) > .15); F_ = F_[near]
        o.T = F_; k = q[F_]; o.area = np.linalg.norm(np.cross(k[:, 1] - k[:, 0], k[:, 2] - k[:, 0]), axis=1); ok = np.nonzero((q[:, 2] > o.eye - .30) & (abs(q[:, 0]) < .2))[0]; o.tree = cKDTree(q[ok]); o.sp, o.sn = q[ok], o.nv[ok]
        v = np.unique(F_); v = v[np.linalg.norm(q[v] - o.c, axis=1) > .05]; o.dirs = unit(q[v] - o.c); o.rad = np.linalg.norm(q[v] - o.c, axis=1); o.dt = cKDTree(o.dirs)
        o.c, o.HL = hairline(P, o.pc, HAIRLINE[n], n); o.a0 = o.HL[1, 0]
    def at(o, d, lift=0.):
        d = unit(np.asarray(d, float)); g, k = o.dt.query(d, k=6); w = 1 / (g + .02) ** 2; return o.c + d * (((o.rad[k] * w).sum(-1) / w.sum(-1)) + lift)[..., None]
    def frame(o, p): d = unit(p - o.c); return np.degrees(np.arctan2(d[..., 0], -d[..., 1])), np.degrees(np.arcsin(np.clip(d[..., 2], -1, 1))), d
    def inside(o, p, soft=2.5): a, e, d = o.frame(p); return np.clip((e - np.interp(abs(a), *o.HL) - 1.5 * np.sin(a * .35) - np.sin(a * .9 + 1) - 1.6 * np.sin(a * .21 + 2)) / soft, 0, 1)
    def roots(o, count, rng, mask=None, soft=2.5):
        i = rng.choice(len(o.T), count * 5, p=o.area / o.area.sum()); u = rng.random((len(i), 2)); u = np.where(u.sum(1, keepdims=True) > 1, 1 - u, u); w = np.c_[1 - u.sum(1), u]; p = np.einsum('ik,ikj->ij', w, o.q[o.T[i]]); n = unit(np.einsum('ik,ikj->ij', w, o.nv[o.T[i]])); m = o.inside(p, soft) ** (2.2 if soft > 12 else 1) * (1 if mask is None else mask(p)); m = m * (o.hornd(p) > .0002); k = np.nonzero(rng.random(len(p)) < m)[0][:count]; return p[k], n[k]
    def hornd(o, p):
        h = o.horn; q = p * [1, 1, 1]; q = np.c_[abs(q[:, 0]), q[:, 1:]]; d, k = cKDTree(h['line']).query(q); return d - h['rad'][k] * 1.05
    def spare(o, H, most=.015, side=.020):
        "strands whose way is barred by a horn are left out"
        return H[np.linalg.norm(o.clear(H, -1.) - H, axis=2).max(1) < np.where(abs(o.frame(H[:, 0])[0]) < 58, most, side)]
    def clear(o, H, gap=.0008):
        "off the skin and out of the horns"
        s = H.shape; p = H.reshape(-1, 3); _, k = o.tree.query(p, k=4); n = unit(o.sn[k].mean(1)); v = p - o.sp[k].mean(1); g = (v * n).sum(1); lo = np.broadcast_to(gap, s[:2]).ravel() if np.ndim(gap) else gap; p = p + (np.maximum(lo - g, 0) * (np.linalg.norm(v, axis=1) < .05))[:, None] * n
        h = o.horn; f = np.where(p[:, 0] < 0, -1., 1.)[:, None] * [1, 0, 0] + [0, 1, 1]; q = p * f; d, k = cKDTree(h['line']).query(q); need = h['rad'][k] * 1.07 + .0010; v = q - h['line'][k]; q = np.where((d < need)[:, None], h['line'][k] + v * (need / np.maximum(d, 1e-6))[:, None], q); return (q * f).reshape(s)


def resample(P, m): l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; return np.stack([np.interp(np.linspace(0, l[-1], m), l, P[:, i]) for i in range(3)], 1)
def smooth(P, n):
    for _ in range(n): P = P.copy(); P[1:-1] = P[1:-1] * .5 + .25 * (P[:-2] + P[2:])
    return P
def relax(H, n):
    for _ in range(n): H = H.copy(); H[:, 1:-1] = H[:, 1:-1] * .5 + .25 * (H[:, :-2] + H[:, 2:])
    return H
def braid(line, nrm, w, rng, count=700, period=None, tail=0., taper=.65, M=150, start=.012):
    n = max(20, int(np.linalg.norm(np.diff(line, axis=0), axis=1).sum() / .002)); P = smooth(resample(line, n), 6); N = unit(smooth(resample(nrm, n), 10)); D = unit(np.gradient(P, axis=0)); N = unit(N - D * (N * D).sum(1, keepdims=True)); B = np.cross(D, N); s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; u = s / s[-1]; period = period or w * 8.2
    W = w * (1 - (1 - taper) * u) * np.clip(s / start, .35, 1); b = rng.integers(0, 3, count); a = 2 * np.pi * s[None] / period + b[:, None] * 2 * np.pi / 3; x = W * np.sin(a); y = .55 * W * np.sin(2 * a); r = np.sqrt(rng.random(count)); th = rng.uniform(0, 6.283, count); rr = .74 * W * r[:, None]; sub = np.round(th / 6.283 * 7) / 7 * 6.283; rr = rr * (.90 + .10 * np.cos((th - sub) * 7))[:, None]; x = x + rr * np.cos(th)[:, None]; y = y + rr * np.sin(th)[:, None] * .9; stray = rng.random(count) < .06; y = y + np.where(stray, .35, 0)[:, None] * W * np.clip(np.sin(u * 40 + th[:, None]), 0, 1)
    if tail: g = np.clip((s - (s[-1] - tail)) / tail, 0, 1); pin = np.exp(-((s - (s[-1] - tail)) / .006) ** 2); bush = np.sin(np.pi * np.clip(g, 0, 1) ** .7) * .75 + .25 * (1 - g); x = np.where(g > 0, (r * np.cos(th))[:, None] * W * 1.1 * bush, x) * (1 - .55 * pin); y = np.where(g > 0, (r * np.sin(th))[:, None] * W * 1.1 * bush, y) * (1 - .55 * pin)
    H = P[None] + B[None] * x[..., None] + N[None] * y[..., None]; H = np.stack([resample(h_, M) for h_ in H]); return H + np.cumsum(rng.normal(0, .00003, H.shape), 1)
def grow(sk, root, nrm, flow, length, rng, M, rise, grav, lift, stiff):
    p = root.copy(); d = unit(flow(p, 0.) + nrm * rise); o = [p]; ds = (length / (M - 1))[:, None]
    for k in range(1, M):
        t = k / (M - 1); d = unit(d * stiff + (1 - stiff) * unit(flow(p, t) + np.array([0, 0, -1.]) * grav * t)); q = p + d * ds; c = lift * np.minimum(k / 4, 1); _, i = sk.tree.query(q, k=4); n = unit(sk.sn[i].mean(1)); v = q - sk.sp[i].mean(1); g = (v * n).sum(1); near = np.linalg.norm(v, axis=1) < .045; q = q + (np.maximum(c - g, 0) * near)[:, None] * n; d = unit(q - p); p = p + d * ds; o.append(p)
    return np.stack(o, 1)
def field(rng, k, amp): W = rng.normal(0, 1, (6, 3)) * k; f = rng.uniform(0, 6.28, 6); return lambda p: np.stack([np.sin(p @ W[2 * i] + f[2 * i]) + np.sin(p @ W[2 * i + 1] + f[2 * i + 1]) for i in range(3)], 1) * amp
def under(sk, rng, count, flow, length): r, n = sk.roots(count, rng); return grow(sk, r, n, flow, length * rng.uniform(.6, 1.2, len(r)), rng, 7, .15, 0, np.full(len(r), .0010), .7)
def width(H, r, rng, tip=.35): return np.linspace(1, tip, H.shape[1])[None] ** .8 * r * rng.uniform(.75, 1.25, (len(H), 1))


def curls(sk, rng, count=62000, nl=460):
    "big loose curls combed back from the forehead: fat locks that turn about their own line, one falling over the brow on her right"
    r, n = sk.roots(nl * 2, rng); keep = np.ones(len(r), bool); tr = cKDTree(r)      # evenly spread
    for i in range(len(r)):
        if keep[i]: j = np.array(tr.query_ball_point(r[i], .0058)); keep[j[j > i]] = False
    r, n = r[keep], n[keep]; nl = len(r); a, e, d = sk.frame(r); W = sk.at(np.array([[.10, .55, .80]]))[0]; wob = field(rng, 34, .30); up = sm(5, 45, e); fr = sm(80, 40, abs(a)) * sm(0, 18, e); side = sm(50, 75, abs(a)) * sm(125, 100, abs(a)) * (1 - up)
    lock = (a < -4) & (a > -26) & (e < sk.a0 + 13)
    def flow(p, t):
        nn = unit(p - sk.c); f = np.array([0, 1., .15]) * fr[:, None] + np.c_[np.sign(p[:, 0]) * .25, np.full(nl, .8), np.full(nl, -.75)] * (1 - fr)[:, None] + wob(r); f = np.where(lock[:, None], np.array([-.25 + .5 * t, -.75 + 1. * t, -.25 - 1.2 * t]), f); return unit(f - nn * (f * nn).sum(1, keepdims=True) * .8)
    Ln = (.070 + .024 * fr + .016 * up - .028 * side) * rng.uniform(.8, 1.15, nl); Ln = np.where(lock, .058 * rng.uniform(.8, 1.1, nl), Ln); M = 72; lift = (.002 + .0075 * rng.random(nl)) * (.30 + .70 * np.clip(up + .4 * (abs(a) > 110), 0, 1)); G = relax(grow(sk, r, n, flow, Ln, rng, M, np.where(lock, .9, 1.0)[:, None], .35, lift, .86), 5)
    u = np.linspace(0, 1, M); T_ = unit(np.gradient(G, axis=1)); ref = unit(G - sk.c); o1 = unit(ref - T_ * (ref * T_).sum(-1, keepdims=True)); o2 = np.cross(T_, o1); per = rng.uniform(.056, .085, nl); ph = rng.uniform(0, 6.28, nl); sg = rng.choice([-1, 1], nl); amp = rng.uniform(.0065, .0105, nl)[:, None] * sm(.08, .7, u)[None] * (1 - .35 * side)[:, None]; an = sg[:, None] * 6.283 * (Ln / per)[:, None] * u ** 1.35 + ph[:, None]; G = G + (np.cos(an) * amp)[..., None] * o1 * .8 + (np.sin(an) * amp)[..., None] * o2 + o1 * (amp * .45)[..., None]
    ok = np.linalg.norm(sk.clear(G, -1.) - G, axis=2).max(1) < .007; ok &= (sk.hornd(r) > .0035); el = np.degrees(np.arcsin(np.clip(unit(G - sk.c)[..., 2], -1, 1))); azz = abs(np.degrees(np.arctan2(G[..., 0], -(G[..., 1] - sk.c[1])))); low = ((el < sk.a0 - 1) & (azz < 50)).any(1); ok &= ~low | lock; G, r, n, Ln = G[ok], r[ok], n[ok], Ln[ok]; G = relax(sk.clear(G, .003), 2); far = np.linalg.norm(np.diff(G, axis=1), axis=2).max(1) > .005; G, r, n = G[~far], r[~far], n[~far]; print('locks', len(r), 'left out', (~ok).sum(), far.sum())
    R, N = sk.roots(count, rng, soft=8); dd, k = cKDTree(r).query(R, k=3); w = 1 / (dd + .001) ** 3; k = k[np.arange(len(R)), (rng.random((len(R), 1)) > np.cumsum(w / w.sum(1, keepdims=True), 1)).sum(1).clip(0, 2)]; near = np.linalg.norm(R - r[k], axis=1) < .016; R, k = R[near], k[near]
    fat = rng.uniform(.0038, .0074, len(r)); off = R - r[k]; b = rng.normal(0, 1, (len(R), 2)); sub = rng.integers(0, 5, len(R)); cen = unit(rng.normal(0, 1, (len(r) * 5, 2))) * .62; b = cen[k * 5 + sub] + unit(b) * rng.random((len(R), 1)) ** .6 * .40; b = b * fat[k][:, None]; join = sm(0, .30, u)[None, :, None]; T2 = unit(np.gradient(G, axis=1)); flat = unit(np.cross(T2, unit(G - sk.c))); p2 = np.cross(T2, flat); shape = (.55 + .45 * np.sin(np.pi * np.clip(u * .9 + .1, 0, 1))) * (1 - .80 * sm(.55, 1, u)); H = G[k] + off[:, None] * (1 - join) + (flat[k] * b[:, None, :1] * 1.35 + p2[k] * b[:, None, 1:] * .75) * join * shape[None, :, None]
    st = rng.random(len(R)) < .02; H = H + np.cumsum(rng.normal(0, .00011, H.shape), 1) * np.where(st, 2.2, .22)[:, None, None]; H = sk.clear(relax(H, 1), .0006); cut = rng.uniform(.88, 1, len(H)); ix = (u[None] * cut[:, None]) * (M - 1); lo = np.minimum(ix.astype(int), M - 2); f = (ix - lo)[..., None]; q = np.arange(len(H))[:, None]; H = H[q, lo] * (1 - f) + H[q, lo + 1] * f
    U = under(sk, rng, 24000, lambda p, t: unit(np.array([0, 1., -.2]) + 0 * p), .016); return [(H, width(H, 6.2e-5, rng)), (U, width(U, 7e-5, rng))]


def side_(sk):
    "places read off the side picture"
    n, pc = sk.n, sk.pc; return lambda a: np.array([0, pc.y(X0(n) + (a[0] - 813) / 3), pc.zs(362 + a[1] / 3)])
def swept(sk, rng, count, tie):
    "all hair drawn back tight to one place"
    td = unit(tie - sk.c)
    r, nn = sk.roots(count, rng, soft=15); a, e, d = sk.frame(r); M = 60; u = np.linspace(0, 1, M); om = np.arccos(np.clip(d @ td, -1, 1))[:, None]; D = (np.sin((1 - u) * om)[..., None] * d[:, None] + np.sin(u * om)[..., None] * td) / np.maximum(np.sin(om), 1e-3)[..., None]; sag = np.array([0, .10, -.35]) * (np.sin(np.pi * u)[None] * sm(20, -20, e)[:, None] * .8)[..., None] + np.array([1., 0, 0]) * (np.sin(np.pi * u ** .7)[None] * (np.clip(a / 26, -1, 1) * sm(75, 40, abs(a)) * .20)[:, None])[..., None]; edge = 1 - sk.inside(r, 20); D = unit(D + sag + rng.normal(0, 1, (len(r), 1, 3)) * (edge * .22)[:, None, None] * (np.sin(np.pi * u) * (1 - u))[None, :, None])
    clump = rng.choice(len(r), 900, replace=False); _, k = cKDTree(r[clump]).query(r); lay = (.25 + .75 * sk.inside(r, 10)) * rng.uniform(.0006, .0062, 900)[k] * .65 + rng.uniform(.0004, .0040, len(r)) * .5; lift = lay[:, None] * sm(0, .30, u)[None] + .0085 * (np.sin(np.pi * np.clip(u * 1.35, 0, 1)) ** .8 * (sm(40, 10, abs(a)) * sk.inside(r, 16) ** .7)[:, None]) + .010 * sm(.70, 1, u)[None] * rng.uniform(.3, 1.2, len(r))[:, None]; H = sk.at(D.reshape(-1, 3), lift.ravel()).reshape(len(r), M, 3); H = H + (H[clump][k] - H) * (.45 * np.sin(np.pi * u) ** .8)[None, :, None] * .8
    ph = rng.uniform(0, 6.28, 900)[k]; side = unit(np.cross(D, np.gradient(D, axis=1))); H = H + side * (.0011 * np.sin(u[None] * 9 + ph[:, None]) * np.sin(np.pi * u)[None])[..., None] + np.cumsum(rng.normal(0, .00004, H.shape), 1); H = sk.clear(sk.spare(relax(H, 2)), .0005); ww = width(H, 6.2e-5, rng, .8); ww *= np.where(sk.inside(H[:, 0], 12) < .9, 1, 0)[:, None] * (np.clip(u / .22, .12, 1) ** .8 - 1)[None] + 1; return td, (H, ww)
def bun(sk, rng, count=42000):
    n, pc = sk.n, sk.pc; sd = side_(sk); tie = sd((1395, 205)); td, H = swept(sk, rng, count, tie); G = [H]
    # the roll: a thick plait wound round the tie, over a full core
    ax = unit(np.array([0, .42, 1.])); e1 = np.array([1., 0, 0]); e2 = np.cross(ax, e1); C = tie + ax * .002 + e2 * .004 * np.sign(e2[1]); t = np.linspace(-.6, 2 * np.pi * 1.55, 220); ra = .030 - .010 * sm(5.2, 9.7, t); line = C + ra[:, None] * (np.cos(t + 2.2)[:, None] * e1 + np.sin(t + 2.2)[:, None] * e2) + ax * (.004 + .020 * sm(4.5, 8.5, t))[:, None]; B = braid(line, (line - C) + ax * .025, .0165, rng, 9000, taper=.9, M=230, period=.105); G.append((B, width(B, 7.5e-5, rng, .9)))
    m = 5000; q = unit(rng.normal(0, 1, (m, 3))); t2 = np.linspace(0, 1.9, 26); a_ = rng.uniform(0, 6.28, m); rr = .031 * rng.random(m) ** .5; core = C + (np.cos(a_[:, None] + t2) * rr[:, None])[..., None] * e1 + (np.sin(a_[:, None] + t2) * rr[:, None])[..., None] * e2 + ax * ((rng.random(m) * .032 - .010) * (1 - .3 * (rr / .036) ** 2))[:, None, None]; G.append((core, width(core, 7e-5, rng, .9)))
    # flyaway loops over the roll
    m = 130; a_ = rng.uniform(0, 6.28, m); w_ = rng.uniform(.5, 1.6, m); t3 = np.linspace(-1, 1, 30); an = a_[:, None] + w_[:, None] * t3 * .5; ro = .045 + rng.uniform(-.004, .007, m)[:, None] * np.cos(t3 * 1.5); fl = C + (np.cos(an) * ro)[..., None] * e1 + (np.sin(an) * ro)[..., None] * e2 + ax * (rng.uniform(0, .026, m)[:, None] + .006 * np.cos(t3 * 1.6))[..., None]; G.append((fl, width(fl, 5e-5, rng, .6)))
    # the plait: out of the roll at the back, down behind the neck and forward over her right shoulder
    fx = lambda c: pc.x(X0(n) + c / 3); pts = np.array([C + [-.012, .030, .006], [-.020, *sd((1555, 262))[1:]], [-.034, *sd((1580, 400))[1:]], [-.048, *sd((1572, 560))[1:]], [fx(332), *sd((1545, 720))[1:]], [fx(325), sd((1535, 0))[1], pc.z(860 / 3)], [fx(312), sd((1530, 0))[1], pc.z(985 / 3)], [fx(306), sd((1540, 0))[1], pc.z(1130 / 3)], [fx(306), sk.P[:S][(abs(sk.P[:S, 0]) < .05) & (abs(sk.P[:S, 2] - (o_z := sk.eye - .27)) < .02)].T[1].max() + .028, o_z] , [fx(318), sk.P[:S][(abs(sk.P[:S, 0]) < .08) & (abs(sk.P[:S, 2] - sk.eye + .36) < .02)][:, 1].max() + .026, sk.eye - .36], [fx(330), sk.P[:S][(abs(sk.P[:S, 0]) < .08) & (abs(sk.P[:S, 2] - sk.eye + .46) < .02)][:, 1].max() + .024, sk.eye - .46]])
    l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))]; ln = CubicSpline(l / l[-1], pts)(np.linspace(0, 1, 200))
    for _ in range(12):
        q = ln[None]; ln = np.r_[ln[:14], sk.clear(q, .0215)[0][14:]]; ln = smooth(ln, 4)
    nr = np.c_[-.7 * np.ones(200), np.linspace(1, -.9, 200), np.zeros(200) + .05]; Bq = braid(ln, nr, .0185, rng, 11000, taper=.62, M=330, period=.105, tail=.05); G.append((Bq, width(Bq, 7.5e-5, rng, .8)))
    # loose locks in front of the ears, short hairs along the edge
    for sg, spec in ((1, [(62, 7, .20, 46), (68, 1, .235, 60), (74, -6, .17, 40), (58, 12, .11, 26)]), (-1, [(64, 5, .185, 50), (70, -2, .215, 44), (75, -8, .14, 36), (57, 12, .10, 24)])):
        for az, el, ln_, c in spec:
            az, el = np.radians(az), np.radians(el + 5); d0 = np.array([sg * np.sin(az) * np.cos(el), -np.cos(az) * np.cos(el), np.sin(el)]); p0 = sk.at(d0[None])[0]; m = 46; t = np.linspace(0, 1, m); ph = rng.uniform(0, 6.28); K = p0 + np.c_[sg * (.006 * sm(0, .15, t) + .016 * t + .0085 * np.sin(t * 9 + ph) * sm(.1, .7, t)), .010 * sm(0, .4, t) + .0065 * np.cos(t * 8 + ph) * sm(.1, .7, t), -ln_ * t]; K = sk.clear(smooth(K, 4)[None], .003)[0]; b = rng.normal(0, 1, (c, 3)); H = K[None] + b[:, None] * (.0011 + .0008 * np.sin(t * 6 + ph) + .0010 * t ** 2)[None, :, None] + np.cumsum(rng.normal(0, .00016, (c, m, 3)), 1); H[:, 0] += rng.normal(0, .0015, (c, 3)); H = sk.clear(relax(H, 3), .0008); G.append((H, width(H, 5.5e-5, rng, .3)))
    r, nn = sk.roots(9000, rng, lambda p: (sk.inside(p, 12) < .5) * 1.); f = field(rng, 60, .4); H = grow(sk, r, nn, lambda p, t: unit(td * .5 + np.array([0, .3, -.35])) + f(r), rng.uniform(.010, .030, len(r)), rng, 14, .5, .5, np.full(len(r), .0012), .85); H = sk.clear(H, .0004); G.append((H, width(H, 3.6e-5, rng, .2)))
    r, nn = sk.roots(7000, rng, lambda p: ((sk.inside(p, 8) > .02) & (sk.inside(p, 8) < .75)) * 1., soft=2.5); a, e, d = sk.frame(r); f = field(rng, 90, .45); H = grow(sk, r, nn, lambda p, t: unit(td + np.c_[np.sign(a) * .35, 0 * a, 0 * a] * (1 - t)) + f(r) * (.4 + t), rng.uniform(.012, .038, len(r)), rng, 18, .25, .15, rng.uniform(.0006, .0030, len(r)), .85); H = sk.clear(H, .0004); G.append((H, width(H, 4.2e-5, rng, .15)))      # short soft hairs along the edge
    U = under(sk, rng, 20000, lambda p, t: np.tile(td, (len(p), 1)), .016); G.append((U, width(U, 8e-5, rng))); return G


# one combing rule, a row of numbers a head: how far apart the locks stand, how long they grow (front, top, side and back), how tight they wave, how thick a lock is, and which way they are combed
CUT = {
    1: dict(gap=.0042, long=(.034, .040, .030), wave=(.017, .023), amp=(.0032, .0046), fat=(.0018, .0030), lift=(.001, .010), way='back', stiff=.80, count=60000),
    2: dict(floor=425, gap=.0056, long=(.066, .070, .056), wave=(.040, .064), amp=(.0040, .0080), fat=(.0032, .0060), lift=(.002, .012), way='fringe', stiff=.86, count=62000),
    3: dict(gap=.0060, long=(.330, .330, .300), wave=(.120, .200), amp=(.0020, .0050), fat=(.0045, .0080), lift=(.001, .008), way='back', stiff=.86, count=60000, face=[(1, 44, .24), (-1, 40, .27), (1, 55, .20), (-1, 57, .22)]),
    5: dict(floor=400, gap=.0056, long=(.085, .090, .062), wave=(.130, .220), amp=(.0010, .0030), fat=(.0034, .0066), lift=(.003, .014), way='across', stiff=.90, count=66000),
    6: dict(level=880, gap=.0060, long=(.300, .300, .220), wave=(.090, .140), amp=(.0030, .0070), fat=(.0045, .0085), lift=(.002, .009), way='part', part=.012, stiff=.86, count=66000),
    7: dict(gap=.0060, long=(.390, .390, .330), wave=(.070, .120), amp=(.0045, .0090), fat=(.0045, .0085), lift=(.002, .010), way='behind', part=0., stiff=.86, count=66000, face=[(1, 50, .27), (-1, 52, .25), (1, 60, .20), (-1, 62, .22)])}


# the hair's outline in the pictures: middle column, top row, (row, half width) from the front, (row, back column) from the side
OUT = {
    1: (512, 165, [(200, 110), (350, 250), (400, 265), (450, 255), (500, 235)], [(200, 1520), (300, 1590), (400, 1625), (500, 1600), (600, 1580), (700, 1550)]),
    2: (527, 155, [(200, 160), (250, 195), (300, 240), (350, 275), (400, 285), (450, 270), (500, 240), (550, 215), (650, 190), (700, 180)], [(200, 1480), (250, 1545), (300, 1590), (400, 1625), (500, 1625), (600, 1600), (700, 1560), (780, 1500)]),
    3: (478, 185, [(200, 90), (250, 190), (300, 230), (350, 270), (400, 280), (500, 288), (600, 275), (700, 290), (800, 325), (1000, 330)], [(200, 1370), (250, 1440), (300, 1500), (400, 1570), (500, 1605), (700, 1620), (900, 1630)]),
    5: (527, 165, [(200, 190), (250, 240), (300, 265), (400, 280), (450, 275), (500, 250), (550, 220), (600, 200)], [(200, 1510), (250, 1570), (300, 1600), (400, 1630), (500, 1600), (600, 1570), (700, 1500), (780, 1480)]),
    6: (478, 230, [(250, 90), (300, 170), (400, 235), (500, 270), (600, 320), (700, 330), (800, 320), (870, 310)], [(250, 1400), (300, 1470), (400, 1560), (500, 1600), (600, 1625), (700, 1630), (800, 1610), (870, 1560)]),
    7: (468, 215, [(250, 130), (300, 200), (400, 275), (500, 272), (600, 285), (700, 250), (800, 255), (900, 260), (1000, 250)], [(200, 1350), (250, 1480), (300, 1540), (400, 1580), (500, 1570), (700, 1585), (900, 1590), (1000, 1560)]),
    8: (477, 75, [(100, 130), (150, 200), (200, 250), (250, 295), (300, 305), (350, 285), (400, 262), (450, 245)], [(160, 1480), (200, 1540), (250, 1580), (300, 1620), (400, 1625), (500, 1600)]),
    10: (452, 95, [(110, 70), (150, 180), (200, 250), (250, 290), (300, 320), (350, 340), (450, 355), (600, 345), (750, 340), (800, 300), (900, 280)], [(150, 1460), (200, 1530), (300, 1590), (400, 1610), (600, 1600), (800, 1610), (900, 1560), (1000, 1550)]),
    11: (407, 97, [(105, 50), (150, 180), (200, 250), (250, 270), (300, 290), (350, 285), (400, 280), (450, 265), (500, 245)], [(130, 1400), (200, 1490), (250, 1530), (300, 1555), (400, 1575), (500, 1565), (600, 1530), (700, 1495)]),
    14: (424, 158, [(170, 100), (200, 170), (250, 215), (300, 250), (400, 300), (500, 325), (600, 340), (700, 350), (850, 340)], [(190, 1300), (250, 1430), (300, 1480), (400, 1520), (500, 1550), (600, 1575), (700, 1590), (800, 1580), (900, 1540)]),
    15: (409, 150, [(170, 90), (200, 160), (250, 220), (300, 290), (350, 335), (400, 345), (500, 345), (600, 330), (700, 300), (800, 260), (850, 210)], [(215, 1380), (250, 1450), (300, 1500), (400, 1560), (500, 1590), (600, 1575), (700, 1540), (800, 1450)])}


def outlined(sk, G, rounds=6):
    "the locks swell or draw in until their outline is the picture's; what lies on the skin stays"
    mid, top, fr, bk = OUT[sk.n]; pc, n = sk.pc, sk.n; g = lambda x: x[np.argsort(x[:, 0])]; W = g(np.array([(float(pc.z(a / 3)), b / 3 * pc.s) for a, b in fr])); B = g(np.array([(float(pc.zs(362 + a / 3)), float(pc.y(X0(n) + (b - 813) / 3))) for a, b in bk])); zt = float(pc.z(top / 3)); G = G.copy()
    for _ in range(rounds):
        P = G.reshape(-1, 3); _, i = sk.tree.query(P); off = np.linalg.norm(P - sk.sp[i], axis=1); zb = np.linspace(P[:, 2].min(), P[:, 2].max(), 40); cx, cy, co = [], [], []
        for z in zb: m = abs(P[:, 2] - z) < .012; ok = m.sum() > 30; cx.append(np.percentile(abs(P[m, 0]), 97) if ok else np.nan); cy.append(np.percentile(P[m, 1], 97) if ok else np.nan); co.append(np.percentile(off[m], 90) if ok else np.nan)
        cx, cy, co = [np.interp(zb, zb[~np.isnan(v)], np.array(v)[~np.isnan(v)]) for v in (np.array(cx), np.array(cy), np.array(co))]; k = lambda v: np.convolve(np.pad(v, 3, 'edge'), np.ones(7) / 7, 'valid')
        dx, dy = k(np.interp(zb, *W.T) - cx), k(np.interp(zb, *B.T) - cy); dx[zb > W[-1, 0]] = 0; z = P[:, 2]; w = np.clip(off / np.maximum(np.interp(z, zb, co), .004), 0, 1.15); hx = np.interp(z, zb, cx); hy = np.interp(z, zb, cy); P = P.copy()
        P[:, 0] += np.sign(P[:, 0]) * np.interp(z, zb, dx) * w * np.clip(abs(P[:, 0]) / hx, 0, 1.1) ** 1.5 * .7; P[:, 1] += np.interp(z, zb, dy) * w * np.clip((P[:, 1] - sk.c[1]) / np.maximum(hy - sk.c[1], .02), 0, 1.1) ** 1.5 * .7
        dz = zt - np.percentile(z, 99.7); P[:, 2] += dz * w * np.clip((z - sk.eye - .04) / (zt - sk.eye - .04), 0, 1) ** 2 * .7; G = P.reshape(G.shape)
    print('outline off mm: sides', round(1000 * float(np.abs(dx).mean()), 1), 'back', round(1000 * float(np.abs(dy).mean()), 1), 'top', round(1000 * dz, 1)); return relax(sk.clear(G, .003), 3)


def locks(sk, rng):
    c = CUT[sk.n]; r, n = sk.roots(5200, rng, (lambda p: sm(c['shave'] - 5, c['shave'] + 5, sk.frame(p)[1] + 4 * np.sin(sk.frame(p)[0] * .07))) if 'shave' in c else None, soft=5); keep = np.ones(len(r), bool); tr = cKDTree(r)
    for i in range(len(r)):
        if keep[i]: j = np.array(tr.query_ball_point(r[i], c['gap'] * .95)); keep[j[j > i]] = False
    r, n = r[keep], n[keep]; way = c['way']; px = c.get('part', 0.); a, e, d = sk.frame(r); nl = len(r); up = sm(5, 45, e); fr = sm(80, 40, abs(a)) * sm(0, 18, e); wob = field(rng, 34, .22 if way != 'across' else .30)(r); sg = np.where(r[:, 0] > px, 1., -1.); front = sm(75, 45, abs(a)); M = int(np.clip(max(c['long']) * 700, 40, 130))
    if way == 'back': g0, g1 = np.array([0, 1., .15]) + 0 * r, np.c_[np.sign(r[:, 0]) * .2, np.full(nl, .30 if c['long'][0] > .1 else .55), np.full(nl, -.9)]; turn = (.25, .60) if c['long'][0] > .1 else (.8, 1.8)
    if way == 'fringe': g0, g1 = np.c_[np.sign(r[:, 0]) * .35 - .2, np.where(front > .5, -.75, .7), np.where(front > .5, .10, -.3)], np.c_[np.sign(r[:, 0]) * .25, np.where(front > .5, -.45, .45), np.full(nl, -1.)]; turn = (.2, .8)
    if way == 'across': g0, g1 = np.c_[np.where(front > .3, -1., np.sign(r[:, 0]) * .5), np.where(front > .3, -.35, .8), np.full(nl, -.1)], np.c_[np.where(front > .3, -.75, np.sign(r[:, 0]) * .2), np.where(front > .3, -.25, .5), np.full(nl, -.9)]; turn = (.3, 1.)
    if way == 'part': g0, g1 = np.c_[sg * 1., .35 + .3 * (1 - front), np.full(nl, -.05)], np.c_[sg * .18, np.full(nl, .12), np.full(nl, -1.)]; turn = (.10, .45)
    if way == 'behind': g0, g1 = np.c_[sg * .9, np.full(nl, .75), np.full(nl, -.05)], np.c_[sg * .10, np.full(nl, .50), np.full(nl, -1.)]; turn = (.10, .55)
    def flow(p, t): nn = unit(p - sk.c); w = np.clip((t - turn[0]) / (turn[1] - turn[0]), 0, 1); f = g0 * (1 - w) + g1 * w + wob * (1 - .5 * w); dd, i = sk.tree.query(p, k=4); sn = unit(sk.sn[i].mean(1)); gp = ((p - sk.sp[i].mean(1)) * sn).sum(1); low = np.clip((p[:, 2] - sk.eye + .015) / .045, 0, 1) * np.clip(sn[:, 2] * 3 + 1.2, 0, 1); hug = np.clip((gp - .007 - .012 * up * (1 - t)) / .020, -.6, 1.1) * (dd[:, 0] < .11) * low; f = unit(f) ; f = f - sn * (f * sn).sum(1, keepdims=True) * np.where(gp < .03, 1, .5)[:, None] * low[:, None]; f = unit(unit(f) - sn * hug[:, None]); f[:, 0] -= np.sign(p[:, 0]) * (1 - low) * np.clip((abs(p[:, 0]) - .075) / .05, 0, .8) * .5; f[:, 2] -= (1 - low) * .5 * (c['long'][0] > .1); return unit(f)
    side = 1 - np.maximum(up, fr); Ln = (c['long'][0] * fr + c['long'][1] * up * (1 - fr) + c['long'][2] * side * (1 - 0 * up)) / np.maximum(fr + up * (1 - fr) + side, 1e-3) * rng.uniform(.84, 1.10, nl); lift = rng.uniform(*c['lift'], nl) * (.35 + .65 * up); G = relax(grow(sk, r, n, flow, Ln, rng, M, .25, .25, lift, c['stiff']), 5)
    u = np.linspace(0, 1, M); T_ = unit(np.gradient(G, axis=1)); ref = unit(G - sk.c); o1 = unit(ref - T_ * (ref * T_).sum(-1, keepdims=True)); o2 = np.cross(T_, o1); wf = field(rng, 40, 1.)(r); per = np.interp(wf[:, 0], [-1.6, 1.6], c['wave']) * rng.uniform(.9, 1.1, nl); ph = wf[:, 1] * 2.2 + rng.normal(0, .5, nl); s2 = np.sign(wf[:, 2] + .25 * rng.normal(0, 1, nl)); amp = rng.uniform(*c['amp'], nl)[:, None] * sm(.06, .5, u)[None]; an = s2[:, None] * 6.283 * (Ln / per)[:, None] * u ** 1.1 + ph[:, None]; G = G + (np.cos(an) * amp)[..., None] * o1 * .8 + (np.sin(an) * amp)[..., None] * o2 + o1 * (amp * .5)[..., None]
    ok = np.linalg.norm(sk.clear(G, -1.) - G, axis=2).max(1) < (.012 if way == 'fringe' else .0075); ok &= sk.hornd(r) > .002; hq = np.stack([abs(G[..., 0]), G[..., 1], G[..., 2]], -1); hd, hi = cKDTree(sk.horn['line']).query(hq); ok &= ~((hd < sk.horn['rad'][hi] + .012) & (hq[..., 1] < sk.horn['line'][hi][..., 1] - .004) & (u > .08)).any(1) | (way == 'fringe'); el = np.degrees(np.arcsin(np.clip(unit(G - sk.c)[..., 2], -1, 1))); az = abs(np.degrees(np.arctan2(G[..., 0], -(G[..., 1] - sk.c[1])))); floor = dict(fringe=sk.a0 - 30, across=sk.a0 - 13 - 22 * (sk.n == 8)).get(way, sk.a0 - 2); wide = dict(part=38, behind=44, back=48).get(way, 45); ok &= ~((el < floor) & (az < wide)).any(1); print('locks', nl, 'left out', (~ok).sum()); G, r, n, Ln = G[ok], r[ok], n[ok], Ln[ok]; G = relax(sk.clear(G, .003), 2); far = np.linalg.norm(np.diff(G, axis=1), axis=2).max(1) > .012; G, r, n = G[~far], r[~far], n[~far]
    G = outlined(sk, G)
    if 'floor' in c:      # over the forehead the hair ends at the picture's row
        z0 = float(sk.pc.z(c['floor'] / 3)) + .007 * np.sin(r[:, 0] * 130 + 1) + rng.normal(0, .004, len(r)); past = (G[..., 2] < z0[:, None]) & (G[..., 1] < sk.c[1] - .045) & (abs(G[..., 0]) < .058); ix = np.where(past.any(1), past.argmax(1), M - 1).clip(8); f_ = u[None] * ix[:, None]; lo = np.minimum(f_.astype(int), M - 2); f_ = (f_ - lo)[..., None]; z = np.arange(len(G))[:, None]; G = G[z, lo] * (1 - f_) + G[z, lo + 1] * f_
    R, N = sk.roots(c['count'], rng, soft=12); dd, k = cKDTree(r).query(R, k=3); w = 1 / (dd + .001) ** 3; k = k[np.arange(len(R)), (rng.random((len(R), 1)) > np.cumsum(w / w.sum(1, keepdims=True), 1)).sum(1).clip(0, 2)]; near = np.linalg.norm(R - r[k], axis=1) < .016; R, k = R[near], k[near]; fat = rng.uniform(*c['fat'], len(r)) * .72; off = R - r[k]; b = rng.normal(0, 1, (len(R), 2)); sub = rng.integers(0, 7, len(R)); cen = unit(rng.normal(0, 1, (len(r) * 7, 2))) * rng.uniform(.3, .85, (len(r) * 7, 1)); b = (cen[k * 7 + sub] + unit(b) * rng.random((len(R), 1)) ** .6 * .50) * fat[k][:, None]; join = sm(0, .22, u)[None, :, None]
    T2 = unit(np.gradient(G, axis=1)); flat = unit(np.cross(T2, unit(G - sk.c))); p2 = np.cross(T2, flat); shape = (.55 + .45 * np.sin(np.pi * np.clip(u * .9 + .1, 0, 1))) * (1 - .75 * sm(.6, 1, u)); out = []
    for q0 in range(0, len(R), 20000):
        i = slice(q0, q0 + 20000); kk = k[i]; H = G[kk] + off[i][:, None] * (1 - join) + (flat[kk] * b[i][:, None, :1] * 1.35 + p2[kk] * b[i][:, None, 1:] * .75) * join * shape[None, :, None]; st = rng.random(len(H)) < .07; H = H + np.cumsum(rng.normal(0, .00011, H.shape), 1) * np.where(st, 2., .25)[:, None, None]; H = sk.clear(relax(H, 1), .0006); cut = rng.uniform(.82, 1, len(H)); ix = (u[None] * cut[:, None]) * (M - 1); lo = np.minimum(ix.astype(int), M - 2); f = (ix - lo)[..., None]; z = np.arange(len(H))[:, None]; H = H[z, lo] * (1 - f) + H[z, lo + 1] * f; out.append(H.astype('f4'))
    H = np.concatenate(out)
    if 'level' in c:      # cut to one line, a little uneven
        zz = float(sk.pc.z(c['level'] / 3)) + rng.normal(0, .0016, len(H)) + .004 * np.sin(H[:, 0, 0] * 160); past = H[..., 2] < zz[:, None]; ix = np.where(past.any(1), past.argmax(1), H.shape[1] - 1).clip(2); H = np.stack([np.interp(np.linspace(0, 1, H.shape[1])[None] * ix[:, None], np.arange(H.shape[1]), np.arange(H.shape[1]))])[0]; ix = H; H = np.concatenate(out); lo = np.minimum(ix.astype(int), H.shape[1] - 2); f = (ix - lo)[..., None]; z = np.arange(len(H))[:, None]; H = H[z, lo] * (1 - f) + H[z, lo + 1] * f
    ww = width(H, 6.2e-5, rng); ww *= np.where(sk.inside(H[:, 0], 10) < .9, 1, 0)[:, None] * (np.clip(u / .15, .15, 1) - 1)[None] + 1; O = [(H, ww)]
    for s_, az_, ln in c.get('face', []):      # a thin lock down each side of the face
        az_ = np.radians(az_); el_ = np.radians(np.interp(np.degrees(az_), *sk.HL) + 4); p0 = sk.at(np.array([[s_ * np.sin(az_) * np.cos(el_), -np.cos(az_) * np.cos(el_), np.sin(el_)]]))[0]; m = 60; t = np.linspace(0, 1, m); ph = rng.uniform(0, 6.28); K = p0 + np.c_[s_ * (.020 * sm(0, .30, t) + .004 * np.sin(t * 8 + ph) * sm(.1, .6, t)), .006 * sm(0, .4, t) + .004 * np.cos(t * 7 + ph) * sm(.1, .6, t), -ln * t]; K = sk.clear(smooth(K, 4)[None], .003)[0]; bb = rng.normal(0, 1, (90, 3)); X = K[None] + bb[:, None] * (.0013 + .0010 * np.sin(t * 6 + ph) ** 2 + .0006 * t)[None, :, None] + np.cumsum(rng.normal(0, .00010, (90, m, 3)), 1); X = sk.clear(relax(X, 3), .0008); O.append((X, width(X, 5.5e-5, rng, .3)))
    f = field(rng, 60, .4); q, nq = sk.roots(6000, rng, lambda p: (sk.inside(p, 10) < .5) * 1.); g = (g0[cKDTree(r).query(q)[1] % len(g0)] if 0 else unit(np.c_[np.sign(q[:, 0] - px) * .5, 0 * q[:, 0] + .6, 0 * q[:, 0] - .1])); Y = grow(sk, q, nq, lambda p, t: unit(g + f(q)), rng.uniform(.008, .024, len(q)), rng, 12, .4, .4, np.full(len(q), .0012), .85); Y = sk.clear(Y, .0004); O.append((Y, width(Y, 3.8e-5, rng, .2)))
    U = under(sk, rng, 24000, lambda p, t: unit(np.array([0, 1., -.2]) + 0 * p), .016 if c['long'][0] > .05 else .010); O.append((U, width(U, 7e-5, rng)))
    if 'shave' in c: Y = under(sk, rng, 30000, lambda p, t: unit(np.array([0, .7, -.7]) + 0 * p), .0032); O.append((Y, width(Y, 4.5e-5, rng)))
    if sk.n == 1: O.append(beard(sk, rng))
    return O


def strands(line, wx, wy, count, rng, M=90, wave=.003, ends=.12):
    "a loose bundle of hair along a line: half widths across and through it"
    P = resample(smooth(line, 3), M); u = np.linspace(0, 1, M); D = unit(np.gradient(P, axis=0)); ac = np.array([1., 0, 0]) - D * D[:, :1]; ac = unit(ac); th = np.cross(D, ac); lk = 70; cn = unit(rng.normal(0, 1, (lk, 2))) * rng.random((lk, 1)) ** .5; k = rng.integers(0, lk, count); b = cn[k] * .86 + rng.normal(0, .11, (count, 2)); ph = rng.uniform(0, 6.28, (lk, 2)); fr = rng.uniform(4, 9, (lk, 2)); w = np.stack([np.sin(u * fr[k][:, :1] + ph[k][:, :1]), np.sin(u * fr[k][:, 1:] + ph[k][:, 1:])], -1) * (wave * sm(.05, .5, u))[None, :, None]
    H = P[None] + ac[None] * (b[:, :1] * np.interp(u, np.linspace(0, 1, len(wx)), wx) + w[..., 0])[..., None] + th[None] * (b[:, 1:] * np.interp(u, np.linspace(0, 1, len(wy)), wy) + w[..., 1])[..., None]; H = H + np.cumsum(rng.normal(0, .00016, H.shape), 1); cut = rng.uniform(1 - ends, 1, count); ix = u[None] * cut[:, None] * (M - 1); lo = np.minimum(ix.astype(int), M - 2); f = (ix - lo)[..., None]; z = np.arange(count)[:, None]; return H[z, lo] * (1 - f) + H[z, lo + 1] * f


def loose(sk, rng, spec, G):
    "thin locks in front of the ears"
    for sg, az, el, ln_, c in spec:
        az, el = np.radians(az), np.radians(el); d0 = np.array([sg * np.sin(az) * np.cos(el), -np.cos(az) * np.cos(el), np.sin(el)]); p0 = sk.at(d0[None])[0]; m = 60; t = np.linspace(0, 1, m); ph = rng.uniform(0, 6.28); K = p0 + np.c_[sg * (.004 * sm(0, .2, t) + .010 * t + .006 * np.sin(t * 7 + ph) * sm(.1, .7, t)), .004 * np.cos(t * 6 + ph) * sm(.1, .7, t), -ln_ * t]; K = sk.clear(smooth(K, 4)[None], .003)[0]; X = K[None] + rng.normal(0, 1, (c, 1, 3)) * (.0009 + .0016 * t)[None, :, None] + np.cumsum(rng.normal(0, .00014, (c, m, 3)), 1); X = sk.clear(relax(X, 3), .0008); G.append((X, width(X, 5e-5, rng, .3)))


def edge(sk, rng, td, G):
    "short hairs along the hairline, and a dark coat under it all"
    r, nn = sk.roots(8000, rng, lambda p: (sk.inside(p, 12) < .5) * 1.); f = field(rng, 60, .3); H = grow(sk, r, nn, lambda p, t: unit(td - p + sk.c) + f(r), rng.uniform(.010, .028, len(r)), rng, 14, .3, .3, np.full(len(r), .0010), .85); H = sk.clear(H, .0004); G.append((H, width(H, 3.6e-5, rng, .2)))
    U = under(sk, rng, 24000, lambda p, t: unit(td - p + sk.c), .016); G.append((U, width(U, 8e-5, rng)))


def ponytail(sk, rng):
    "drawn up high, bound with its own hair, falling free behind"
    sd = side_(sk); tie = sd((1335, 175)); td, H = swept(sk, rng, 42000, tie); G = [H]; P = np.array([sd(a) for a in ((1300, 205), (1345, 135), (1410, 72), (1480, 90), (1535, 190), (1560, 400), (1560, 700), (1540, 1000), (1525, 1250))]); T_ = strands(P, [.019, .021, .040, .050, .054, .056, .056, .052, .040], [.017, .018, .022, .026, .028, .028, .027, .025, .02], 26000, rng, 110, .0035, .22); T_ = sk.clear(T_, .002); G.append((T_, width(T_, 6.5e-5, rng, .45)))
    ax = unit(P[1] - P[0]); e1 = np.array([1., 0, 0]); e2 = np.cross(ax, e1); m = 5200; a0 = rng.uniform(0, 6.28, m); t = np.linspace(0, 2.6, 26); h = np.linspace(0, 1, 7)[rng.integers(0, 6, m)] + rng.uniform(0, .15, m); rr = .0205 + .0022 * np.sqrt(np.clip(1 - ((h * 6 % 1 - .5) / .5) ** 2, 0, 1)) + rng.uniform(-.0006, .0004, m); B = P[0] + (P[1] - P[0]) * .35 + ax * ((h - .3) * .026)[:, None, None] + (np.cos(a0[:, None] + t) * rr[:, None])[..., None] * e1 + (np.sin(a0[:, None] + t) * (rr * .95)[:, None])[..., None] * e2; G.append((B, width(B, 7.5e-5, rng, .9)))
    loose(sk, rng, [(1, 66, 4, .23, 60), (-1, 66, 4, .25, 60), (1, 72, -2, .17, 40), (-1, 74, -4, .19, 40)], G); edge(sk, rng, td, G); return G


def plaits(sk, rng):
    "parted in the middle and drawn back, two thick plaits over the crown, and thin ones hanging"
    sd = side_(sk); tie = sd((1500, 300)); td, H = swept(sk, rng, 42000, tie); G = [H]; dr = lambda az, el: np.array([np.sin(np.radians(az)) * np.cos(np.radians(el)), -np.cos(np.radians(az)) * np.cos(np.radians(el)), np.sin(np.radians(el))])
    def on(ps, lift, w, count=2600, per=None, tail=0.): d = unit(CubicSpline(np.linspace(0, 1, len(ps)), np.array([dr(*p) for p in ps]))(np.linspace(0, 1, 160))); L_ = sk.clear(sk.at(d, lift)[None], lift)[0]; B = braid(L_, L_ - sk.c, w, rng, count, taper=.95, M=int(np.linalg.norm(np.diff(L_, axis=0), axis=1).sum() / .0022), period=per, tail=tail); G.append((B, width(B, 1.15e-4, rng, .9)))
    on([(-100, 8), (-96, 36), (-90, 62), (0, 88), (90, 62), (96, 36), (100, 8)], .010, .0145, 4200, .075); on([(-112, 4), (-118, 32), (-130, 56), (180, 66), (130, 56), (118, 32), (112, 4)], .012, .0145, 4200, .075); on([(-125, -6), (-140, 22), (-160, 38), (180, 42), (160, 38), (140, 22), (125, -6)], .012, .0140, 4200, .075)
    for x, y, ln in [(-.074, .040, .30), (.074, .042, .31), (-.090, .058, .33), (.088, .060, .32), (-.066, .078, .36), (.066, .080, .35), (-.040, .095, .37), (.040, .096, .38), (-.013, .100, .38), (.014, .100, .37)]:
        d0 = unit(np.array([x, y + .012, -.028])); p0 = sk.at(d0[None])[0] + d0 * .004; t = np.linspace(0, 1, 150); K = p0 + np.c_[np.sign(x) * (.012 * sm(0, .3, t) + .004 * np.sin(t * 5 + x * 90)), .004 * np.sin(t * 4 + x * 50), -ln * t]
        for _ in range(8): K = smooth(np.r_[K[:3], sk.clear(K[None], .010)[0][3:]], 4)
        B = braid(K, np.tile([np.sign(x) * .7, .7, 0], (150, 1)), .0092, rng, 1300, taper=.75, M=150, tail=.022); G.append((B, width(B, 1.15e-4, rng, .8)))
    edge(sk, rng, td, G); return G


def bald(sk, rng):
    "no hair on top: stubble nobody sees, and the beard"
    return [beard(sk, rng)]


def beard(sk, rng, count=26000):
    "short full beard: cheek line, moustache, chin; grows down and forward"
    P = sk.P; q = P[:S]; m = np.load(f'{T}lm_{sk.n}.npy'); ez = sk.eye; F_ = np.concatenate([F[:, [0, 1, 2]], F[:, [0, 2, 3]]]); c = q[F_].mean(1); nv = sk.nv[F_].mean(1); mouth = m[[61, 291, 0, 17, 13]]; mz = m[13, 2]; hw = abs(m[291, 0]); x = abs(c[:, 0]); root = P[IDS['e_root']]; low = np.interp(x, [0, hw, .045, .066, .075], [m[17, 2] - .004, mz - .004, mz + .010, mz + .034, root[2] - .004]); chin = P[IDS['chin'], 2]; ok = (c[:, 2] < low) & (c[:, 2] > chin - .022 + .10 * np.clip(x - .02, 0, 1)) & (c[:, 1] < root[1] - .004) & (nv[:, 2] < .8)
    ok |= (c[:, 2] > m[0, 2] + .0012) & (c[:, 2] < m[2, 2] - .003) & (x < hw * 1.12) & (c[:, 1] < m[61, 1] + .012); ok |= (x > hw * 1.02) & (x < hw * 1.55) & (c[:, 2] < m[2, 2] - .004 - .45 * (x - hw)) & (c[:, 2] > mz - .03) & (c[:, 1] < root[1] - .02); ok &= ~sk.ear[F_].any(1); F_ = F_[ok]; k = q[F_]; ar = np.linalg.norm(np.cross(k[:, 1] - k[:, 0], k[:, 2] - k[:, 0]), axis=1); i = rng.choice(len(F_), count, p=ar / ar.sum()); u = rng.random((count, 2)); u = np.where(u.sum(1, keepdims=True) > 1, 1 - u, u); w = np.c_[1 - u.sum(1), u]; p = np.einsum('ik,ikj->ij', w, q[F_[i]]); n = unit(np.einsum('ik,ikj->ij', w, sk.nv[F_[i]])); f = field(rng, 120, .30); top = p[:, 2] > m[0, 2]; ln = np.where(top, .0065, .0085 + .003 * np.clip((mz - p[:, 2]) / .04, 0, 1)) * rng.uniform(.6, 1.15, count)
    H = grow(sk, p, n, lambda y, t: unit(np.c_[np.sign(p[:, 0]) * np.where(top, .8, .10), -.15 + 0 * p[:, 0], np.where(top, -.7, -1.)] + n * .30 + f(p) * (1 + 1.6 * t)), ln, rng, 14, .9, .1, np.full(count, .0010), .72); return H, width(H, 7.5e-5, rng, .35)


CUT.update({
    8: dict(gap=.0056, long=(.125, .095, .050), wave=(.120, .200), amp=(.0020, .0055), fat=(.0032, .0062), lift=(.004, .018), way='across', stiff=.90, count=64000, shave=26),
    10: dict(gap=.0060, long=(.270, .270, .210), wave=(.060, .100), amp=(.0050, .0100), fat=(.0045, .0085), lift=(.002, .014), way='part', part=-.016, stiff=.86, count=66000, face=[(-1, 40, .20), (-1, 50, .23), (1, 58, .20)]),
    11: dict(floor=375, gap=.0052, long=(.046, .046, .034), wave=(.026, .042), amp=(.0030, .0060), fat=(.0026, .0046), lift=(.002, .012), way='fringe', stiff=.84, count=62000),
    14: dict(gap=.0056, long=(.300, .300, .200), wave=(.200, .400), amp=(.0004, .0016), fat=(.0045, .0080), lift=(.001, .004), way='part', part=0., stiff=.88, count=72000, level=930),
    15: dict(gap=.0058, long=(.120, .130, .115), wave=(.036, .058), amp=(.0055, .0100), fat=(.0034, .0064), lift=(.004, .018), way='part', part=-.014, stiff=.84, count=64000)})
STYLE = {0: curls, 4: bun, 9: bald, 12: ponytail, 13: plaits, **{k: locks for k in CUT}}
COLOUR = {0: (.0045, .0036, .0034), 4: (.0052, .0036, .0032), 1: (.0035, .0032, .0034), 2: (.075, .020, .0075), 3: (.62, .58, .56), 5: (.56, .46, .36), 6: (.0032, .0032, .0040), 7: (.040, .0155, .0080), 8: (.0040, .0034, .0036), 9: (.0060, .0056, .0062), 10: (.62, .58, .57), 11: (.0150, .0085, .0062), 12: (.60, .58, .60), 13: (.0060, .0042, .0040), 14: (.0034, .0030, .0036), 15: (.64, .60, .55)}
if __name__ == '__main__':
    for n in map(int, sys.argv[1:]): sk = Skull(n); G = STYLE[n](sk, np.random.default_rng(5)); np.savez(f'{T}hair_{n}.npz', **{f'h{i}': g[0].astype('f4') for i, g in enumerate(G)}, **{f'r{i}': g[1].astype('f4') for i, g in enumerate(G)}, col=np.array(COLOUR[n])); print(n, 'hairline', round(sk.a0, 1), [g[0].shape[:2] for g in G])
