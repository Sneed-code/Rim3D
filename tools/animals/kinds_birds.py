"""The birds of kind.py: cassowary, rooster, hen."""
import numpy as np

import kind_coat as C
import kind_kit as K
import kind_move as M
import kind_rig as R
from kind import refit
from kind_kit import bump, cells, cloud, ease, hairs, unit

V3 = np.array


def mix(a, b, t):
    return a * (1 - t[:, None]) + V3(b, np.float32) * t[:, None]


def along_way(m, way):
    """A direction of lying hair or feathers at each texel, kept in the skin."""
    w = way - m.n * np.sum(way * m.n, 1)[:, None]
    return unit(w).astype(np.float32)


# ---- Cassowary -----------------------------------------------------------------------------------------------------------

EMU = {"cog": "ROOTSHJnt_76", "spine": "spline_02SHJnt_25", "neck01": "neck_01SHJnt_17", "neck02": "neck_02SHJnt_16", "neck03": "neck_04SHJnt_14",
       "neck04": "neck_05SHJnt_13", "head": "neck_TopSHJnt_12", "jaw": "head_JawSHJnt_2", "tail": "tail_01_01SHJnt_66", "wing": "Emu_wing2_01_01SHJnt",
       "thigh": "Emu_hip_AuxSHJnt", "shin": "Emu_leg_HipSHJnt", "foot": "Emu_leg_KneeSHJnt", "paw": "Emu_leg_AnkleSHJnt", "toeA": "Emu_toes_02_01SHJnt",
       "toeAtip": "Emu_toes_02_02SHJnt", "toeB": "Emu_toes_01_01SHJnt", "toeC": "Emu_toes_03_01SHJnt"}


def emu_bone(b, at):
    s = ".L" if b.startswith("l_") else ".R" if b.startswith("r_") else ""
    if "leg_a" in b:
        return "cog"
    if "wing3" in b or "tail" in b:
        return "tail" if "tail" in b else "cog"
    if "wing" in b:
        return "wing" + s
    if "toes_02" in b:
        return ("toeA" if "02_01SHJ" in b else "toeAtip") + s
    if "toes_01" in b:
        return "toeB" + s
    if "toes_03" in b:
        return "toeC" + s
    for k, v in (("hip_Aux", "thigh"), ("leg_Hip", "shin"), ("leg_Knee", "foot"), ("leg_Ankle", "paw"), ("leg_Ball", "paw"), ("leg_Toe", "paw")):
        if k in b:
            return v + s
    if "head_Jaw" in b:
        return "jaw"
    if "head" in b or "eye" in b or "nose" in b or "neck_Top" in b or "ball" in b:
        return "head"
    for k, v in (("neck_01", "neck01"), ("neck_02", "neck02"), ("neck_03", "neck02"), ("neck_04", "neck03"), ("neck_05", "neck04"), ("spline_02", "spine"),
                 ("spline_Top", "spine"), ("spline_01", "cog")):
        if k in b:
            return v
    return "cog"


