"""The small ones of kind.py: iguana, squirrel, and the cougar."""
import os

import numpy as np
from scipy.spatial import cKDTree

import kind_coat as C
import kind_kit as K
import kind_move as M
import kind_rig as R
from kind import refit
from kind_kit import bump, cells, cloud, ease, hairs, unit
from kinds_birds import along_way, mix

V3 = np.array


def off_line(P, line):
    """How far each place is from a line of (x, y, z, r) places, in radii, and how far along it the nearest place is."""
    L = V3(line, float)
    best, at = np.full(len(P), 1e9), np.zeros(len(P))
    for i in range(len(L) - 1):
        a, b = L[i, :3], L[i + 1, :3]
        d = b - a
        t = np.clip((P - a) @ d / (d @ d), 0, 1)
        q = np.linalg.norm(P - a - t[:, None] * d, axis=1) / (L[i, 3] + t * (L[i + 1, 3] - L[i, 3]))
        k = q < best
        best[k], at[k] = q[k], (i + t)[k]
    return best, at


def toes(sk, bone, side, rows, claw=0.010):
    """Long clawed toes: each row is a line of (x, y, z, radius) from inside the foot to the claw's root. One tube a toe; the claw's part
    is told apart by `kind` 2."""
    out = []
    for r in rows:
        r = V3(r, float)
        a = r[-1, :3] - r[-2, :3]
        a = unit(a)
        e = r[-1, :3]
        q = r.copy()
        t = C.tube(q, n=16, spokes=10)
        w = np.full(len(t[0]), 1.0)
        out.append((t[0], t[1], t[2], w))
        c = C.tube([np.r_[e - a * 0.003, r[-1, 3] * 0.80], np.r_[e + a * claw * 0.45 + V3([0, 0, 0.0012]), r[-1, 3] * 0.55], np.r_[e + a * claw - V3([0, 0, 0.0035]), r[-1, 3] * 0.10]], n=8, spokes=8)
        out.append((c[0], c[1], c[2], np.full(len(c[0]), 2.0)))
    t = C.joined(out)
    V = t[0].copy()
    F = t[1]
    if side < 0:
        V[:, 0] *= -1
        F = F[:, ::-1]
    W = np.zeros((len(V), len(sk)))
    W[:, sk.at[bone + (".L" if side > 0 else ".R")]] = 1
    return V, F, W, t[3]


EYE_L, EYE_R = (-.389, .200), (-.4035, .196)  # where the scan's eyes come to (y, z)


# ---- Iguana --------------------------------------------------------------------------------------------------------------

