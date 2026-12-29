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


def bun(sk, rng, count=42000):
    n, pc = sk.n, sk.pc; sd = lambda a: np.array([0, pc.y(X0(n) + (a[0] - 813) / 3), pc.zs(362 + a[1] / 3)]); tie = sd((1395, 205)); td = unit(tie - sk.c); G = []
    r, nn = sk.roots(count, rng, soft=15); a, e, d = sk.frame(r); M = 60; u = np.linspace(0, 1, M); om = np.arccos(np.clip(d @ td, -1, 1))[:, None]; D = (np.sin((1 - u) * om)[..., None] * d[:, None] + np.sin(u * om)[..., None] * td) / np.maximum(np.sin(om), 1e-3)[..., None]; sag = np.array([0, .10, -.35]) * (np.sin(np.pi * u)[None] * sm(20, -20, e)[:, None] * .8)[..., None] + np.array([1., 0, 0]) * (np.sin(np.pi * u ** .7)[None] * (np.clip(a / 26, -1, 1) * sm(75, 40, abs(a)) * .20)[:, None])[..., None]; edge = 1 - sk.inside(r, 20); D = unit(D + sag + rng.normal(0, 1, (len(r), 1, 3)) * (edge * .22)[:, None, None] * (np.sin(np.pi * u) * (1 - u))[None, :, None])
    clump = rng.choice(len(r), 900, replace=False); _, k = cKDTree(r[clump]).query(r); lay = (.25 + .75 * sk.inside(r, 10)) * rng.uniform(.0006, .0062, 900)[k] * .65 + rng.uniform(.0004, .0040, len(r)) * .5; lift = lay[:, None] * sm(0, .30, u)[None] + .0085 * (np.sin(np.pi * np.clip(u * 1.35, 0, 1)) ** .8 * (sm(40, 10, abs(a)) * sk.inside(r, 16) ** .7)[:, None]) + .010 * sm(.70, 1, u)[None] * rng.uniform(.3, 1.2, len(r))[:, None]; H = sk.at(D.reshape(-1, 3), lift.ravel()).reshape(len(r), M, 3); H = H + (H[clump][k] - H) * (.45 * np.sin(np.pi * u) ** .8)[None, :, None] * .8
    ph = rng.uniform(0, 6.28, 900)[k]; side = unit(np.cross(D, np.gradient(D, axis=1))); H = H + side * (.0011 * np.sin(u[None] * 9 + ph[:, None]) * np.sin(np.pi * u)[None])[..., None] + np.cumsum(rng.normal(0, .00004, H.shape), 1); H = sk.clear(sk.spare(relax(H, 2)), .0005); ww = width(H, 6.2e-5, rng, .8); ww *= np.where(sk.inside(H[:, 0], 12) < .9, 1, 0)[:, None] * (np.clip(u / .22, .12, 1) ** .8 - 1)[None] + 1; G.append((H, ww))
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
    2: dict(gap=.0056, long=(.060, .064, .052), wave=(.050, .080), amp=(.0030, .0062), fat=(.0032, .0060), lift=(.002, .012), way='fringe', stiff=.86, count=62000),
    3: dict(gap=.0060, long=(.330, .330, .300), wave=(.120, .200), amp=(.0020, .0050), fat=(.0045, .0080), lift=(.001, .008), way='back', stiff=.86, count=60000, face=[(1, 44, .24), (-1, 40, .27), (1, 55, .20), (-1, 57, .22)]),
    5: dict(gap=.0056, long=(.078, .080, .056), wave=(.130, .220), amp=(.0010, .0030), fat=(.0034, .0066), lift=(.003, .014), way='across', stiff=.90, count=66000),
    6: dict(gap=.0060, long=(.245, .245, .170), wave=(.110, .170), amp=(.0025, .0060), fat=(.0045, .0085), lift=(.002, .009), way='part', part=.012, stiff=.86, count=66000),
    7: dict(gap=.0060, long=(.390, .390, .330), wave=(.070, .120), amp=(.0045, .0090), fat=(.0045, .0085), lift=(.002, .010), way='behind', part=0., stiff=.86, count=66000, face=[(1, 50, .27), (-1, 52, .25), (1, 60, .20), (-1, 62, .22)])}