def cassowary(x):
    sk = x.sk = R.Skel(R.BIRD, {
        "cog": (0, 0.10, 0.80), "spine": (0, -0.24, 0.80), "neck01": (0, -0.45, 0.80), "neck02": (0, -0.565, 0.865), "neck03": (0, -0.625, 0.97),
        "neck04": (0, -0.645, 1.06), "head": (0, -0.645, 1.15), "jaw": (0, -0.74, 1.175), "tail": (0, 0.33, 0.88), "wing.L": (0.27, -0.02, 0.80),
        "thigh.L": (0.115, 0.14, 0.75), "shin.L": (0.112, 0.055, 0.635), "foot.L": (0.105, 0.225, 0.415), "paw.L": (0.10, 0.150, 0.082),
        "toeA.L": (0.10, 0.072, 0.03), "toeAtip.L": (0.102, 0.018, 0.022), "toeB.L": (0.074, 0.102, 0.03), "toeC.L": (0.130, 0.104, 0.028)})
    m = x.source("emu")
    pc = C.pieces(m["V"], m["F"])
    V = m["V"]
    at = {b: m["J"][i] for i, b in enumerate(m["bones"])}
    mid = V[m["F"]].mean(1)
    feet = mid[:, 2] < 0.025
    balls = np.zeros(len(pc), bool)
    for e in ("l_Emu_eyes_01SHJnt_4", "r_Emu_eyes_01SHJnt_5"):
        d = np.linalg.norm(mid - at[e], axis=1)
        near = np.bincount(pc, d) / np.bincount(pc)
        near[0] = 9
        balls |= pc == np.argmin(near)
    keep = (pc == 0) | feet | balls
    F = m["F"][keep]
    used, F = np.unique(F, return_inverse=True)
    F = F.reshape(-1, 3)
    V, W = V[used], R.gathered(m, sk, emu_bone)[used]
    old = []
    for n in sk.names:
        b = n.split(".")[0]
        if n == "root":
            old.append((0.3, 0.1, 0))
            continue
        e = EMU[b]
        old.append(at[e] if e in at else at[next(k for k in at if k.startswith(("l_" if n.endswith(".L") else "r_") + e))])
    S = 1.72
    V = refit(V, W, sk, old, {"all": S, "head": S * 1.02, "jaw": S * 1.02, "neck04": S * 1.0, "neck03": S * 1.02, "foot": S * 1.28, "paw": S * 1.35, "toeA": S * 1.3,
                              "toeAtip": S * 1.3, "toeB": S * 1.25, "toeC": S * 1.25, "shin": S * 1.12, "cog": S * V3([1.02, 1.05, 0.90]), "spine": S * V3([1.0, 1.0, 0.93]), "tail": S},
              {"cog": "spine", "neck04": "head", "head": "jaw", "paw": "toeA"})
    # Its head was a little askew: the eyes level and across. The bill longer, deeper and bent down.
    ball = balls[keep]
    pk = pc[keep]
    e = [V[np.unique(F[ball & (pk == k)])] for k in np.unique(pk[ball])]
    e = sorted([(q.min(0) + q.max(0)) / 2 for q in e], key=lambda q: -q[0])
    hw = W[:, [sk.at["head"], sk.at["jaw"]]].sum(1)
    hc = (e[0] + e[1]) / 2
    T = R.between((e[0] - e[1])[None], V3([[1.0, 0, 0]]))[0]
    V = V * (1 - hw[:, None]) + ((V - hc) @ T.T + hc * V3([0, 1, 1])) * hw[:, None]
    eye = V3([np.linalg.norm(e[0] - e[1]) / 2, hc[1], hc[2]])
    F = F[~ball]
    pk = pk[~ball]
    b = ease(-0.765, -0.86, V[:, 1]) * hw
    V[:, 1] -= 0.045 * b
    V[:, 2] += (V[:, 2] - 1.195) * 0.35 * ease(-0.745, -0.80, V[:, 1]) * hw - 0.012 * b * b
    N = C.normals(V, F)
    skin_tris = len(F)
    # Casque: a high thin blade of horn, leaning back a little.
    cq = C.tube([(0, -0.720, 1.212, 0.024, 0.074), (0, -0.716, 1.245, 0.031, 0.081), (0, -0.706, 1.295, 0.027, 0.078), (0, -0.690, 1.345, 0.0205, 0.066),
                 (0, -0.672, 1.385, 0.0140, 0.047), (0, -0.660, 1.408, 0.0075, 0.022)], n=40, spokes=36, side=(0, 1, 0.0))
    cv = cq[0]
    cv[:, 0] += 0.004 * cloud(cv, 0.05, 2, 5) * ease(1.25, 1.33, cv[:, 2])
    cv += unit(cv - V3([0, -0.70, 1.29])) * (0.0022 * cloud(cv, 0.022, 3, 6))[:, None]
    # Wattles: two bare red folds from the throat.
    lobes = []
    for s in (1, -1):
        lobes.append(C.tube([(0.007 * s, -0.672, 1.075, 0.010, 0.014), (0.011 * s, -0.688, 1.045, 0.013, 0.017), (0.014 * s, -0.700, 1.00, 0.0115, 0.019),
                             (0.0150 * s, -0.705, 0.955, 0.011, 0.0205), (0.0145 * s, -0.706, 0.918, 0.0115, 0.020), (0.0135 * s, -0.705, 0.895, 0.008, 0.012)], n=30, spokes=18, side=(0, 1, 0)))
    extra = C.joined([cq] + lobes)
    nq = len(cq[1])
    EW = np.zeros((len(extra[0]), len(sk)))
    EW[:len(cv), sk.at["head"]] = 1
    EW[len(cv):, sk.at["neck03"]] = 0.5
    EW[len(cv):, sk.at["neck04"]] = 0.5
    F = np.concatenate([F, extra[1] + len(V)])
    kind = np.r_[np.zeros(skin_tris, int), np.ones(nq, int), np.full(len(F) - skin_tris - nq, 2)]
    V, W, N = np.concatenate([V, extra[0]]), np.concatenate([W, EW]), np.concatenate([N, C.normals(extra[0], extra[1])])
    z = V[F].mean(1)[:, 2]
    legs = (W[:, [sk.at[b + s] for b in ("foot", "paw", "toeA", "toeAtip", "toeB", "toeC") for s in (".L", ".R")]].sum(1))[F].mean(1) > 0.5
    head = (W[:, [sk.at[b] for b in ("neck03", "neck04", "head", "jaw")]].sum(1))[F].mean(1) > 0.4
    focus = np.where(kind > 0, 3.0, np.where(head, 3.0, np.where(legs, 1.6, 0.55)))
    UV = C.unwrap(V, F, focus)
    m = C.Map(V, F, UV, N, x.size)
    p, kd = m.p, kind[m.f]
    hd, jw = m.of(W[:, sk.at["head"]] + W[:, sk.at["jaw"]]), m.of(W[:, sk.at["jaw"]])
    lg = m.of(W[:, [sk.at[b + s] for b in ("foot", "paw", "toeA", "toeAtip", "toeB", "toeC") for s in (".L", ".R")]].sum(1))
    y, z = p[:, 1], p[:, 2]
    w1, w2, w3 = cloud(p, 0.12, 3, 1), cloud(p, 0.03, 3, 2), cloud(p, 0.008, 3, 3)
    one = np.ones(len(p), np.float32)
    # Feathered body: near black, brownish where it is worn; mostly under the hair.
    lie = along_way(m, np.tile(V3([0, 0.75, -0.66], np.float32), (len(p), 1)))
    h = hairs(p, m.n, lie, 0.0016 * one, 0.05 * one, 18, 4)
    fine = np.clip((h[:, 0] - 0.5) * 7, -1.6, 1.6)
    col = mix(np.tile(V3([0.006, 0.0052, 0.0056], np.float32), (len(p), 1)), (0.020, 0.016, 0.014), np.clip(0.35 + 0.25 * fine + 0.15 * w1, 0, 1))
    hgt = 0.0011 * fine
    rgh = 0.62 - 0.05 * fine
    # Bare neck: deep blue in front, turquoise behind, red low on the nape, with loose folds and grains.
    bare = ease(0.945, 0.965, z + 0.014 * w2) * ease(-0.50, -0.55, y) * (1 - lg)
    back = ease(-0.02, 0.03, (y + 0.625 + 0.02 * w2) + 0.0 * z)
    grain = cells(p * V3([1, 1, 0.8], np.float32), 0.0036 * one, 11)
    fold = cloud(p * V3([5.0, 5.0, 1.2], np.float32), 0.05, 3, 12)
    fold2 = cloud(p * V3([3.0, 3.0, 9.0], np.float32), 0.06, 3, 14)
    nk = mix(np.tile(V3([0.055, 0.115, 0.52], np.float32), (len(p), 1)), (0.12, 0.42, 0.72), np.clip(back + 0.30 * fold, 0, 1))
    nk = mix(nk, (0.20, 0.10, 0.48), np.clip(0.5 * (1 - back) * ease(1.12, 1.02, z) + 0.25 * w2 - 0.1, 0, 1))
    nk = mix(nk, (0.78, 0.16, 0.10), ease(1.05, 0.985, z + 0.02 * w2) * ease(-0.625, -0.585, y))
    pale = ease(1.165, 1.215, z + 0.012 * w2 - 0.35 * np.clip(-0.70 - y, 0, 1)) * ease(-0.775, -0.745, y)
    nk = mix(nk, (0.55, 0.76, 0.78), pale * 0.92)
    nk = nk * (0.80 + 0.26 * np.clip(grain[:, 1:2] * 1.6, 0, 1) + 0.10 * w3[:, None] + 0.05 * fold[:, None])
    # Ear hole behind and under the eye.
    ear = bump(0, 0.0135, np.hypot((y + 0.683) * 0.9, z - 1.196)) * (np.abs(p[:, 0]) > 0.018)
    nk *= (1 - 0.85 * ear)[:, None]
    nh = 0.0009 * np.clip(grain[:, 1] * 1.6, 0, 1) + 0.0013 * fold + 0.0010 * fold2 - 0.004 * ear
    # Bill and the dark skin in front of the eye.
    bill = ease(-0.762, -0.785, y + 0.0 * z + 0.004 * w2 + 0.30 * np.abs(z - 1.195)) * hd
    gro = hairs(p, m.n, along_way(m, np.tile(V3([0, 1, 0.12], np.float32), (len(p), 1))), 0.0014 * one, 0.03 * one, 14, 8)[:, 0] - 0.5
    bc = V3([0.055, 0.052, 0.055], np.float32) * (1 + 0.9 * gro + 0.25 * w2)[:, None] + V3([0.07, 0.065, 0.055]) * np.clip(w3 * 0.5 + 0.1, 0, 1)[:, None]
    nk, nh = nk * (1 - bill[:, None]) + bc * bill[:, None], nh * (1 - bill) + bill * (0.0016 * gro + 0.0003 * w3)
    nose = bump(0, 0.010, np.hypot((y + 0.822) * 0.6, (z - 1.199) * 1.5)) * hd
    nk *= (1 - 0.8 * nose)[:, None]
    nh -= 0.002 * nose
    rn = 0.46 - 0.10 * bill + 0.05 * w3
    # A ring of dark skin and short bristles round the eye.
    de = np.linalg.norm((p * V3([0, 1, 1]) - eye * V3([0, 1, 1])), axis=1)
    lid = ease(0.026, 0.0165, de) * (np.abs(p[:, 0]) > 0.012) * hd
    nk = nk * (1 - 0.72 * lid[:, None])
    nh = nh * (1 - 0.5 * lid) + 0.0009 * np.sin(de * 1500 + 2.5 * w2 + 1.5 * w3) * np.clip(0.4 + 0.6 * w2, 0, 1) * lid  # a few broken folds
    # Legs: overlapping plates in front, small scales behind, grey olive, dust in the grooves.
    q = p * V3([1, 1, 0.75], np.float32)
    big = cells(q, 0.0085 * one, 21)
    sml = cells(q, 0.005 * one, 22)
    toe = ease(0.09, 0.05, z)
    k = np.clip(np.where(z > 0.10, big[:, 1], sml[:, 1]) * 2.4, 0, 1)
    who = np.where(z > 0.10, big[:, 2], sml[:, 2])
    rings = np.abs(np.mod((y + 0.4 * z) / 0.0085 + 0.3 * w2, 1) - 0.5) * 2
    top = toe * ease(0.4, 0.75, m.n[:, 2])
    k = k * (1 - top) + np.clip(rings * 2.2, 0, 1) * top
    lc = mix(np.tile(V3([0.155, 0.135, 0.105], np.float32), (len(p), 1)), (0.37, 0.335, 0.27), np.clip(0.38 + 0.28 * who + 0.22 * w1, 0, 1)) * (0.60 + 0.40 * k)[:, None]
    lc *= (1 + 0.10 * w3)[:, None]
    lc = mix(lc, (0.36, 0.30, 0.22), 0.45 * (1 - k) * toe)
    claw = (pk[np.minimum(m.f, skin_tris - 1)] != 0) & (m.f < skin_tris)
    cl = V3([0.065, 0.058, 0.052], np.float32) * (1 + 0.8 * gro + 0.3 * w2)[:, None]
    lc = np.where(claw[:, None], cl, lc)
    lh = np.where(claw, 0.0005 * gro, 0.0017 * k + 0.0002 * w3)
    lr = np.where(claw, 0.38, 0.60 - 0.10 * k)
    bl = ease(0.45, 0.8, lg + 0.12 * w2) * ease(0.50, 0.44, z + 0.02 * w2)
    col = col * (1 - bare[:, None]) + nk * bare[:, None]
    hgt, rgh = hgt * (1 - bare) + nh * bare, rgh * (1 - bare) + rn * bare
    col = col * (1 - bl[:, None]) + lc * bl[:, None]
    hgt, rgh = hgt * (1 - bl) + lh * bl, rgh * (1 - bl) + lr * bl
    # Casque: brown horn over a darker keel, flaking fibres at the back and foot.
    c1 = kd == 1
    fib = hairs(p, m.n, along_way(m, np.tile(V3([0, 0.35, 1], np.float32), (len(p), 1))), 0.0016 * one, 0.045 * one, 18, 31)[:, 0] - 0.5
    keel = np.clip(ease(0.0, 0.055, (-(y + 0.715) + 0.05 * w2 * 0.4 - 0.25 * (z - 1.24) * 0.3)) + 0.12 * w1, 0, 1)
    cc = mix(np.tile(V3([0.235, 0.185, 0.130], np.float32), (len(p), 1)), (0.075, 0.062, 0.056), np.clip(keel + ease(1.36, 1.41, z) * 0.6, 0, 1))
    flake = ease(0.35, 1.0, cloud(p * V3([1, 1, 0.45], np.float32), 0.018, 4, 33) + 0.8 * ease(-0.665, -0.635, y) + 0.5 * ease(1.27, 1.24, z))
    cc = mix(cc, (0.34, 0.24, 0.135), 0.45 * flake * np.clip(0.6 + 1.6 * fib, 0, 1)) * (1 + 1.1 * fib + 0.18 * w2)[:, None]
    col[c1], hgt[c1], rgh[c1] = cc[c1], (0.0012 * fib + 0.0006 * flake * (0.5 + fib) + 0.0005 * w2)[c1], (0.32 + 0.22 * flake)[c1]
    # Wattles.
    c2 = kd == 2
    wr = cloud(p * V3([4, 4, 1.0], np.float32), 0.03, 4, 35)
    cw = mix(np.tile(V3([0.62, 0.075, 0.105], np.float32), (len(p), 1)), (0.78, 0.26, 0.27), np.clip(0.35 + 0.5 * wr, 0, 1))
    cw = mix(cw, (0.11, 0.13, 0.52), ease(1.02, 1.055, z + 0.012 * w2)) * (0.78 + 0.3 * np.clip(grain[:, 1:2] * 1.6, 0, 1))
    col[c2], hgt[c2], rgh[c2] = cw[c2], (0.0016 * wr + 0.0007 * np.clip(grain[:, 1] * 1.6, 0, 1))[c2], 0.44
    s = x.material("Skin", m.write(x.stem("Skin"), K.unlin(col), hgt, rgh))
    x.part(C.flat(V, F, UV, N, W), s)
    # Eyes.
    x.eyes(eye + V3([0.0005, 0, 0]), 0.0150, (0.93, -0.34, 0.06), inner=(0.62, 0.34, 0.10), outer=(0.34, 0.13, 0.04), pupil=("round", 0.44), reach=0.80, white=(0.03, 0.03, 0.035))
    # Hair-like feathers, drooping, longest over the rump.
    sheet = C.atlas(x.stem("Hair"), [((0.050, 0.044, 0.046), (0.135, 0.120, 0.120), dict(hair=58, thick=2.0, tight=0.55, wave=0.05, short=0.55)),
                                     ((0.060, 0.050, 0.046), (0.215, 0.170, 0.135), dict(hair=44, thick=1.8, tight=0.65, wave=0.07, short=0.6))], cols=8)
    h = x.material("Hair", sheet)
    body = (kind == 0) & ~legs
    c = V[F].mean(1)
    k = ease(0.40, 0.50, c[:, 2]) * np.maximum(ease(0.975, 0.945, c[:, 2]), ease(-0.56, -0.50, c[:, 1]))
    k = np.where(body | (c[:, 2] > 0.40), k, 0) * (kind == 0)
    dens = np.where(k > 0.3, 1.0, 0) * (1500 + 900 * bump(-0.32, 0.18, c[:, 1]) * ease(0.85, 0.95, c[:, 2]) + 3800 * ease(-0.38, -0.60, c[:, 1]) + 900 * (legs | (c[:, 2] < 0.60)))
    f, B = C.roots(V, F, dens)
    r = np.einsum("nc,nck->nk", B, V[F[f]])
    rng = np.random.default_rng(2)
    j = 0.8 + 0.4 * rng.random(len(r))
    nn = np.abs(ease(-0.40, -0.62, r[:, 1]))
    L = (0.20 + 0.10 * ease(0.0, 0.4, r[:, 1])) * (1 - 0.74 * nn) * (1 - 0.45 * ease(0.60, 0.45, r[:, 2])) * j
    way = np.stack([0.10 * rng.normal(size=len(r)), 0.9 - 0.75 * nn + 0.1 * rng.normal(size=len(r)), -0.55 - 0.35 * nn - 0.5 * ease(0.8, 0.5, r[:, 2])], 1)
    top = ease(0.90, 1.0, r[:, 2]) * (1 - nn)
    way[:, 2] += 0.35 * top
    row = (rng.random(len(r)) < 0.13).astype(int)
    x.part(C.locks(V, F, N, W, f, B, way, L, (0.044 - 0.026 * nn) * (0.8 + 0.4 * rng.random(len(r))), row, sheet, lift=0.16, fall=0.42, gap=0.006 + 0.016 * rng.random(len(r)) * (1 - 0.6 * nn),
                   segs=4, thin=0.14, curl=0.05, hold=0.7), h)
    # A few bristles on the bare head.
    f, B = C.roots(V, F, np.where((kind == 0) & (c[:, 2] > 1.0) & (c[:, 1] > -0.765), 2600, 0))
    r = np.einsum("nc,nck->nk", B, V[F[f]])
    ok = np.linalg.norm(np.abs(r) - np.abs(eye), axis=1) > 0.019
    f, B, r = f[ok], B[ok], r[ok]
    x.part(C.locks(V, F, N, W, f, B, np.tile(V3([0, 0.9, -0.4]), (len(f), 1)), 0.013, 0.004, 0, dict(sheet), lift=0.5, fall=0.2, gap=0.0, segs=2, thin=1.0), h)
    x.clips = M.bird_clips(sk, V[::9], W[::9], walk=dict(seconds=1.25, stride=0.62, duty=0.62, lift=0.075, bob=0.014, sway=0.022, roll=3.2, neck=2.2),
                           run=dict(seconds=0.60, stride=0.80, duty=0.38, lift=0.17, bob=0.030, sway=0.012, roll=2.0, lean=7, neck=3.0, wings=5),
                           down=(-0.60, 0.19), sit=0.44, kick=0.30, sit_back=0.05)