def iguana(x):
    import fast_simplification
    m = x.source("iguana")
    P = m["V"].astype(float) / 1000
    P = np.stack([-P[:, 1], P[:, 0], P[:, 2]], 1)
    F = m["F"]
    pic = K.image(m["dir"] + "/" + m["mats"][0]["colour"])[..., :3]
    # The lizard is cut off its board and branch: what lies near its own middle lines stays.
    tail = V3([(0.05, .029, .003, .030), (0.125, .039, -.006, .025), (0.2, .056, -.014, .021), (0.275, .076, -.017, .018), (0.35, .104, -.0165, .0165), (0.425, .135, -.020, .0155),
               (0.5, .163, -.0245, .0145), (0.575, .186, -.0275, .0125), (0.65, .205, -.0275, .0105), (0.725, .215, -.0265, .0095), (0.8, .2225, -.0245, .0085), (0.892, .2295, -.016, .007)])
    tail = tail[:, [1, 0, 2, 3]]
    trunk = [(-.015, -.29, .185, .055), (-.015, -.25, .155, .062), (-.008, -.2, .118, .066), (.002, -.15, .078, .066), (.010, -.1, .050, .060), (.022, -.05, .030, .050), (.028, 0, .012, .042), tuple(tail[0])]
    head = [(-.012, -.28, .20, .055), (.0, -.32, .222, .066), (.012, -.355, .235, .062), (.040, -.41, .25, .035)]
    lap = [(-.006, -.315, .19, .055), (-.002, -.33, .15, .062), (.0, -.35, .12, .050)]
    armL = [(.030, -.275, .165, .034), (.092, -.29, .125, .028), (.052, -.385, .068, .020)]
    armR = [(-.055, -.275, .165, .034), (-.140, -.285, .150, .028), (-.112, -.31, .088, .020)]
    legL = [(.035, -.045, .028, .036), (.130, -.070, .036, .030), (.127, -.035, -.026, .022)]
    legR = [(-.005, -.05, .028, .036), (-.108, -.052, .036, .030), (-.122, -.062, -.018, .022)]
    vc = np.zeros((len(P), 3), np.float32)
    vc[F.ravel()] = K.sample(pic, m["UV"].reshape(-1, 2).astype(np.float32))
    wood = (vc[:, 0] / np.maximum(vc[:, 2], 0.02) > 1.75) & (vc[:, 1] / np.maximum(vc[:, 0], 0.02) < 0.87)
    keep = np.zeros(len(P), bool)
    for ln in (trunk, head):
        keep |= off_line(P, ln)[0] < 1
    low = (P[:, 2] < 0.10) & (P[:, 1] < -0.17)
    keep &= ~(low & wood & (P[:, 0] < 0.02) & (off_line(P, trunk)[0] > 0.9))
    keep |= (off_line(P, lap)[0] < 1) & (P[:, 2] > 0.088)
    for ln in (armL, armR, legL, legR):
        d, t = off_line(P, ln)
        keep |= (d < 1.25) & (t < 1.10)
        if ln is armL:  # held forward on the branch: its stump would point the wrong way
            keep &= ~((d < 1.4) & (t > 0.02) & (P[:, 0] > 0.034) & (off_line(P, head)[0] > 0.9))
    ty = np.clip(P[:, 1], tail[0, 1], tail[-1, 1])
    tx, tz, tr = (np.interp(ty, tail[:, 1], tail[:, i]) for i in (0, 2, 3))
    board = np.interp(P[:, 1], [0.05, 0.2, 0.35, 0.5, 0.575, 0.65, 0.725, 0.8, 0.875], [-.041, -.0405, -.0355, -.0375, -.0385, -.0350, -.0330, -.0300, -.0290])
    keep |= (P[:, 1] > 0.0) & (P[:, 1] < tail[-1, 1]) & (np.abs(P[:, 0] - tx) < tr * 1.12) & (P[:, 2] > board)
    # The comb of spines stands higher than the back.
    mx = np.interp(P[:, 1], [-.33, -.28, -.2, -.1, -.05, 0, .05], [-.006, -.015, -.008, .010, .025, .029, .030])
    mz = np.interp(P[:, 1], [-.33, -.28, -.2, -.1, -.05, 0, .05], [.27, .22, .165, .095, .065, .05, .04])
    keep |= (P[:, 1] > -.33) & (P[:, 1] < .06) & (np.abs(P[:, 0] - mx) < 0.018) & (P[:, 2] > mz - 0.01) & (P[:, 2] < mz + 0.075)
    f = F[keep[F].all(1)]
    pc = C.pieces(P, f)
    f = f[pc == 0]
    u, g = np.unique(f, return_inverse=True)
    first, inv = C.welded(P[u], 7)
    g = inv[g.reshape(-1, 3)]
    g = g[(g[:, 0] != g[:, 1]) & (g[:, 1] != g[:, 2]) & (g[:, 0] != g[:, 2])]
    want = 62000
    V, F2 = fast_simplification.simplify(P[u][first].astype(np.float32), g.astype(np.int32), target_reduction=1 - want / len(g))
    V0, F2 = V.astype(float), F2.astype(int)
    p2 = C.pieces(V0, F2)
    F2 = F2[p2 == 0]
    u, g2 = np.unique(F2, return_inverse=True)
    V0, F2 = V0[u], g2.reshape(-1, 3)
    F2 = C.closed(V0, F2)
    # Bones as it was set up, then as it stands with us.
    J = {"cog": (.018, -.06, .034), "pelvis": (.024, -.035, .026), "spine01": (.018, -.07, .038), "spine02": (.002, -.145, .076), "spine03": (-.010, -.215, .128), "neck": (-.015, -.272, .175),
         "head": (-.008, -.305, .212), "jaw": (.010, -.348, .228)}
    for i, y in enumerate((0.05, 0.125, 0.2, 0.32, 0.45, 0.58, 0.71)):
        J["tail%02d" % (i + 1)] = (np.interp(y, tail[:, 1], tail[:, 0]), y, np.interp(y, tail[:, 1], tail[:, 2]))
    for s, a, l in ((".L", armL, legL), (".R", armR, legR)):
        for n, q in zip(("upperarm", "forearm", "hand"), a):
            J[n + s] = q[:3]
        for n, q in zip(("thigh", "shin", "foot"), l):
            J[n + s] = q[:3]
    was = R.Skel(R.LIZARD, J)
    j = lambda n: was.J[was.at[n]]
    sg = {}
    ch = ["pelvis", "tail01", "tail02", "tail03", "tail04", "tail05", "tail06", "tail07"]
    for a, b, r in zip(ch[:-1], ch[1:], (.045, .030, .026, .021, .018, .015, .012)):
        sg[a] = [(j(a), j(b), r)]
    sg["tail07"] = [(j("tail07"), tail[-1, :3], .009)]
    for a, b, r in (("pelvis", "spine01", .048), ("spine01", "spine02", .055), ("spine02", "spine03", .06), ("spine03", "neck", .055), ("neck", "head", .05)):
        sg.setdefault(a, []).append((j(a), j(b), r))
    sg["head"] = [(j("head"), (.012, -.355, .250), .045), ((.012, -.355, .250), (.034, -.40, .262), .03)]
    sg["jaw"] = [((.004, -.340, .212), (.033, -.395, .236), .016)]
    sg["neck"].append(((-.008, -.315, .185), (.0, -.345, .11), .035))  # the dewlap hangs from the throat
    for s in (".L", ".R"):
        for a, b, r in (("upperarm", "forearm", .026), ("forearm", "hand", .020), ("thigh", "shin", .030), ("shin", "foot", .022)):
            sg[a + s] = [(j(a + s) * 0.55 + j(b + s) * 0.45 if a in ("upperarm", "thigh") else j(a + s), j(b + s), r)]
    W = R.heat(V0, F2, was, sg, pull=1.2)
    sk = x.sk = R.Skel(R.LIZARD, {
        "cog": (0, -.06, .078), "pelvis": (0, -.02, .074), "spine01": (0, -.062, .078), "spine02": (0, -.146, .084), "spine03": (0, -.232, .092), "neck": (0, -.300, .108), "head": (0, -.340, .138),
        "jaw": (0, -.386, .150), "tail01": (0, .066, .062), "tail02": (0, .141, .047), "tail03": (0, .216, .036), "tail04": (0, .338, .025), "tail05": (0, .470, .0185), "tail06": (0, .602, .0145), "tail07": (0, .733, .0115),
        "upperarm.L": (.040, -.240, .092), "forearm.L": (.112, -.218, .086), "hand.L": (.122, -.283, .024), "thigh.L": (.030, -.030, .072), "shin.L": (.122, -.062, .082), "foot.L": (.130, .008, .022)})
    V = refit(V0, W, sk, was.J, {"all": 1.0, "upperarm": 1.05, "forearm": 1.05}, {"cog": "spine01", "pelvis": "spine01", "spine03": "neck", "jaw": "", "foot": "", "hand": ""})
    joints = np.zeros(len(V))
    for n in ("upperarm.L", "upperarm.R", "thigh.L", "thigh.R", "forearm.L", "forearm.R", "shin.L", "shin.R"):
        joints = np.maximum(joints, ease(0.040, 0.010, np.linalg.norm(V - sk.J[sk.at[n]], axis=1)))
    V = C.smooth(V, F2, 0.75 * joints, 6)
    flap = W[:, sk.at["neck"]] * ease(0.100, 0.085, V[:, 2])
    V[:, 2] = V[:, 2] * (1 - flap) + (0.095 - (0.095 - V[:, 2]) * 0.74) * flap
    # What is left of the arm that was cut off is drawn in, till the chest is whole.
    nub = ease(0.034, 0.046, V[:, 0]) * ease(-0.374, -0.360, V[:, 1]) * ease(-0.245, -0.262, V[:, 1]) * ease(0.098, 0.086, V[:, 2]) * (1 - W[:, sk.at["head"]])
    V = C.smooth(V, F2, nub, 160, 0.7)
    # Hands and feet of its own: long toes, the fourth hind one longest, every claw on the ground.
    parts = []
    hx, hy = .122, -.283
    fx, fy = .130, .008
    pad = 0.0052
    hand = [[(hx, hy + .006, .026, .0085), (hx + .002, hy - .010, .013, .0095), (hx + .004, hy - .024, pad, .0070)] + tl for tl in (
        [(hx - .012, hy - .034, .0060, .0042), (hx - .022, hy - .043, .0042, .0030)],
        [(hx - .006, hy - .045, .0066, .0042), (hx - .010, hy - .064, .0042, .0029)],
        [(hx + .006, hy - .050, .0068, .0042), (hx + .008, hy - .072, .0042, .0029)],
        [(hx + .018, hy - .046, .0066, .0042), (hx + .025, hy - .066, .0042, .0029)],
        [(hx + .024, hy - .032, .0060, .0040), (hx + .036, hy - .042, .0040, .0028)])]
    foot = [[(fx, fy + .006, .024, .0100), (fx + .003, fy - .008, .013, .0112), (fx + .006, fy - .026, .0062, .0085)] + tl for tl in (
        [(fx - .008, fy - .038, .0060, .0046), (fx - .017, fy - .047, .0044, .0032)],
        [(fx + .000, fy - .052, .0068, .0048), (fx - .003, fy - .072, .0044, .0031)],
        [(fx + .011, fy - .062, .0074, .0048), (fx + .013, fy - .092, .0044, .0031)],
        [(fx + .024, fy - .062, .0074, .0048), (fx + .036, fy - .098, .0044, .0031)],
        [(fx + .028, fy - .030, .0064, .0045), (fx + .046, fy - .042, .0042, .0030)])]
    # Forearms and shins too: the scan's were wrapped round its branch.
    for s in (1, -1):
        for a_, b_, line in (("upperarm", "forearm", [(.074, -.231, .090, .010), (.098, -.221, .090, .0165), (.1145, -.219, .083, .0165), (.119, -.236, .066, .0160), (.121, -.258, .045, .0125), (.122, -.276, .029, .0092), (.122, -.283, .023, .0085)]),
                             ("thigh", "shin", [(.082, -.050, .082, .012), (.108, -.060, .084, .0190), (.126, -.058, .077, .0190), (.130, -.043, .064, .0185), (.131, -.022, .046, .0145), (.1305, -.002, .029, .0105), (.130, .006, .021, .0098)])):
            if a_ == "upperarm" and s > 0:
                line = [(.030, -.240, .092, .020), (.055, -.236, .093, .0195), (.080, -.228, .092, .0175)] + line[1:]
            t = C.tube(line, n=34, spokes=22, tip=False)
            v, g_ = t[0].copy(), t[1]
            w = np.zeros((len(v), len(sk)))
            k = ease(0.045, -0.002, (v - sk.J[sk.at[b_ + ".L"]]) @ unit(sk.J[sk.at[b_ + ".L"]] - sk.J[sk.at[{"shin": "foot", "forearm": "hand"}[b_] + ".L"]]) + 0.022)
            sd = ".L" if s > 0 else ".R"
            w[:, sk.at[a_ + sd]], w[:, sk.at[b_ + sd]] = 1 - k, k
            if s < 0:
                v[:, 0] *= -1
                g_ = g_[:, ::-1]
            parts.append((v, g_, w, np.full(len(v), 3.0)))
    # Lids: a scaly ring round each eye, which sits where the scan's eye was.
    eyes = []
    for s, (ey, ez) in ((1, EYE_L), (-1, EYE_R)):
        nr = (np.hypot(V[:, 1] - ey, V[:, 2] - ez) < 0.005) & (W[:, sk.at["head"]] > 0.5)
        nr &= V[:, 0] * s > 0.0
        lk = unit(C.normals(V, F2)[nr].mean(0) * 0.6 + V3([0.7 * s, -0.15, 0.05]))
        e = V[nr].mean(0) - lk * 0.0036
        eyes.append((e, lk))
        a1 = unit(np.cross(lk, (0, 0, 1)))
        a2 = np.cross(a1, lk)
        g = np.linspace(0, 2 * np.pi, 25)
        ring = e + lk * 0.0042 + (np.cos(g)[:, None] * a1 * 0.0068 + np.sin(g)[:, None] * a2 * 0.0056)
        t = C.tube(np.c_[ring, np.full(25, 0.0021)], n=40, spokes=10, tip=False)
        w = np.zeros((len(t[0]), len(sk)))
        w[:, sk.at["head"]] = 1
        parts.append((t[0], t[1], w, np.full(len(t[0]), 4.0)))
    for s in (1, -1):
        parts += [toes(sk, "hand", s, hand, 0.009), toes(sk, "foot", s, foot, 0.011)]
    n0, nf = len(V), len(F2)
    VV, FF, WW, kd = [V], [F2], [W], [np.zeros(nf, int)]
    n = n0
    for q in parts:
        VV.append(q[0])
        FF.append(q[1] + n)
        WW.append(q[2])
        kd.append(q[3][q[1]].max(1).astype(int))
        n += len(q[0])
    V, F, W, kd = np.concatenate(VV), np.concatenate(FF), np.concatenate(WW), np.concatenate(kd)
    V00 = np.concatenate([V0, np.zeros((n - n0, 3))])
    N = C.normals(V, F)
    c = V[F].mean(1)
    hw = (W[:, sk.at["head"]] + W[:, sk.at["jaw"]])[F].mean(1)
    fo = np.where(hw > 0.5, 2.2, np.where(kd > 0, np.where(kd == 4, 4.0, 1.7), np.where(c[:, 1] > 0.35, 1.3, 1.0)))
    UV = C.unwrap(V, F, fo)
    mp = C.Map(V, F, UV, N, x.size)
    p, kk = mp.p, kd[mp.f]
    one = np.ones(len(p), np.float32)
    # The maker's colours, read where each spot was on the scan.
    f = m["F"][keep[m["F"]].all(1)]
    fu = m["UV"][keep[m["F"]].all(1)]
    rng = np.random.default_rng(1)
    ar = np.linalg.norm(np.cross(P[f[:, 1]] - P[f[:, 0]], P[f[:, 2]] - P[f[:, 0]]), axis=1)
    pick = rng.choice(len(f), 1600000, p=ar / ar.sum())
    b = rng.random((len(pick), 2))
    b[b.sum(1) > 1] = 1 - b[b.sum(1) > 1]
    B = np.c_[1 - b.sum(1), b]
    sp = np.einsum("nc,nck->nk", B, P[f[pick]])
    sc = K.sample(pic, np.einsum("nc,nck->nk", B, fu[pick]).astype(np.float32)) ** 2.2
    base = np.zeros((len(p), 3), np.float32)
    k = kk == 0
    d, i = cKDTree(sp).query(mp.of(V00)[k], k=4, workers=-1)
    w = 1 / (d + 2e-4) ** 2
    base[k] = np.einsum("nc,nck->nk", w / w.sum(1, keepdims=True), sc[i])
    w1, w2, w3 = cloud(p, 0.10, 3, 1), cloud(p, 0.018, 3, 2), cloud(p, 0.004, 2, 3)
    olive = V3([0.215, 0.225, 0.085], np.float32) * (1 + 0.22 * w2)[:, None]
    near = base[k][::50]
    leaf = np.median(near[(near[:, 1] > near[:, 0] * 0.98)], 0)
    chalk = np.maximum(mp.of(np.r_[nub, np.zeros(n - n0)]) > 0.35, ease(0.24, 0.12, (base.max(1) - base.min(1)) / np.maximum(base.max(1), 1e-3)) * ease(0.06, 0.12, base.max(1))) * (kk == 0)
    base = base * (1 - chalk[:, None]) + leaf * (1 + 0.2 * w2)[:, None] * chalk[:, None]
    limb = np.clip(ease(0.055, 0.020, p[:, 2]) + 0.25 * w2, 0, 1)
    for q_ in (3, 4):
        s_ = kk == q_
        base[s_] = (leaf * (1 + 0.20 * w2 + 0.15 * w1)[:, None] * (1 - 0.35 * (kk == 4))[:, None])[s_]
    s_ = kk == 3
    base[s_] = mix(base, (0.30, 0.235, 0.075), 0.7 * limb)[s_]
    k = (kk == 0) | (kk >= 3)
    base[~k] = mix(olive, (0.30, 0.235, 0.075), np.clip(0.5 + 0.4 * w1, 0, 1))[~k]
    lum = base @ V3([0.3, 0.59, 0.11], np.float32)
    # The mount had greyed: some of the living green comes back, the spines and throat keep their orange.
    green = ease(0.90, 1.04, base[:, 1] / np.maximum(base[:, 0], 1e-3))
    base = base * (1 + (V3([0.98, 1.12, 0.74], np.float32) - 1) * green[:, None]) * 1.08
    base = lum[:, None] * 1.1 + (base - lum[:, None] * 1.1) * 1.10
    # Scales in rows: small on the back and limbs, larger on the head, long plates on the tail and toes.
    hd = mp.of(W[:, sk.at["head"]] + W[:, sk.at["jaw"]])
    tl = ease(0.10, 0.25, p[:, 1]) * (kk == 0)
    size = 0.0026 * one * (1 - 0.0 * hd) + 0.0016 * hd + 0.0012 * tl - 0.0004 * ease(0.09, 0.05, p[:, 2]) * (1 - tl)
    q = p * (1 + (V3([1, 0.72, 1], np.float32) - 1) * (tl[:, None]))
    cl = cells(q, size, 41)
    dome = np.clip(cl[:, 1] * 1.9, 0, 1)
    rows = np.abs(np.mod(p[:, 1] / 0.0042 + 0.25 * w3, 1) - 0.5) * 2
    dome = np.where(kk == 1, 0.5 * dome + 0.5 * np.clip(rows * 2, 0, 1), dome)
    col = base * (0.62 + 0.42 * dome)[:, None] * (0.90 + 0.20 * cl[:, 2:3]) * (1 + 0.10 * w2 + 0.05 * w3)[:, None]
    hgt = 0.00042 * dome * (1 + 0.6 * hd) + 0.0003 * np.clip(lum / np.maximum(0.02, np.median(lum)) - 1, -0.8, 0.8)
    rgh = 0.60 - 0.10 * dome
    cw = kk == 2
    st = hairs(p, mp.n, along_way(mp, np.tile(V3([0.2, -1, 0], np.float32), (len(p), 1))), 0.0006 * one, 0.008 * one, 12, 6)[:, 0] - 0.5
    col[cw] = (V3([0.075, 0.058, 0.040], np.float32) * (1 + 1.4 * st + 0.3 * w2)[:, None])[cw]
    hgt[cw], rgh[cw] = 0.0002 * st[cw], 0.36
    x.part(C.flat(V, F, UV, N, W), x.material("Skin", mp.write(x.stem("Skin"), K.unlin(col), hgt, rgh)))
    # Eyes: where the scan's eyes sat.
    mm = x.material("Eye", {"colour": C.iris(x.stem("Eye_Color.jpg"), (0.62, 0.40, 0.16), (0.34, 0.16, 0.06), ("round", 0.34), reach=0.80, white=(0.10, 0.09, 0.05), rim=0.08), "gloss": 0.06})
    for e, lk in eyes:
        EV, EF, EU, EN = C.eyeball(e, 0.0066, lk)
        w = np.zeros((len(EV), len(sk)))
        w[:, sk.at["head"]] = 1
        x.part(C.flat(EV, EF, EU, EN, w), mm)
    x.clips = M.lizard_clips(sk, V[::9], W[::9], walk=dict(seconds=1.30, stride=0.135, duty=0.66, lift=0.020, bend=9.0), run=dict(seconds=0.46, stride=0.19, duty=0.46, lift=0.028, bend=13.0, high=0.012, tail=9.0), belly=0.012)