def locks(sk, rng):
    c = CUT[sk.n]; r, n = sk.roots(3200, rng, soft=5); keep = np.ones(len(r), bool); tr = cKDTree(r)
    for i in range(len(r)):
        if keep[i]: j = np.array(tr.query_ball_point(r[i], c['gap'] * 1.25)); keep[j[j > i]] = False
    r, n = r[keep], n[keep]; way = c['way']; px = c.get('part', 0.); a, e, d = sk.frame(r); nl = len(r); up = sm(5, 45, e); fr = sm(80, 40, abs(a)) * sm(0, 18, e); wob = field(rng, 34, .22 if way != 'across' else .30)(r); sg = np.where(r[:, 0] > px, 1., -1.); front = sm(75, 45, abs(a)); M = int(np.clip(max(c['long']) * 700, 40, 130))
    if way == 'back': g0, g1 = np.array([0, 1., .15]) + 0 * r, np.c_[np.sign(r[:, 0]) * .2, np.full(nl, .30 if c['long'][0] > .1 else .55), np.full(nl, -.9)]; turn = (.25, .60) if c['long'][0] > .1 else (.8, 1.8)
    if way == 'fringe': g0, g1 = np.c_[np.sign(r[:, 0]) * .35 - .2, np.where(front > .5, -.75, .7), np.where(front > .5, .10, -.3)], np.c_[np.sign(r[:, 0]) * .25, np.where(front > .5, -.45, .45), np.full(nl, -1.)]; turn = (.2, .8)
    if way == 'across': g0, g1 = np.c_[np.where(front > .3, -1., np.sign(r[:, 0]) * .5), np.where(front > .3, -.35, .8), np.full(nl, -.1)], np.c_[np.where(front > .3, -.75, np.sign(r[:, 0]) * .2), np.where(front > .3, -.25, .5), np.full(nl, -.9)]; turn = (.3, 1.)
    if way == 'part': g0, g1 = np.c_[sg * 1., .35 + .3 * (1 - front), np.full(nl, -.05)], np.c_[sg * .18, np.full(nl, .12), np.full(nl, -1.)]; turn = (.10, .45)
    if way == 'behind': g0, g1 = np.c_[sg * .9, np.full(nl, .75), np.full(nl, -.05)], np.c_[sg * .10, np.full(nl, .50), np.full(nl, -1.)]; turn = (.10, .55)
    def flow(p, t): nn = unit(p - sk.c); w = np.clip((t - turn[0]) / (turn[1] - turn[0]), 0, 1); f = g0 * (1 - w) + g1 * w + wob * (1 - .5 * w); dd, i = sk.tree.query(p, k=4); sn = unit(sk.sn[i].mean(1)); gp = ((p - sk.sp[i].mean(1)) * sn).sum(1); low = np.clip((p[:, 2] - sk.eye + .015) / .045, 0, 1) * np.clip(sn[:, 2] * 3 + 1.2, 0, 1); hug = np.clip((gp - .007 - .012 * up * (1 - t)) / .020, -.6, 1.1) * (dd[:, 0] < .11) * low; f = unit(f) ; f = f - sn * (f * sn).sum(1, keepdims=True) * np.where(gp < .03, 1, .5)[:, None] * low[:, None]; f = unit(unit(f) - sn * hug[:, None]); f[:, 0] -= np.sign(p[:, 0]) * (1 - low) * np.clip((abs(p[:, 0]) - .075) / .05, 0, .8) * .5; f[:, 2] -= (1 - low) * .5 * (c['long'][0] > .1); return unit(f)
    side = 1 - np.maximum(up, fr); Ln = (c['long'][0] * fr + c['long'][1] * up * (1 - fr) + c['long'][2] * side * (1 - 0 * up)) / np.maximum(fr + up * (1 - fr) + side, 1e-3) * rng.uniform(.84, 1.10, nl); lift = rng.uniform(*c['lift'], nl) * (.35 + .65 * up); G = relax(grow(sk, r, n, flow, Ln, rng, M, .25, .25, lift, c['stiff']), 5)
    u = np.linspace(0, 1, M); T_ = unit(np.gradient(G, axis=1)); ref = unit(G - sk.c); o1 = unit(ref - T_ * (ref * T_).sum(-1, keepdims=True)); o2 = np.cross(T_, o1); per = rng.uniform(*c['wave'], nl); ph = rng.uniform(0, 6.28, nl); s2 = rng.choice([-1, 1], nl); amp = rng.uniform(*c['amp'], nl)[:, None] * sm(.06, .5, u)[None]; an = s2[:, None] * 6.283 * (Ln / per)[:, None] * u ** 1.1 + ph[:, None]; G = G + (np.cos(an) * amp)[..., None] * o1 * .8 + (np.sin(an) * amp)[..., None] * o2 + o1 * (amp * .5)[..., None]
    ok = np.linalg.norm(sk.clear(G, -1.) - G, axis=2).max(1) < (.012 if way == 'fringe' else .0075); ok &= sk.hornd(r) > .002; hq = np.stack([abs(G[..., 0]), G[..., 1], G[..., 2]], -1); hd, hi = cKDTree(sk.horn['line']).query(hq); ok &= ~((hd < sk.horn['rad'][hi] + .012) & (hq[..., 1] < sk.horn['line'][hi][..., 1] - .004) & (u > .08)).any(1) | (way == 'fringe'); el = np.degrees(np.arcsin(np.clip(unit(G - sk.c)[..., 2], -1, 1))); az = abs(np.degrees(np.arctan2(G[..., 0], -(G[..., 1] - sk.c[1])))); floor = dict(fringe=sk.a0 - 13, across=sk.a0 - 13).get(way, sk.a0 - 2); wide = dict(part=38, behind=44, back=48).get(way, 45); ok &= ~((el < floor) & (az < wide)).any(1); print('locks', nl, 'left out', (~ok).sum()); G, r, n, Ln = G[ok], r[ok], n[ok], Ln[ok]; G = relax(sk.clear(G, .003), 2); far = np.linalg.norm(np.diff(G, axis=1), axis=2).max(1) > .012; G, r, n = G[~far], r[~far], n[~far]
    R, N = sk.roots(c['count'], rng, soft=12); dd, k = cKDTree(r).query(R, k=3); w = 1 / (dd + .001) ** 3; k = k[np.arange(len(R)), (rng.random((len(R), 1)) > np.cumsum(w / w.sum(1, keepdims=True), 1)).sum(1).clip(0, 2)]; near = np.linalg.norm(R - r[k], axis=1) < .016; R, k = R[near], k[near]; fat = rng.uniform(*c['fat'], len(r)); off = R - r[k]; b = rng.normal(0, 1, (len(R), 2)); sub = rng.integers(0, 5, len(R)); cen = unit(rng.normal(0, 1, (len(r) * 5, 2))) * .62; b = (cen[k * 5 + sub] + unit(b) * rng.random((len(R), 1)) ** .6 * .42) * fat[k][:, None]; join = sm(0, .22, u)[None, :, None]
    T2 = unit(np.gradient(G, axis=1)); flat = unit(np.cross(T2, unit(G - sk.c))); p2 = np.cross(T2, flat); shape = (.55 + .45 * np.sin(np.pi * np.clip(u * .9 + .1, 0, 1))) * (1 - .75 * sm(.6, 1, u)); out = []
    for q0 in range(0, len(R), 20000):
        i = slice(q0, q0 + 20000); kk = k[i]; H = G[kk] + off[i][:, None] * (1 - join) + (flat[kk] * b[i][:, None, :1] * 1.35 + p2[kk] * b[i][:, None, 1:] * .75) * join * shape[None, :, None]; st = rng.random(len(H)) < .03; H = H + np.cumsum(rng.normal(0, .00011, H.shape), 1) * np.where(st, 2., .25)[:, None, None]; H = sk.clear(relax(H, 1), .0006); cut = rng.uniform(.82, 1, len(H)); ix = (u[None] * cut[:, None]) * (M - 1); lo = np.minimum(ix.astype(int), M - 2); f = (ix - lo)[..., None]; z = np.arange(len(H))[:, None]; H = H[z, lo] * (1 - f) + H[z, lo + 1] * f; out.append(H.astype('f4'))
    H = np.concatenate(out); ww = width(H, 6.2e-5, rng); ww *= np.where(sk.inside(H[:, 0], 10) < .9, 1, 0)[:, None] * (np.clip(u / .15, .15, 1) - 1)[None] + 1; O = [(H, ww)]
    for s_, az_, ln in c.get('face', []):      # a thin lock down each side of the face
        az_ = np.radians(az_); el_ = np.radians(np.interp(np.degrees(az_), *sk.HL) + 4); p0 = sk.at(np.array([[s_ * np.sin(az_) * np.cos(el_), -np.cos(az_) * np.cos(el_), np.sin(el_)]]))[0]; m = 60; t = np.linspace(0, 1, m); ph = rng.uniform(0, 6.28); K = p0 + np.c_[s_ * (.020 * sm(0, .30, t) + .004 * np.sin(t * 8 + ph) * sm(.1, .6, t)), .006 * sm(0, .4, t) + .004 * np.cos(t * 7 + ph) * sm(.1, .6, t), -ln * t]; K = sk.clear(smooth(K, 4)[None], .003)[0]; bb = rng.normal(0, 1, (90, 3)); X = K[None] + bb[:, None] * (.0013 + .0010 * np.sin(t * 6 + ph) ** 2 + .0006 * t)[None, :, None] + np.cumsum(rng.normal(0, .00010, (90, m, 3)), 1); X = sk.clear(relax(X, 3), .0008); O.append((X, width(X, 5.5e-5, rng, .3)))
    f = field(rng, 60, .4); q, nq = sk.roots(6000, rng, lambda p: (sk.inside(p, 10) < .5) * 1.); g = (g0[cKDTree(r).query(q)[1] % len(g0)] if 0 else unit(np.c_[np.sign(q[:, 0] - px) * .5, 0 * q[:, 0] + .6, 0 * q[:, 0] - .1])); Y = grow(sk, q, nq, lambda p, t: unit(g + f(q)), rng.uniform(.008, .024, len(q)), rng, 12, .4, .4, np.full(len(q), .0012), .85); Y = sk.clear(Y, .0004); O.append((Y, width(Y, 3.8e-5, rng, .2)))
    U = under(sk, rng, 24000, lambda p, t: unit(np.array([0, 1., -.2]) + 0 * p), .016 if c['long'][0] > .05 else .010); O.append((U, width(U, 7e-5, rng)))
    if sk.n == 1: O.append(beard(sk, rng))
    return O