# ---- Chickens ------------------------------------------------------------------------------------------------------------

def hen(x, male=False):
    """A hen, and by the same numbers a rooster: more comb, longer legs, a cape of hackles and a tail of sickles."""
    m = x.source("hen")
    P, F, oUV = m["V"], m["F"], m["UV"]
    V = np.stack([P[:, 1] + 0.544, -P[:, 0], P[:, 2] + 0.53], 1).astype(float)
    pc = C.pieces(V, F)
    L = {"cog": (0, 0.05, 0.50), "spine": (0, -0.18, 0.52), "neck01": (0, -0.28, 0.64), "neck02": (-0.02, -0.325, 0.73), "neck03": (-0.04, -0.345, 0.80),
         "neck04": (-0.06, -0.352, 0.86), "head": (-0.075, -0.355, 0.905), "jaw": (-0.08, -0.40, 0.915), "tail": (0.05, 0.27, 0.62), "wing.L": (0.19, -0.05, 0.62),
         "wing.R": (-0.16, -0.05, 0.62), "thigh.L": (0.13, 0.05, 0.42), "thigh.R": (-0.10, 0.02, 0.42), "shin.L": (0.145, -0.01, 0.33), "shin.R": (-0.10, -0.08, 0.33),
         "foot.L": (0.142, 0.115, 0.175), "foot.R": (-0.093, -0.025, 0.175), "paw.L": (0.142, 0.130, 0.045), "paw.R": (-0.098, -0.065, 0.045),
         "toeA.L": (0.138, 0.075, 0.022), "toeA.R": (-0.130, -0.118, 0.022), "toeAtip.L": (0.129, 0.010, 0.018), "toeAtip.R": (-0.168, -0.178, 0.018),
         "toeB.L": (0.105, 0.100, 0.022), "toeB.R": (-0.080, -0.118, 0.022), "toeC.L": (0.175, 0.105, 0.022), "toeC.R": (-0.145, -0.068, 0.022)}
    was = R.Skel(R.BIRD, L)
    tips = {"toeAtip.L": (0.125, -0.035, 0.01), "toeAtip.R": (-0.195, -0.22, 0.01), "toeB.L": (0.03, 0.045, 0.012), "toeB.R": (-0.065, -0.21, 0.012),
            "toeC.L": (0.245, 0.035, 0.012), "toeC.R": (-0.245, -0.088, 0.012)}
    g = {n: [] for n in was.names if n != "root"}
    j = lambda n: was.J[was.at[n]]
    low = lambda U: U[:, 2] < 0.20
    for n in ("cog", "spine", "neck01", "neck02", "neck03", "neck04"):
        k = {"cog": "spine", "spine": "neck01", "neck01": "neck02", "neck02": "neck03", "neck03": "neck04", "neck04": "head"}[n]
        g[n].append((j(n), j(k), {"cog": 0.22, "spine": 0.20, "neck01": 0.12, "neck02": 0.10, "neck03": 0.085, "neck04": 0.075}[n], lambda U: U[:, 2] > 0.17))
    g["cog"].append((j("cog"), (0.02, 0.18, 0.47), 0.22, lambda U: U[:, 2] > 0.17))
    g["head"].append(((-0.075, -0.355, 0.905), (-0.08, -0.43, 0.965), 0.07))
    g["jaw"].append(((-0.08, -0.43, 0.900), (-0.08, -0.48, 0.905), 0.016))
    g["tail"].append((j("tail"), (0.10, 0.46, 0.72), 0.12))
    for s in (".L", ".R"):
        t = 1 if s == ".L" else -1
        side = (lambda U: (U[:, 0] > 0.03) & (U[:, 2] < 0.30)) if t > 0 else (lambda U: (U[:, 0] < 0.03) & (U[:, 2] < 0.30))
        g["wing" + s].append(((0.20 if t > 0 else -0.17, -0.02, 0.60), (0.22 if t > 0 else -0.18, 0.13, 0.55), 0.05))
        g["shin" + s].append((j("shin" + s), j("foot" + s), 0.055, side))
        g["foot" + s].append((j("foot" + s) + V3([0, 0, -0.01]), j("paw" + s), 0.03, low))
        b = j("paw" + s)
        back = V3([0.15, 0.22, 0.015]) if t > 0 else V3([-0.057, 0.0, 0.015])
        g["paw" + s] += [(b, b - V3([0, 0, 0.02]), 0.03, low), (b - V3([0, 0, 0.02]), back, 0.03, low)]
        g["toeA" + s].append((j("toeA" + s), j("toeAtip" + s), 0.03, low))
        g["toeAtip" + s].append((j("toeAtip" + s), tips["toeAtip" + s], 0.03, low))
        for q in ("toeB", "toeC"):
            g[q + s].append((j(q + s), tips[q + s], 0.03, low))
    del g["thigh.L"], g["thigh.R"]
    W = R.heat(V, F, was, g, pull=2.0)
    # Quills of a wing or tail move with one bone, not bent.
    for k in range(1, pc.max() + 1):
        v = np.unique(F[pc == k])
        if V[v, 2].min() > 0.45:
            W[v] = R.trim(W[v].mean(0, keepdims=True))
    S = 0.42
    T = lambda y, z, x_=0.0: (x_ * S, y * S, z * S)
    up = 0.05 if male else 0.0
    sk = x.sk = R.Skel(R.BIRD, {
        "cog": T(0.05, 0.50 + up), "spine": T(-0.18, 0.52 + up * 1.3), "neck01": T(-0.27, 0.64 + up * 1.4), "neck02": T(-0.315 + 0.3 * up, 0.73 + up * 1.7), "neck03": T(-0.335 + 0.3 * up, 0.80 + up * 2),
        "neck04": T(-0.345 + 0.4 * up, 0.86 + up * 2.2), "head": T(-0.35 + 0.4 * up, 0.905 + up * 2.3), "jaw": T(-0.395 + 0.4 * up, 0.915 + up * 2.3), "tail": T(0.27, 0.62 + up * 1.6), "wing.L": T(-0.05, 0.62 + up, 0.175),
        "thigh.L": T(0.05, 0.42 + up, 0.11), "shin.L": T(-0.02, 0.33 + up * 0.9, 0.115), "foot.L": T(0.075, 0.175 + up * 0.7, 0.112), "paw.L": T(0.055, 0.045, 0.110),
        "toeA.L": T(0.0, 0.022, 0.113), "toeAtip.L": T(-0.066, 0.018, 0.117), "toeB.L": T(0.010, 0.022, 0.086), "toeC.L": T(0.013, 0.022, 0.143)})
    # Toes without a bone past them turn by their tips.
    V = refit(V, W, sk, was.J, {"all": S, "foot": S * (1.12 if male else 1.0), "neck01": S * (1.06 if male else 1)}, {"cog": "spine", "head": "", "jaw": "", "paw": "toeA"})
    head = W[:, [sk.at["head"], sk.at["jaw"]]].sum(1)
    pic = K.image(m["dir"] + "/" + m["mats"][0]["colour"])[..., :3]
    vc = np.zeros((len(V), 3), np.float32)
    vc[F.ravel()] = K.sample(pic, oUV.reshape(-1, 2).astype(np.float32))
    hj = sk.J[sk.at["head"]]
    if male:
        red = ease(0.82, 0.96, vc[:, 2] / np.maximum(vc[:, 1], 0.02)) * ease(1.5, 1.8, vc[:, 0] / np.maximum(vc[:, 1], 0.02)) * ease(sk.J[sk.at["neck03"]][2] - 0.01, sk.J[sk.at["neck03"]][2], V[:, 2])
        crown = hj + V3([0, -0.020, 0.045]) * 1.0
        c = red * ease(0.033, 0.050, V[:, 2] - hj[2])
        V[:, 2] += c * (V[:, 2] - crown[2] + 0.004) * 1.15
        V[:, 1] += c * ((V[:, 1] - crown[1]) * 0.55 + 0.006)
        d = red * ease(0.006, -0.012, V[:, 2] - hj[2]) * ease(0.0, -0.012, V[:, 1] - hj[1] - 0.012)
        V[:, 2] += d * (V[:, 2] - hj[2] - 0.004) * 1.25
        V = C.smooth(V, F, np.clip(c + d, 0, 1), 3, 0.35)
    N = C.normals(V, F)
    eyes = []
    m2 = C.Map(V, F, oUV.astype(np.float64), N, x.size)
    p = m2.p
    was_ = m2.old(pic, oUV) ** 2.2
    one = np.ones(len(p), np.float32)
    hd = m2.of(head)
    lum = was_ @ V3([0.3, 0.59, 0.11], np.float32)
    lg = ease(0.074 + up * 0.28, 0.068 + up * 0.28, p[:, 2] + 0.0015 * cloud(p, 0.004, 2, 8))
    red = ease(0.62, 0.85, was_[:, 2] / np.maximum(was_[:, 1], 0.004)) * ease(2.3, 3.0, was_[:, 0] / np.maximum(was_[:, 1], 0.004)) * ease(sk.J[sk.at["neck03"]][2] - 0.01, sk.J[sk.at["neck03"]][2], p[:, 2])
    beak = ease(-0.052, -0.058, p[:, 1] - hj[1]) * ease(0.030, 0.024, np.abs(p[:, 2] - hj[2] - 0.012) + 0.0) * (1 - red) * hd
    fl = np.stack([0.15 * np.sign(p[:, 0]), one, -0.55 * one], 1)
    nk = m2.of(W[:, [sk.at[b] for b in ("neck01", "neck02", "neck03", "neck04", "head")]].sum(1))
    fl = fl * (1 - nk[:, None]) + V3([0, 0.35, -1.0], np.float32) * nk[:, None]
    tl = m2.of(W[:, sk.at["tail"]])
    fl = fl * (1 - tl[:, None]) + V3([0, 1, 0.45], np.float32) * tl[:, None]
    lie = along_way(m2, fl.astype(np.float32))
    h = hairs(p, m2.n, lie, 0.0006 * one, 0.010 * one, 14, 3)
    barb = np.clip((h[:, 0] - 0.5) * 6, -1.5, 1.5)
    w1, w2 = cloud(p, 0.05, 3, 1), cloud(p, 0.012, 3, 2)
    feather = cells(p - lie * np.sum(p * lie, 1)[:, None] * 0.45, (0.013 if not male else 0.011) * one, 7)
    # Speckled: pale feathers, each with dark bars across it, the maker's own feather edges kept.
    s_ = np.sum(p * lie, 1) + 0.0010 * w2 + 0.0125 * feather[:, 2]
    bars = ease(0.40, 0.62, np.abs(np.mod(s_ / (0.0125 if not male else 0.0105), 1) - 0.5) * 2)
    soft = np.clip(lum / 0.17, 0.25, 1.9) ** 0.85
    pale = V3([0.50, 0.455, 0.385], np.float32) * (1 + 0.10 * w1)[:, None]
    dark = V3([0.080, 0.072, 0.072], np.float32)
    k = np.clip(bars * (0.74 + 0.3 * w1), 0, 1)
    col = (pale * (1 - k[:, None]) + dark * k[:, None]) * soft[:, None] * (1 + 0.16 * barb)[:, None]
    if male:
        t = np.clip(tl * 1.4, 0, 1)
        col = col * (1 - t[:, None]) + V3([0.022, 0.034, 0.032], np.float32) * (soft * (1 + 0.2 * barb))[:, None] * t[:, None]
    hgt = 0.0003 * barb + 0.0007 * np.clip(lum / 0.17 - 1, -0.8, 0.8)
    rgh = 0.66 - 0.05 * barb
    pore = cells(p, 0.0011 * one, 9)
    old_eye = np.zeros(len(F))
    for u in ((0.456, 0.226), (0.581, 0.071)):
        old_eye[np.linalg.norm(oUV.mean(1) - u, axis=1) < 0.028] = 1
    was_ = np.where((old_eye[m2.f] > 0)[:, None], V3([0.42, 0.10, 0.09], np.float32), was_)
    red = np.maximum(red, old_eye[m2.f])
    rc = was_ * V3([1.0, 0.55, 0.50], np.float32) * (0.80 + 0.35 * np.clip(pore[:, 1:2] * 1.6, 0, 1)) * (1 + 0.10 * w2)[:, None]
    pc_ = red[:, None]
    col, hgt, rgh = col * (1 - pc_) + rc * pc_, hgt * (1 - red) + red * (0.00035 * np.clip(pore[:, 1] * 1.6, 0, 1) + 0.0004 * np.clip(lum / 0.17 - 1, -1, 1)), rgh * (1 - red) + 0.46 * red
    gr = cloud(p * V3([1, 0.25, 1], np.float32), 0.0016, 2, 5)
    bk = (was_ * 0.95 * (1 + 0.14 * gr + 0.10 * w2)[:, None])
    b = np.clip(beak + ease(0.5, 0.8, lg), 0, 1)
    sc = cells(p, 0.0021 * one, 12)
    bk = bk * (1 - (lg * 0.35 * ease(0.25, 0.0, sc[:, 1]))[:, None]) * V3([1.05, 0.95, 0.62], np.float32) ** lg[:, None]
    col, rgh = col * (1 - b[:, None]) + bk * b[:, None], rgh * (1 - b) + b * 0.44
    hgt = hgt * (1 - b) + b * (0.0006 * np.clip(lum / 0.30 - 1, -0.8, 0.8) + 0.00025 * lg * np.clip(sc[:, 1] * 2, 0, 1) + 0.00010 * gr)
    x.part(C.flat(V, F, oUV, N, W), x.material("Skin", m2.write(x.stem("Skin"), K.unlin(col), hgt, rgh)))
    # The maker's eyes are two small discs on the sheet: an eyeball of our own sits there.
    for side in (1, -1):
        u = V3([0.456, 1 - 0.774]) if side == 1 else V3([0.581, 1 - 0.929])
        d = np.linalg.norm(oUV.mean(1) - u, axis=1)
        q = V[np.unique(F[d < 0.012])]
        c = q.mean(0)
        eyes.append((c, q.max(0) - q.min(0)))
    eyes.sort(key=lambda e: -e[0][0])
    mm = x.material("Eye", {"colour": C.iris(x.stem("Eye_Color.jpg"), (0.80, 0.36, 0.05), (0.55, 0.17, 0.02), ("round", 0.40), reach=0.92, white=(0.30, 0.07, 0.06), rim=0.07), "gloss": 0.06})
    for (c, sp), s in zip(eyes, (1, -1)):
        r = 0.5 * sp[1:].max() * 1.10
        a = unit(V3([s, -0.10, 0.02]))
        EV, EF, EU, EN = C.eyeball(c - a * r * 0.62, r, a)
        w = np.zeros((len(EV), len(sk)))
        w[:, sk.at["head"]] = 1
        x.part(C.flat(EV, EF, EU, EN, w), mm)
    # Contour feathers over the whole body, small on the neck and long on the wings and rump: rows like tiles, each with its own bars.
    coat = C.plumes(x.stem("Contour"), [((0.50, 0.455, 0.385), (0.58, 0.53, 0.45), 0.06, 4.6, (0.125, 0.113, 0.108), (0.02, 0.018, 0.012)),
                                        ((0.44, 0.395, 0.33), (0.52, 0.47, 0.39), 0.02, 3.6, (0.105, 0.095, 0.092), (0.02, 0.018, 0.012))], seed=21)
    rng = np.random.default_rng(11)
    c = V[F].mean(1)
    fc = vc[F].mean(1)
    part = lambda *b: W[:, [i for i, n in enumerate(sk.names) if n.split(".")[0].rstrip("0123456789") in b]].sum(1)[F].mean(1)
    nw, hw, lw, ww = part("neck"), part("head", "jaw"), part("shin", "foot", "toe", "hindpaw"), part("wing", "wingtip", "upperarm", "forearm", "hand")
    plain = (pc == 0) & (fc[:, 2] < fc[:, 1] * 0.98) & (hw < 0.55) & (lw < 0.45) & (c[:, 2] < hj[2] + 0.004) & (c[:, 2] > 0.082 + up * 0.28) & ~((c[:, 1] < hj[1] + 0.004) & (c[:, 2] > hj[2] - 0.034)) & (c[:, 1] < V[F[pc == 0], 1].max() - 0.016)
    f, B = C.roots(V, F, np.where(plain, 15000 + 30000 * nw + 22000 * lw, 0), seed=12)
    at = lambda q: np.einsum("nc,nc->n", B, q[F[f]]) if q.ndim == 1 else np.einsum("nc,nck->nk", B, q[F[f]])
    r, nk_, wg, sh_ = at(V), nw[f], ww[f], lw[f]
    tl_ = at(W[:, sk.at["tail"]])
    way = np.stack([0.15 * np.sign(r[:, 0]), np.ones(len(r)), -0.50 * np.ones(len(r))], 1) * (1 - np.maximum(nk_, sh_))[:, None] + V3([0, 0.35, -1.0]) * np.maximum(nk_, sh_)[:, None]
    way = way * (1 - tl_[:, None]) + V3([0, 1, 0.45]) * tl_[:, None] + 0.07 * rng.normal(size=r.shape)
    ln = (0.026 + 0.016 * wg + 0.012 * ease(0.02, 0.09, r[:, 1])) * (1 - 0.50 * nk_) * (1 - 0.4 * sh_) * rng.uniform(0.88, 1.12, len(r))
    x.part(C.locks(V, F, N, W, f, B, way, ln, ln * 0.62, (wg > 0.5).astype(int), coat, lift=0.05, fall=0.06, gap=0.0006 + 0.0022 * rng.random(len(r)), segs=3, hold=0.6, taper=0.0), x.material("ContourFeather", coat))
    if male:
        sheet = C.plumes(x.stem("Feather"), [((0.015, 0.026, 0.026), (0.008, 0.012, 0.016), 0.55, 0, (0, 0, 0), (0.004, 0.030, 0.024)),
                                             ((0.52, 0.45, 0.34), (0.60, 0.54, 0.44), 1.0, 9, (0.075, 0.066, 0.062), (0.03, 0.025, 0.012))])
        hm = x.material("Feather", sheet)
        rng = np.random.default_rng(5)
        tb = sk.J[sk.at["tail"]]
        we = np.zeros(len(sk))
        we[sk.at["tail"]] = 1
        out = []
        for i in range(26):
            s = 1 if i % 2 else -1
            rank = i // 2 / 12.0
            ln = (0.205 - 0.085 * rank) * rng.uniform(0.92, 1.08)
            rise = 0.95 - 1.05 * rank
            o = s * (0.004 + 0.034 * rank)
            q0 = tb + V3([o * 0.8, 0.010 + 0.030 * (1 - rank), 0.018 - 0.030 * rank])
            q1 = q0 + V3([o * 0.8, 0.33 * ln, ln * (0.30 + 0.35 * rise)])
            q2 = q0 + V3([o * 1.4, 0.78 * ln, ln * (0.34 + 0.36 * rise)])
            q3 = q0 + V3([o * 2.2, 1.13 * ln, ln * (-0.08 + 0.26 * rise)])
            out.append(C.blade([q0, q1, q2, q3], 0.030 * (1 - 0.35 * rank), (0.85 * s, 0, 0.5), 0, int(rng.integers(0, 4)), sheet, we, segs=12))
        x.part(C.merged(out), hm)
        c = V[F].mean(1)
        nw = W[:, [sk.at[b] for b in ("neck01", "neck02", "neck03", "neck04")]].sum(1)[F].mean(1)
        fc = vc[F].mean(1)
        cape = (nw > 0.45) & (c[:, 2] < hj[2] + 0.018) & (fc[:, 2] < fc[:, 1] * 0.98)
        rump = (c[:, 1] > 0.045) & (c[:, 1] < 0.12) & (c[:, 2] > sk.J[sk.at["tail"]][2] - 0.045) & (N[F].mean(1)[:, 2] > -0.1) & (pc == 0)
        f, B = C.roots(V, F, np.where(cape, 21000, np.where(rump, 14000, 0)))
        r = np.einsum("nc,nck->nk", B, V[F[f]])
        ru = rump[f]
        way = np.where(ru[:, None], np.stack([0.9 * np.sign(r[:, 0]), 0.6 + 0 * r[:, 0], -0.7 + 0 * r[:, 0]], 1), V3([0, 0.30, -1.0])) + 0.12 * rng.normal(size=(len(r), 3))
        ln = np.where(ru, 0.060, 0.030 + 0.034 * ease(hj[2] + 0.01, hj[2] - 0.07, r[:, 2])) * rng.uniform(0.85, 1.15, len(r))
        x.part(C.locks(V, F, N, W, f, B, way, ln, 0.0075 * rng.uniform(0.85, 1.2, len(r)), 1, sheet, lift=0.10, fall=0.25, gap=0.0012 + 0.004 * rng.random(len(r)), segs=3, hold=0.4, taper=0.0), hm)
    leg = 1.0 + up * 2
    x.clips = M.bird_clips(sk, V[::9], W[::9], walk=dict(seconds=0.72, stride=0.125 * leg, duty=0.62, lift=0.030, bob=0.004, sway=0.006, roll=3.5, thrust=0.030),
                           run=dict(seconds=0.34, stride=0.150 * leg, duty=0.42, lift=0.040, bob=0.007, sway=0.004, roll=2.5, lean=9, neck=3, wings=12),
                           down=(-0.185, 0.060), sit=0.105 * leg, kick=0.0, tall=0.4, bow=30)


def rooster(x):
    hen(x, male=True)