# ---- Squirrel ------------------------------------------------------------------------------------------------------------

def fur(m, lie, thick, long_, seed, steps=16):
    """Short hair on a map: how light each hair is (about -1.5..1.5) and the tone of its lock."""
    one = np.ones(len(m.p), np.float32)
    h = hairs(m.p, m.n, lie, thick * one, long_ * one, steps, seed)
    return np.clip(K.even(h[:, 0]) * 0.8, -1.7, 1.7), np.clip(K.even(h[:, 1]) * 0.8, -1.7, 1.7)


RACCOON = {"pelvis": "_rootJoint", "spine01": "Spine1_01", "spine02": "Spine3_03", "spine03": "Spine4_04", "neck01": "Neck1_05", "neck02": "Neck2_06", "head": "Head_07", "jaw": "Jaw_08",
           "scapula.L": "L_Shoulder_018", "upperarm.L": "L_Arm_019", "forearm.L": "L_Elbow_020", "hand.L": "L_Wrist_00", "frontpaw.L": "L_Hand_021", "scapula.R": "R_Shoulder_013", "upperarm.R": "R_Arm_014", "forearm.R": "R_Elbow_015",
           "hand.R": "R_Wrist_016", "frontpaw.R": "R_Hand_017", "thigh.L": "L_Hip_033", "shin.L": "L_Knee_034", "foot.L": "L_Ankle_035", "hindpaw.L": "L_Foot_036", "thigh.R": "R_Hip_028", "shin.R": "R_Knee_029", "foot.R": "R_Ankle_030",
           "hindpaw.R": "R_Foot_031"}