def beard(sk, rng, count=17000):
    "short full beard: cheek line, moustache, chin; grows down and forward"
    P = sk.P; q = P[:S]; m = np.load(f'{T}lm_{sk.n}.npy'); ez = sk.eye; F_ = np.concatenate([F[:, [0, 1, 2]], F[:, [0, 2, 3]]]); c = q[F_].mean(1); nv = sk.nv[F_].mean(1); mouth = m[[61, 291, 0, 17, 13]]; mz = m[13, 2]; hw = abs(m[291, 0]); x = abs(c[:, 0]); root = P[IDS['e_root']]; low = np.interp(x, [0, hw, .045, .066, .075], [m[17, 2] - .004, mz - .004, mz + .010, mz + .034, root[2] - .004]); chin = P[IDS['chin'], 2]; ok = (c[:, 2] < low) & (c[:, 2] > chin - .022 + .10 * np.clip(x - .02, 0, 1)) & (c[:, 1] < root[1] - .004) & (nv[:, 2] < .8)
    ok |= (c[:, 2] > m[0, 2] + .0012) & (c[:, 2] < m[2, 2] - .003) & (x < hw * 1.12) & (c[:, 1] < m[61, 1] + .012); ok |= (x > hw * 1.02) & (x < hw * 1.55) & (c[:, 2] < m[2, 2] - .004 - .45 * (x - hw)) & (c[:, 2] > mz - .03) & (c[:, 1] < root[1] - .02); ok &= ~sk.ear[F_].any(1); F_ = F_[ok]; k = q[F_]; ar = np.linalg.norm(np.cross(k[:, 1] - k[:, 0], k[:, 2] - k[:, 0]), axis=1); i = rng.choice(len(F_), count, p=ar / ar.sum()); u = rng.random((count, 2)); u = np.where(u.sum(1, keepdims=True) > 1, 1 - u, u); w = np.c_[1 - u.sum(1), u]; p = np.einsum('ik,ikj->ij', w, q[F_[i]]); n = unit(np.einsum('ik,ikj->ij', w, sk.nv[F_[i]])); f = field(rng, 120, .30); top = p[:, 2] > m[0, 2]; ln = np.where(top, .0075, .0110 + .003 * np.clip((mz - p[:, 2]) / .04, 0, 1)) * rng.uniform(.6, 1.15, count)
    H = grow(sk, p, n, lambda y, t: unit(np.c_[np.sign(p[:, 0]) * np.where(top, .8, .10), -.15 + 0 * p[:, 0], np.where(top, -.7, -1.)] + n * .35 + f(p)), ln, rng, 12, .9, .1, np.full(count, .0010), .8); return H, width(H, 5.2e-5, rng, .3)


STYLE = {0: curls, 4: bun, **{k: locks for k in CUT}}
COLOUR = {0: (.0045, .0036, .0034), 4: (.0052, .0036, .0032), 1: (.0035, .0032, .0034), 2: (.075, .020, .0075), 3: (.62, .58, .56), 5: (.56, .46, .36), 6: (.0032, .0032, .0040), 7: (.040, .0155, .0080)}
if __name__ == '__main__':
    for n in map(int, sys.argv[1:]): sk = Skull(n); G = STYLE[n](sk, np.random.default_rng(5)); np.savez(f'{T}hair_{n}.npz', **{f'h{i}': g[0].astype('f4') for i, g in enumerate(G)}, **{f'r{i}': g[1].astype('f4') for i, g in enumerate(G)}, col=np.array(COLOUR[n])); print(n, 'hairline', round(sk.a0, 1), [g[0].shape[:2] for g in G])