def squirrel(x):
    m = x.source("rat")
    V, F = m["V"].astype(float), m["F"]
    pc = C.pieces(V, F)
    side = {}
    for s, k in ((1, 19), (-1, 21)):
        q = V[np.unique(F[pc == k])]
        side[s] = ((q.min(0) + q.max(0)) / 2, np.ptp(q, 0).max() / 2)
    f = F[pc < 19]
    c = V[f].mean(1)
    f = f[c[:, 1] < 0.232]  # its bare tail goes
    u, f = np.unique(f, return_inverse=True)
    f = f.reshape(-1, 3)
    V = V[u]
    claws = pc[pc < 19][c[:, 1] < 0.232] > 0
    # Its lower hind legs are a folded lump: they go, the feet stay, and legs of our own join them.
    c = V[f].mean(1)
    ax = np.abs(c[:, 0])
    foot = (c[:, 1] < 0.128) & (c[:, 1] > 0.05) & (c[:, 2] < 0.036) & (ax > 0.03) & (ax < 0.088)
    lump = (ax > 0.042) & (c[:, 2] < 0.056) & (c[:, 1] > 0.09) & (c[:, 1] < 0.185) & ~foot
    f, claws, foot = f[~lump], claws[~lump], foot[~lump]
    ends = np.zeros(len(V), bool)
    ends[f[foot]] = True
    n1 = len(f)
    f = C.closed(V, f)
    claws = np.r_[claws, np.zeros(len(f) - n1, bool)]
    was = R.Skel(R.QUAD, {"cog": (0, .10, .15), "pelvis": (0, .15, .155), "spine01": (0, .105, .165), "spine02": (0, .045, .165), "spine03": (0, -.02, .155), "neck01": (0, -.075, .145), "neck02": (0, -.110, .140),
                         "head": (0, -.150, .135), "jaw": (0, -.195, .090), "tail01": (0, .20, .125), "tail02": (0, .235, .09), "tail03": (0, .29, .04), "tail04": (0, .36, .03), "tail05": (0, .43, .03), "ear.L": (.055, -.140, .165),
                         "scapula.L": (.025, -.040, .150), "upperarm.L": (.052, -.062, .108), "forearm.L": (.056, -.030, .052), "hand.L": (.047, -.095, .014), "frontpaw.L": (.044, -.122, .006),
                         "thigh.L": (.055, .125, .125), "shin.L": (.075, .070, .068), "foot.L": (.061, .136, .020), "hindpaw.L": (.062, .097, .007)})
    j = lambda n: was.J[was.at[n]]
    sg = {}
    for a, b, r in (("pelvis", "spine01", .075), ("spine01", "spine02", .075), ("spine02", "spine03", .07), ("spine03", "neck01", .06), ("neck01", "neck02", .05), ("neck02", "head", .05)):
        sg[a] = [(j(a), j(b), r)]
    sg["pelvis"].append((j("pelvis"), (0, .20, .13), .06))
    sg["tail01"] = [((0, .215, .11), (0, .25, .08), .025)]
    sg["head"] = [((0, -.155, .13), (0, -.23, .105), .045), ((0, -.23, .105), (0, -.30, .085), .02)]
    sg["jaw"] = [((0, -.215, .068), (0, -.285, .066), .010)]
    for s in (".L", ".R"):
        o = 1 if s == ".L" else -1
        e = V3([.075 * o, -.130, .215])
        sg["ear" + s] = [(j("ear" + s) + V3([0.004 * o, 0, .012]), e, .022)]
        sd = (lambda U: U[:, 0] > 0.012) if o > 0 else (lambda U: U[:, 0] < -0.012)
        lo = (lambda U: (U[:, 0] > 0.0) & (U[:, 2] < 0.05)) if o > 0 else (lambda U: (U[:, 0] < 0.0) & (U[:, 2] < 0.05))
        sg["upperarm" + s] = [(j("upperarm" + s), j("forearm" + s), .032, sd)]
        sg["forearm" + s] = [(j("forearm" + s), j("hand" + s), .020, sd)]
        sg["hand" + s] = [(j("hand" + s), j("frontpaw" + s), .013, lo)]
        sg["frontpaw" + s] = [(j("frontpaw" + s), j("frontpaw" + s) + V3([0, -.05, 0]), .013, lo)]
        sg["thigh" + s] = [(j("thigh" + s), j("shin" + s), .045, sd)]
        sg["shin" + s] = [(j("shin" + s), j("foot" + s), .025, sd)]
        sg["foot" + s] = [(j("foot" + s), j("hindpaw" + s), .015, lo)]
        sg["hindpaw" + s] = [(j("hindpaw" + s), j("hindpaw" + s) + V3([0, -.05, 0]), .013, lo)]
    W = R.heat(V, f, was, sg, pull=2.0)
    for q, o in ((".L", 1), (".R", -1)):
        k = ends & (V[:, 0] * o > 0)
        W[k] = 0
        a = ease(0.112, 0.092, V[k, 1])
        W[k, was.at["foot" + q]], W[k, was.at["hindpaw" + q]] = 1 - a, a
        k = ~ends
        W[k, was.at["thigh" + q]] += W[k][:, [was.at["shin" + q], was.at["foot" + q], was.at["hindpaw" + q]]].sum(1)
        W[np.ix_(k, [was.at["shin" + q], was.at["foot" + q], was.at["hindpaw" + q]])] = 0
    S = 0.49
    sk = x.sk = R.Skel(R.QUAD, {
        "cog": (0, .045, .075), "pelvis": (0, .070, .076), "spine01": (0, .050, .085), "spine02": (0, .021, .091), "spine03": (0, -.010, .090), "neck01": (0, -.034, .092), "neck02": (0, -.045, .101), "head": (0, -.056, .114),
        "jaw": (0, -.074, .094), "tail01": (0, .100, .064), "tail02": (0, .121, .090), "tail03": (0, .122, .128), "tail04": (0, .112, .166), "tail05": (0, .122, .200), "ear.L": (.0235, -.052, .1335),
        "scapula.L": (.011, -.018, .086), "upperarm.L": (.0235, -.026, .067), "forearm.L": (.0255, -.008, .038), "hand.L": (.0215, -.034, .0085), "frontpaw.L": (.0205, -.047, .0035),
        "thigh.L": (.0265, .062, .062), "shin.L": (.0330, .032, .038), "foot.L": (.0300, .077, .0115), "hindpaw.L": (.0295, .048, .0040)})
    V = refit(V, W, sk, was.J, {"all": S * V3([.86, 1, 1]), "head": S * 1.10, "jaw": S, "ear": S * V3([.72, .60, .66]), "neck01": S * 1.02, "neck02": S * 1.06, "thigh": S * V3([0.92, 1.16, 1.16]), "shin": S * 1.05, "pelvis": S * V3([.82, 1, 1]), "forearm": S * 1.05},
              {"cog": "spine01", "pelvis": "spine01", "spine03": "neck01", "head": "", "jaw": "", "ear": "", "frontpaw": "", "hindpaw": "", "tail01": ""})
    hd = W[:, [sk.at["head"], sk.at["jaw"], sk.at["ear.L"], sk.at["ear.R"]]].sum(1)
    hj = sk.J[sk.at["head"]]
    # A short round face: the snout drawn in and deepened, the brow raised.
    eyes = {s: (hj + (side[s][0] - j("head")) * S * 1.10, side[s][1] * S * 1.10) for s in (1, -1)}
    def face(P, w):
        P = P.copy()
        y = P[:, 1] - hj[1]
        k = ease(-0.030, -0.075, y) * w
        P[:, 1] = P[:, 1] - np.minimum(y + 0.030, 0) * 0.40 * w
        P[:, 2] += k * (-0.004) + w * 0.0055 * bump(-0.034, 0.030, y) * ease(hj[2] - 0.010, hj[2] + 0.012, P[:, 2])
        P[:, 0] *= 1 + 0.10 * w * bump(-0.03, 0.035, y)
        P[:, 2] -= 0.0045 * w * bump(-0.040, 0.025, y) * ease(hj[2] - 0.012, hj[2] - 0.028, P[:, 2])
        return P
    V = face(V, hd)
    for s in (1, -1):
        e, r = face(eyes[s][0][None], np.ones(1))[0], eyes[s][1]
        # The rat's eyes stand out like beads and are too big: the socket drawn together round a smaller one.
        lk = unit(V3([s, -0.42, 0.18]))
        q = V - e
        d = np.linalg.norm(q, axis=1)
        k = 0.60 + 0.40 * ease(r * 1.05, r * 2.6, d)
        V = np.where((d < r * 2.6)[:, None], e + q * k[:, None] - lk * (0.0016 * ease(r * 2.2, r * 0.9, d))[:, None], V)
        eyes[s] = (e - lk * 0.0004, r * 0.60)
    W = R.loose(V, f, sk, W, far=0.11)
    pc = C.pieces(V, f)
    k = np.unique(f[pc == np.bincount(pc).argmax()])
    for q in (".L", ".R"):  # the leg itself is a piece of its own: the body's skin over it goes half as far
        a = 0.5 * W[k, sk.at["thigh" + q]]
        W[k, sk.at["thigh" + q]] -= a
        W[k, sk.at["pelvis"]] += a
    for i in np.unique(pc):  # every claw of a hind foot goes with that foot
        k = np.unique(f[pc == i])
        if np.ptp(V[k], 0).max() < 0.012 and 0.02 < V[k, 1].mean() < 0.08 and V[k, 2].max() < 0.012:
            W[k] = 0
            W[k, sk.at["hindpaw" + (".L" if V[k, 0].mean() > 0 else ".R")]] = 1
    for q, o in ((".L", 1), (".R", -1)):
        # The haunch is a ball round the hip joint, so however far the leg swings back it stays in the body and tears nothing.
        t = C.tube([(.0205, .076, .074, .003), (.0215, .072, .071, .0105), (.0240, .063, .063, .0175), (.0268, .053, .054, .0180), (.0300, .043, .045, .0145), (.0322, .036, .038, .0105),
                    (.0324, .042, .030, .0088), (.0318, .056, .0215, .0078), (.0310, .070, .0150, .0060), (.0302, .0775, .0115, .0054), (.0298, .073, .0072, .0050), (.0296, .062, .0064, .0052), (.0296, .054, .0060, .0045)], n=52, spokes=20)
        w = np.zeros((len(t[0]), len(sk)))
        knee, heel = (np.linalg.norm(t[0] - sk.J[sk.at[b + ".L"]], axis=1) for b in ("shin", "foot"))
        ring = np.round(t[3] * 51).astype(int)
        ik, ih = (int(np.argmin([d[ring == i].mean() for i in range(52)])) for d in (knee, heel))
        a, b = ease(ik - 4, ik + 4, ring), ease(ih - 3, ih + 3, ring)
        w[:, sk.at["thigh" + q]], w[:, sk.at["shin" + q]], w[:, sk.at["foot" + q]] = 1 - a, a * (1 - b), a * b
        v = t[0] * V3([o, 1, 1])
        f = np.concatenate([f, (t[1] if o > 0 else t[1][:, ::-1]) + len(V)])
        V, W = np.concatenate([V, v]), np.concatenate([W, w])
        claws, hd = np.r_[claws, np.zeros(len(t[1]), bool)], np.r_[hd, np.zeros(len(v))]
    # A new tail core for the long hair to grow from.
    tl = [(0, .088, .062, .0090), (0, .106, .068, .0080), (0, .121, .090, .0066), (0, .122, .128, .0056), (0, .112, .166, .0048), (0, .122, .200, .0038), (0, .147, .214, .0022)]
    tc = C.tube(tl, n=60, spokes=14)
    tw = np.zeros((len(tc[0]), len(sk)))
    sg = {"tail%02d" % i: [(sk.J[sk.at["tail%02d" % i]], sk.J[sk.at["tail%02d" % (i + 1)]] if i < 5 else (0, .147, .214), .01)] for i in range(1, 6)}
    sg["pelvis"] = [((0, .070, .066), (0, .094, .064), .010)]
    tw = R.heat(tc[0], tc[1], sk, sg, pull=1.0)
    n0, nf = len(V), len(f)
    V, F, W = np.concatenate([V, tc[0]]), np.concatenate([f, tc[1] + n0]), np.concatenate([W, tw])
    tail = np.r_[np.zeros(nf, bool), np.ones(len(tc[1]), bool)]
    claws = np.r_[claws, np.zeros(len(tc[1]), bool)]
    N = C.normals(V, F)
    c = V[F].mean(1)
    hf = np.r_[hd, np.zeros(len(tc[0]))][F].mean(1)
    pw = W[:, [sk.at[b + s] for b in ("hand", "frontpaw", "foot", "hindpaw") for s in (".L", ".R")]].sum(1) * ease(0.020, 0.012, V[:, 2])
    UV = C.unwrap(V, F, np.where(hf > 0.5, 2.0, np.where((pw[F].mean(1) > 0.4), 2.0, 1.0)))
    mp = C.Map(V, F, UV, N, x.size)
    p, n = mp.p, mp.n
    one = np.ones(len(p), np.float32)
    h_, paw, ear = mp.of(np.r_[hd, np.zeros(len(tc[0]))]), mp.of(pw), mp.of(W[:, sk.at["ear.L"]] + W[:, sk.at["ear.R"]])
    way = np.stack([0.25 * np.sign(p[:, 0]) * ease(0, .02, np.abs(p[:, 0])), one, -0.45 * one], 1)
    limb = mp.of(W[:, [sk.at[b + s] for b in ("forearm", "hand", "shin") for s in (".L", ".R")]].sum(1))
    way = (way * (1 - limb[:, None]) + V3([0, 0.2, -1]) * limb[:, None]).astype(np.float32)
    way = np.where(ear[:, None] > 0.5, V3([0, 0.25, 1], np.float32), way)
    lie = along_way(mp, way)
    hr, lock = fur(mp, lie, 0.00030, 0.0075, 3)
    w1, w2, w3 = cloud(p, 0.030, 3, 1), cloud(p, 0.007, 3, 2), cloud(p, 0.0016, 2, 3)
    # Red squirrel: rust back with dark and pale tips, cream-white below, pale ring round the eye.
    red = mix(np.tile(V3([0.30, 0.115, 0.040], np.float32), (len(p), 1)), (0.46, 0.235, 0.105), np.clip(0.35 + 0.35 * lock + 0.2 * w1, 0, 1))
    red = mix(red, (0.075, 0.035, 0.020), np.clip(-0.2 - 0.55 * hr + 0.25 * bump(0, 0.018, p[:, 0]), 0, 0.75))
    red = mix(red, (0.62, 0.44, 0.27), np.clip(0.55 * hr - 0.45, 0, 0.5))
    white = V3([0.70, 0.62, 0.50], np.float32) * (0.86 + 0.13 * hr + 0.10 * lock)[:, None]
    under = ease(-0.25, -0.60, n[:, 2] + 0.12 * w2 + 0.10 * lock) * (1 - ear) * ease(0.027, 0.020, np.abs(p[:, 0]) + 0.002 * w2)
    belly = np.clip(under * ease(0.030, 0.040, p[:, 2]) * (1 - limb), 0, 1)
    chin = h_ * ease(hj[2] - 0.0225, hj[2] - 0.0275, p[:, 2] + 0.0015 * w2) * (1 - ear)
    red = mix(red, (0.40, 0.21, 0.095), 0.55 * h_ * ease(hj[1] - 0.028, hj[1] - 0.040, p[:, 1]))
    chest = bump(0, 0.021, p[:, 0]) * ease(-0.028, -0.040, p[:, 1]) * ease(0.095, 0.080, p[:, 2]) * ease(0.030, 0.045, p[:, 2])
    k = np.clip(np.maximum(np.maximum(belly, chin), chest), 0, 1)
    col = red * (1 - k[:, None]) + white * k[:, None]
    hgt = 0.00010 * hr + 0.00012 * lock * (1 - 0.6 * h_)
    rgh = 0.68 - 0.04 * hr
    for s in (1, -1):
        d = np.linalg.norm(p - eyes[s][0], axis=1) / eyes[s][1]
        ring = ease(1.80, 1.45, d + 0.10 * w2)
        col = mix(col, (0.62, 0.44, 0.27), 0.75 * ring)
        dark = ease(1.42, 1.20, d)
        col = mix(col, (0.018, 0.013, 0.012), dark)
        rgh = rgh * (1 - dark) + 0.35 * dark
    # The naked places: nose, inside of the ears, hands and feet.
    tip = V[:n0][V[:n0, 1].argmin()]
    nose = ease(0.0062, 0.0040, np.linalg.norm(p - tip - V3([0, 0.0012, 0]), axis=1)) * h_
    gr = cells(p, 0.0006 * one, 5)
    col = mix(col, (0.105, 0.050, 0.044), nose) * (1 - 0.35 * nose * ease(0.35, 0, gr[:, 1]))[:, None]
    inner = ear * ease(0.05, 0.45, -n[:, 1] * 0.6 + np.sign(p[:, 0]) * n[:, 0] * 0.65)
    col = mix(col, (0.55, 0.30, 0.22), 0.75 * inner * np.clip(0.8 - 0.35 * hr, 0, 1))
    col *= (1 - 0.55 * inner * ease(hj[2] + 0.034, hj[2] + 0.022, p[:, 2]))[:, None]
    pad = ease(0.35, 0.8, paw + 0.15 * w2) * ease(0.020, 0.010, p[:, 2])
    skin = V3([0.21, 0.115, 0.080], np.float32) * (1 + 0.18 * w2 + 0.10 * w3)[:, None]
    wr = np.abs(np.mod(p[:, 1] / 0.0016 + 0.4 * w3, 1) - 0.5) * 2
    thin = np.clip(0.35 + 0.45 * hr, 0, 1) * ease(0.0, 0.6, n[:, 2])
    skin = mix(skin, (0.33, 0.15, 0.06), 0.65 * thin)
    col = col * (1 - pad[:, None]) + skin * pad[:, None]
    hgt = hgt * (1 - pad) + pad * (0.00012 * hr * thin + 0.00016 * wr)
    cl = claws[mp.f]
    col[cl] = V3([0.030, 0.022, 0.018], np.float32) * (1 + 0.4 * w3)[cl][:, None]
    rgh = np.where(cl, 0.35, rgh * (1 - 0.7 * nose) + 0.35 * 0.7 * nose)
    t_ = tail[mp.f]
    col[t_] = (V3([0.10, 0.042, 0.020], np.float32) * (1 + 0.3 * hr)[:, None])[t_]
    x.part(C.flat(V, F, UV, N, W), x.material("Skin", mp.write(x.stem("Skin"), K.unlin(col), hgt, rgh)))
    mm = x.material("Eye", {"colour": C.iris(x.stem("Eye_Color.jpg"), (0.10, 0.050, 0.025), (0.045, 0.020, 0.012), ("round", 0.62), reach=0.93, white=(0.03, 0.018, 0.015), rim=0.05), "gloss": 0.05})
    for s in (1, -1):
        e, r = eyes[s]
        lk = unit(V3([s, -0.42, 0.18]))
        EV, EF, EU, EN = C.eyeball(e - lk * r * 0.24, r * 1.12, lk)
        w = np.zeros((len(EV), len(sk)))
        w[:, sk.at["head"]] = 1
        x.part(C.flat(EV, EF, EU, EN, w), mm)
    # The coat's soft edge, the ear tufts, the whiskers and the brush.
    sheet = C.atlas(x.stem("Fur"), [((0.40, 0.235, 0.145), (0.66, 0.43, 0.27), dict(hair=46, thick=2.2)), ((0.78, 0.72, 0.64), (0.92, 0.88, 0.80), dict(hair=46, thick=2.2)),
                                    ((0.42, 0.21, 0.11), (0.80, 0.55, 0.36), dict(hair=70, thick=1.9, tight=0.9, wave=0.05, short=0.6)), ((0.22, 0.10, 0.06), (0.60, 0.33, 0.19), dict(hair=60, thick=1.9, tight=0.9, wave=0.06, short=0.6))], cols=8)
    hm = x.material("Fur", sheet)
    rng = np.random.default_rng(3)
    ef = (W[:, sk.at["ear.L"]] + W[:, sk.at["ear.R"]])[F].mean(1)
    pf = pw[F].mean(1)
    near = np.minimum(*[np.linalg.norm(c - eyes[s][0], axis=1) / eyes[s][1] for s in (1, -1)])
    soft = ~tail & ~claws & (pf < 0.25) & (c[:, 2] > 0.012) & (near > 1.75) & (ef < 0.4) & ~((hf > 0.5) & (c[:, 1] < eyes[1][0][1] - 0.006))
    fi, B = C.roots(V, F, np.where(soft, 170000, 0))
    r = np.einsum("nc,nck->nk", B, V[F[fi]])
    nr = np.einsum("nc,nck->nk", B, N[F[fi]])
    lb = W[:, [sk.at[b + s] for b in ("forearm", "hand", "shin") for s in (".L", ".R")]].sum(1)[F[fi]].mean(1)
    wy = np.stack([0.25 * np.sign(r[:, 0]), np.ones(len(r)), -0.45 * np.ones(len(r))], 1) * (1 - lb[:, None]) + V3([0, 0.2, -1]) * lb[:, None] + 0.15 * rng.normal(size=(len(r), 3))
    hh = hf[fi]
    low = ((nr[:, 2] < -0.42) & (lb < 0.3) & (np.abs(r[:, 0]) < 0.0235) & (r[:, 2] > 0.030)) | ((np.abs(r[:, 0]) < 0.017) & (r[:, 1] < -0.036) & (r[:, 2] < 0.090)) | ((hh > 0.5) & (r[:, 2] < hj[2] - 0.024))
    ln = (0.0085 - 0.0035 * hh - 0.002 * lb) * rng.uniform(0.8, 1.2, len(r))
    x.part(C.locks(V, F, N, W, fi, B, wy, ln, 0.0052 * rng.uniform(0.8, 1.2, len(r)), low.astype(int), sheet, lift=0.10, fall=0.08, gap=0.0004 + 0.0011 * rng.random(len(r)), segs=2, hold=0.5, thin=0.2), hm)
    fi, B = C.roots(V, F, np.where((ef > 0.6) & (c[:, 2] > hj[2] + 0.027), 260000, 0))
    x.part(C.locks(V, F, N, W, fi, B, np.tile(V3([0, 0.25, 1.0]), (len(fi), 1)), 0.0150, 0.0034, 2, sheet, lift=0.12, fall=-0.1, gap=0.0002, segs=2, thin=0.8), hm)
    fi, B = C.roots(V, F, np.where(tail & (c[:, 2] > 0.068), 330000, 0))
    r = np.einsum("nc,nck->nk", B, V[F[fi]])
    line = C.spline(V3(tl), 80)[0][:, :3]
    d = unit(np.gradient(line, axis=0))
    i = cKDTree(line).query(r)[1]
    s_ = i / 79.0
    wy = d[i] * 1.0 + 0.25 * rng.normal(size=(len(r), 3))
    ln = 0.047 * (0.55 + 0.45 * np.sin(np.pi * np.clip(0.15 + 0.85 * s_, 0, 1)) + 0.15 * s_) * rng.uniform(0.75, 1.2, len(r))
    row = np.where(rng.random(len(r)) < 0.30, 3, 2)
    x.part(C.locks(V, F, N, W, fi, B, wy, ln, 0.0110 * rng.uniform(0.8, 1.2, len(r)), row, sheet, lift=0.85, fall=0.02, gap=0.0, segs=3, hold=0.55, thin=0.25, curl=0.04), hm)
    ws = []
    for s in (1, -1):
        for a in range(9):
            o = tip + V3([s * (0.0052 + 0.0006 * (a % 3)), 0.0085 + 0.0016 * (a // 3), -0.0045 + 0.0022 * (a % 3)])
            g = V3([s * (0.9 + 0.1 * rng.random()), 0.75 + 0.3 * rng.random(), 0.35 * (a % 3 - 1) + 0.1 * rng.normal()])
            g = unit(g) * rng.uniform(0.026, 0.040)
            q = C.tube([np.r_[o, 0.00016], np.r_[o + g * 0.5 + V3([0, 0, 0.0015]), 0.00011], np.r_[o + g - V3([0, 0, 0.003]), 0.00004]], n=8, spokes=4)
            w = np.zeros((len(q[0]), len(sk)))
            w[:, sk.at["head"]] = 1
            uv = np.full((len(q[1]), 3, 2), [4 / 1024, 4 / 1024], np.float64)
            ws.append(C.flat(q[0], q[1], uv, C.normals(q[0], q[1]), w))
    x.part(C.merged(ws), mm)
    x.clips = M.small_clips(sk, V[::7], W[::7])
    run = R.Donor(os.path.join(x.a.donors, "Raccoon.glb"))  # a small climber's real bounding run; a squirrel bounds even when it takes its time
    clip = run.j["animations"][0]["name"]
    for n, kw, up in (("Walk", dict(pairs=(0.03, 0.10), pace=1.45, bend=1.1, stride=0.62, lift=1.2, turns={"spine": 1.6, "pelvis": 1.4, "neck": 0.9, "head": 0.5}), 0.6),
                      ("Gallop", dict(pairs=(0.03, 0.10), pace=1.9, bend=1.35, lift=1.5, turns={"spine": 2.3, "pelvis": 1.9, "neck": 1.0, "head": 0.5}), 1.0)):
        c = x.clips[n] = R.followed(sk, run, clip, RACCOON, poles={"thigh": (0, -1, -0.3), "upperarm": (0, 1, 0.2)}, **kw)
        M.stream(c, up)
