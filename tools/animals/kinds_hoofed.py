"""The hoofed ones of kind.py: muffalo, yak, musk ox, caribou, gazelle and sheep. One set of steps (`Hoofed`); each animal is its joints,
its girths, its coat's colours, its long hair and its horns."""
import os
import re

import numpy as np

import kind_coat as C
import kind_kit as K
import kind_move as M
import kind_rig as R
from kind import refit
from kind_kit import bump, cells, cloud, ease, hairs, unit
from kinds_birds import along_way, mix

V3 = np.array
X, Y, Z = M.X, M.Y, M.Z
ELK = {"pelvis": "RigPelvis_02", "spine01": "RigSpine1_011", "spine02": "RigSpine2_012", "spine03": "RigChest_013", "neck01": "RigNeck1_019", "neck02": "RigNeck2_020",
       "head": "RigHead_00", "jaw": "RigJaw1_022", "ear.L": "RigLEar1_026", "ear.R": "RigREar1_028", "tail01": "RigTail1_035", "tail02": "RigTail2_036",
       "scapula.L": "RigLFLegCollarbone_014", "upperarm.L": "RigLFLeg1_015", "forearm.L": "RigLFLeg2_016", "hand.L": "RigLFLeg3_017", "frontpaw.L": "RigLFLegAnkle_018",
       "scapula.R": "RigRFLegCollarbone_030", "upperarm.R": "RigRFLeg1_031", "forearm.R": "RigRFLeg2_032", "hand.R": "RigRFLeg3_033", "frontpaw.R": "RigRFLegAnkle_034",
       "thigh.L": "RigLBLeg1_03", "shin.L": "RigLBLeg2_04", "foot.L": "RigLBLeg3_05", "hindpaw.L": "RigLBLegAnkle_06",
       "thigh.R": "RigRBLeg1_07", "shin.R": "RigRBLeg2_08", "foot.R": "RigRBLeg3_09", "hindpaw.R": "RigRBLegAnkle_010"}
LEOPARD = {"pelvis": "bip01_pelvis", "spine01": "bip01_spine", "spine02": "bip01_spine1", "spine03": "bip01_spine2", "neck01": "bip01_neck", "neck02": "bip01_neck1", "head": "bip01_head"}
for _q, _o in ((".L", "l"), (".R", "r")):
    LEOPARD.update({a + _q: "bip01_%s_%s" % (_o, b) for a, b in (("scapula", "clavicle"), ("upperarm", "upperarm"), ("forearm", "forearm"), ("hand", "hand"), ("frontpaw", "finger2"),
                                                               ("thigh", "thigh"), ("shin", "calf"), ("foot", "horselink"), ("hindpaw", "foot"))})
FOLLOW = {"cog": "spine01", "pelvis": "spine01", "spine03": "neck01", "head": "", "jaw": "", "ear": "", "frontpaw": "", "hindpaw": "", "tail05": ""}
HEAD = ("head", "jaw", "ear.L", "ear.R")


def ours(name):
    """A maker's bone (Buffalo, Bighorn and Elk name theirs alike) -> ours."""
    q = re.search(r"Leg([FB])([LR])(\w+?)_", name + "_") or re.search(r"Rig([LR])([FB])Leg(\w+?)_", name + "_")
    if q:
        a, b, p = q.groups()
        fore, s = (a, b) if a in "FB" and b in "LR" else (b, a)
        i = 0 if p.startswith("Coll") else int(p[0]) if p[0] in "123" else 4
        return (("scapula", "upperarm", "forearm", "hand", "frontpaw") if fore == "F" else ("pelvis", "thigh", "shin", "foot", "hindpaw"))[i] + "." + s
    q = re.search(r"Ear([LR])|Rig([LR])Ear", name)
    if q:
        return "ear." + (q.group(1) or q.group(2))
    for k, v in (("Tongue", "jaw"), ("Jaw", "jaw"), ("Eye", "head"), ("Nose", "head"), ("Head", "head"), ("NeckFix1", "neck02"), ("NeckFix2", "neck01"), ("Neck1", "neck01"), ("Neck", "neck02"),
                 ("Chest", "spine03"), ("Belly", "spine02"), ("Spine2", "spine02"), ("Spine1", "spine01"), ("Tail1", "tail01"), ("Tail2", "tail02"), ("Tail3", "tail03"), ("Tail4", "tail04")):
        if k in name:
            return v
    return "pelvis"


def lift_off(c, V, W, floor, bones=(("neck01", -0.6), ("neck02", -0.4)), end="head", most=0.6):
    """Bends the neck (or the tail) up in the frames in which what hangs from it would go into the ground."""
    if not len(V):
        return
    sk = c.sk
    for _ in range(5):
        P = c.places()
        low = np.array([R.skin(c, V, W, f, P)[:, 2].min() for f in range(c.n)])
        far = np.linalg.norm(P[:, sk.at[end]] - P[:, sk.at[bones[0][0]]], axis=1) * 1.7
        d = np.degrees(np.clip((floor - low) / far, 0, most))
        if d.max() < 0.15:
            break
        d = np.convolve(np.pad(np.maximum.reduce([np.roll(d, i) for i in (-1, 0, 1)]), 2, mode="edge"), np.ones(5) / 5, "valid")
        for b, k in bones:
            c.add(b, R.turn(X, k * d))


def reach_down(c, V, W):
    """The other way round: in the frames in which the head is down to eat, neck and head bend to where the mouth hangs lowest, and what is
    then left the animal takes by leaning forward on bent forelegs, its feet where they were."""
    sk, H = c.sk, c.sk.J[c.sk.at["cog"]][2]
    P = c.places()
    low = np.array([R.skin(c, V, W, f, P)[:, 2].min() for f in range(c.n)])
    w = np.convolve(np.pad(ease(low.min() + 0.45 * H, low.min() + 0.15 * H, low), 4, mode="edge"), np.ones(9) / 9, "valid")
    f0 = int(low.argmin())
    if low[f0] < 0.01 * H:
        return
    one = R.Clip(sk, 1, c.fps)

    def tried(d, e):
        one.R[:], one.T[:] = c.R[f0], c.T[f0]
        one.add("neck01", R.turn(X, 0.6 * d))
        one.add("neck02", R.turn(X, 0.4 * d))
        one.add("head", R.turn(X, e))
        q = one.places()
        m = R.skin(one, V, W, 0, q)
        m = m[m[:, 2].argmin()]
        return max(m[2], 0) / H + 0.0010 * (abs(d) + abs(e)) + 2.0 * max(m[1] - q[0, sk.at["neck01"], 1] + 0.12 * H, 0) / H, m[2]
    _, d, e = min((tried(d, e)[0], d, e) for d in range(-48, 49, 8) for e in range(-48, 49, 8))
    for n, k in (("neck01", 0.6 * d), ("neck02", 0.4 * d), ("head", e)):
        c.add(n, R.turn(X, k * w))
    ends = [(u + q, l + q, f + q, t + q) for u, l, f, t in (("upperarm", "forearm", "hand", "frontpaw"), ("thigh", "shin", "foot", "hindpaw")) for q in (".L", ".R")]
    goal = {n[2]: P[:, sk.at[n[2]]].copy() for n in ends}
    held = {b: c.R[:, sk.at[b]].copy() for n in ends for b in n[2:]}
    lean = 0.0
    for _ in range(5):
        left = R.skin(c, V, W, f0)[:, 2].min()
        if left < 0.004 * H or lean > 15:
            break
        p = min(np.degrees(0.55 * left / (0.75 * H)), 16 - lean)
        lean += p
        c.add("cog", R.turn(X, p * w))
        c.T[:, 2] -= min(0.45 * left, 0.06 * H) * w
        for n in ends:
            for b in n[2:]:
                c.R[:, sk.at[b]] = held[b]
            R.reach(c, n[:3], goal[n[2]])


def by_heat(V, F, was, r):
    """Weights for a body that came without bones. r: bone (or its name without the side) -> how thick its flesh is; `out`: how far from the
    middle the legs begin."""
    j = lambda n: was.J[was.at[n]]
    g = lambda n: r.get(n.split(".")[0], r["all"])
    sg = {a: [(j(a), j(b), g(a))] for a, b in (("pelvis", "spine01"), ("spine01", "spine02"), ("spine02", "spine03"), ("spine03", "neck01"), ("neck01", "neck02"), ("neck02", "head"),
                                              ("tail01", "tail02"), ("tail02", "tail03"), ("tail03", "tail04"), ("tail04", "tail05"))}
    sg["pelvis"].append((j("pelvis"), j("tail01"), g("pelvis")))
    sg["tail05"] = [(j("tail05"), j("tail05") * 2 - j("tail04"), g("tail05"))]
    sg["head"] = [(j("head"), j("nose"), g("head"))] if "nose" in was.at else [(j("head"), j("jaw") + (j("jaw") - j("head")) * 0.4 + V3([0, 0, 0.6 * g("head")]), g("head"))]
    d = j("jaw") - j("head")
    sg["jaw"] = [(j("jaw"), j("jaw") + d * 1.1, g("jaw"))]
    for s, o in ((".L", 1), (".R", -1)):
        side = (lambda U: U[:, 0] > r["out"]) if o > 0 else (lambda U: U[:, 0] < -r["out"])
        sg["ear" + s] = [(j("ear" + s) + d_ * 0.3, j("ear" + s) + d_, g("ear")) for d_ in [V3([o * r["earout"][0], r["earout"][1], r["earout"][2]]) * (r["all"] / r["all0"])]] if "earout" in r else [(j("ear" + s), j("ear" + s) + V3([o * 3 * g("ear"), 0, 3 * g("ear")]), g("ear"))]
        for chain in (("upperarm", "forearm", "hand", "frontpaw"), ("thigh", "shin", "foot", "hindpaw")):
            for a, b in zip(chain, chain[1:]):
                sg[a + s] = [(j(a + s), j(b + s), g(a), side)]
            e = j(chain[3] + s)
            sg[chain[3] + s] = [(e, V3([e[0], e[1] - 1.2 * e[2], 0.3 * e[2]]), g(chain[3]), side)]
        sg["scapula" + s] = [(j("scapula" + s), j("upperarm" + s), g("scapula"), side)]
    return R.heat(V, F, was, sg, pull=2.0)


def finer(V, F, UV, M, W):
    """Four triangles for one, and the new points drawn out to where a round body would have them."""
    q, first, inv = np.unique(np.round(V, 6), axis=0, return_index=True, return_inverse=True)
    f = inv.ravel()[F]  # seams of the maker's map must not open
    U, w, n = V[first], W[first], len(first)
    N = C.normals(U, f)
    e = np.sort(np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]]), 1)
    e, k = np.unique(e, axis=0, return_inverse=True)
    k = k.ravel().reshape(3, -1).T + n
    a, b = U[e[:, 0]], U[e[:, 1]]
    na, nb = N[e[:, 0]], N[e[:, 1]]
    mid = (a + b) / 2
    out = 0.5 * (np.sum((a - mid) * na, 1)[:, None] * na + np.sum((b - mid) * nb, 1)[:, None] * nb)
    out *= ease(0.2, 0.6, np.sum(na * nb, 1))[:, None]
    U = np.concatenate([U, mid + out])
    w = np.concatenate([w, (w[e[:, 0]] + w[e[:, 1]]) / 2])
    f4 = np.concatenate([np.stack([f[:, 0], k[:, 0], k[:, 2]], 1), np.stack([k[:, 0], f[:, 1], k[:, 1]], 1), np.stack([k[:, 2], k[:, 1], f[:, 2]], 1), k])
    c = [UV[:, 0], UV[:, 1], UV[:, 2]]
    m = [(c[0] + c[1]) / 2, (c[1] + c[2]) / 2, (c[2] + c[0]) / 2]
    uv4 = np.concatenate([np.stack(t, 1) for t in ((c[0], m[0], m[2]), (m[0], c[1], m[1]), (m[2], m[1], c[2]), m)])
    return U, f4, uv4, np.tile(M, 4), R.trim(w)


def flesh(p, sk, side):
    """How far the muscles under a short coat stand out (or draw in) at the places p, in cog heights. `side`: how much a place faces
    outwards. All from the joints: blade, triceps, haunch and calf, the grooves between them, ribs and the hollow of the flank."""
    H = sk.J[sk.at["cog"]][2]
    j = lambda n: sk.J[sk.at[n + ".L"]][1:] / H
    S, U, E, A, T, K_, B = (j(n) for n in ("scapula", "upperarm", "forearm", "hand", "thigh", "shin", "foot"))
    q = p[:, 1:] / H

    def near(a, b, r):
        a, b = V3(a, float), V3(b, float)
        d = b - a
        t = np.clip((q - a) @ d / (d @ d), 0, 1)
        x = np.linalg.norm(q - a - t[:, None] * d, axis=1) / r
        return np.exp(-1.6 * x * x)
    b = lambda v, back, up=0.0: V3(v) + V3([back, up])
    o = 0.006 * near(b(S * 0.8 + U * 0.2, 0.0), U, 0.10) + 0.015 * near(b((S + E) / 2, 0.055), b(E, 0.015, 0.02), 0.060)
    o += -0.011 * near(b(S * 0.55 + E * 0.45, 0.115), b(E, 0.105, 0.02), 0.036) - 0.006 * near(b(S, 0.045), b((U + E) / 2, 0.012), 0.018)
    o += 0.007 * near(E, E * 0.6 + A * 0.4, 0.035)
    o += 0.011 * near(b(T, -0.02), b(K_, -0.01), 0.075) + 0.012 * near(b(T, 0.115, -0.02), b(K_ * 0.65 + B * 0.35, 0.015), 0.050)
    o += -0.008 * near(b(T, 0.055), b(K_, 0.045, 0.03), 0.022) + 0.006 * near(K_, K_ * 0.5 + B * 0.5, 0.035)
    o += 0.006 * near(b(T, -0.09, 0.09), b(T, -0.08, 0.08), 0.032) - 0.012 * near(b(T, -0.19, 0.02), b(K_, -0.10, 0.07), 0.055)
    mid = (S[1] + E[1]) / 2 - 0.02
    y0, y1 = E[0] + 0.14, T[0] - 0.20
    rib = ease(y0, y0 + 0.05, q[:, 0]) * ease(y1 + 0.05, y1 - 0.06, q[:, 0]) * bump(mid, 0.16, q[:, 1])
    o += 0.0022 * rib * np.sin(2 * np.pi * (q[:, 0] - 0.45 * (q[:, 1] - mid)) / 0.062)
    return o * side


class Hoofed:
    """An animal in the making: V, F, W (skin), sk (skeleton), old map places for its photo, and helpers for coat, hair, horns."""

    def __init__(self, x, src, keep, eyes, joints, girth, tilt=0.0, shape=None, drop=(), middle=0.0, yaw=0.0, scale=1.0, rise=0.0, rig=None, cut=None, lean=0.0, calm=None):
        self.x = x
        m = x.source(src)
        self.m = m
        k = np.isin(m["M"], keep)
        V, F, UV, MM = m["V"].astype(float) - V3([middle, 0, -rise]), m["F"][k], m["UV"][k], m["M"][k]
        V *= scale
        pc = C.pieces(V, F)
        ball = {}
        if eyes[0] == "of":  # the balls are the biggest pieces of a material, and all of that goes
            i = np.unique(pc[MM == eyes[1]])
            eyes = (i[:2], i[2:])
        for s, i in zip((1, -1), eyes[0]):
            q = V[np.unique(F[pc == i])]
            ball[s] = ((q.min(0) + q.max(0)) / 2, np.ptp(q, 0).max() / 2)
        if ball[1][0][0] < ball[-1][0][0]:
            ball = {1: ball[-1], -1: ball[1]}
        k = ~np.isin(pc, list(eyes[0]) + list(eyes[1]) + list(drop))
        if cut:
            k &= ~cut(V[F].mean(1) / scale)
        F, UV, MM = F[k], UV[k], MM[k]
        if rig:
            u, f = np.unique(F, return_inverse=True)  # only what is left has weights
            was = R.Skel(R.QUAD, {n: V3(j) * scale for n, j in rig[0].items()})
            W = np.zeros((len(V), len(was)), np.float32)
            W[u] = by_heat(V[u], f.reshape(-1, 3), was, {n: r * scale for n, r in rig[1].items()})
        else:
            J = {}
            for b, j in zip(m["bones"], m["J"]):
                n = ours(b)
                if "_end" not in b and "Digit" not in b and n not in J and not (n == "pelvis" and "Pelvis" not in b) and not (n == "head" and "Head" not in b) and not (n == "neck02" and not re.search("Neck[3]|RigNeck2", b)) and "Fix" not in b and b not in ("ChestL_072",):
                    J[n] = j - V3([middle, 0, 0])
            for i in range(3, 6):
                if "tail%02d" % i not in J:
                    J["tail%02d" % i] = J["tail%02d" % (i - 1)] * 1.7 - J["tail%02d" % (i - 2)] * 0.7
            J["cog"] = (J["pelvis"] + J["spine01"]) / 2
            was = R.Skel(R.QUAD, J)
            W = R.gathered(m, was, lambda n, j: ours(n))
        u, f = np.unique(F, return_inverse=True)
        F = f.reshape(-1, 3)
        V, W = V[u], W[u]
        self.was = was
        j = lambda n: was.J[was.at[n]]
        self.s = girth.get("head", girth["all"])
        self.T = R.turn(X, tilt) @ R.turn(Z, yaw)
        q = self.T @ ((ball[1][0] + ball[-1][0]) / 2 - j("head"))
        was.J[was.at["head"], 0] += q[0] / self.T[0, 0]  # the eyes evenly to both sides
        self.h0, self.h1 = j("head"), V3(joints["head"], float)
        joints = dict(joints)
        for n in ("jaw", "ear.L", "ear.R"):
            joints[n] = self.head(j(n))
        joints["ear.L"] = (joints["ear.L"] + joints["ear.R"] * V3([-1, 1, 1])) / 2
        del joints["ear.R"]
        joints["jaw"][0] = 0
        self.sk = x.sk = R.Skel(R.QUAD, joints)
        e = np.zeros((2, len(self.sk)))
        e[:, self.sk.at["head"]] = 1
        V, W = np.concatenate([V, V3([ball[1][0], ball[-1][0]])]), np.concatenate([W, e])
        g = dict(girth)
        for n in HEAD:
            g.setdefault(n.split(".")[0], self.s)
        V = refit(V, W, self.sk, was.J, g, FOLLOW, {n: self.T for n in HEAD})
        if shape:
            V = shape(V, W, self.sk)
        self.eye = {1: (V[-2], ball[1][1] * self.s), -1: (V[-1], ball[-1][1] * self.s)}
        V, W = V[:-2], W[:-2]
        if len(F) < 25000:
            V, F, UV, MM, W = finer(V, F, UV, MM, W)
        if calm:
            V = C.smooth(V, F, calm(V, W, self.sk), rounds=30)
        W = R.loose(V, F, self.sk, W)
        self.lean = lean
        if lean:
            N = C.normals(V, F)
            n = [self.sk.at[b] for b in HEAD] + [self.sk.at["tail%02d" % i] for i in range(1, 6)] + [self.sk.at[b + q] for b in ("frontpaw", "hindpaw") for q in (".L", ".R")]
            H = self.sk.J[self.sk.at["cog"]][2]
            V = V + N * (lean * H * flesh(V, self.sk, ease(0.15, 0.75, N[:, 0] * np.sign(V[:, 0]))) * (1 - W[:, n].sum(1)))[:, None]
        self.V, self.F, self.W, self.UV0, self.M0 = V, F, W, UV, MM
        self.N = C.normals(self.V, F)

    def head(self, p):
        """A place on the maker's head, where it is now."""
        return (V3(p, float) - self.h0) * self.s @ self.T.T + self.h1

    def back(self, p):
        """The other way: a place now -> on the maker's head."""
        return (p - self.h1) @ self.T / self.s + self.h0

    def of(self, *names):
        return self.W[:, [self.sk.at[n] for q in names for n in ((q + ".L", q + ".R") if q + ".L" in self.sk.at else (q,))]].sum(1)

    def paint(self, coat, hoof=0.07, nose=None, short=(0.0008, 0.036), way=None, hoofs=((0.030, 0.026, 0.023), (0.085, 0.072, 0.058)), lids=(0.018, 0.015, 0.014), wet=(0.030, 0.027, 0.027), photo=0.6, eye_ring=1.0, bumps=1.0):
        """coat(r) -> the coat's colour (linear) at each texel; r has its place, hair and parts. The rest (hoofs, nose, lids, inner ears) is the
        same for all."""
        x, V, F, W, N = self.x, self.V, self.F, self.W, self.N
        hd, paw = self.of(*HEAD[:2], "ear"), self.of("frontpaw", "hindpaw", "hand", "foot")
        fh, fp = hd[F].mean(1), paw[F].mean(1)
        self.UV = UV = C.unwrap(V, F, np.where(fh > 0.5, 2.0, np.where(fp > 0.5, 1.3, 1.0)))
        mp = C.Map(V, F, UV, N, x.size)
        p, n = mp.p, mp.n
        old = np.zeros((len(p), 3), np.float32)
        for i, q in enumerate(self.m["mats"]):
            k = self.M0[mp.f] == i
            if k.any():
                pic = K.image(os.path.join(self.m["dir"], q["colour"]))[..., :3]
                uv = np.einsum("nc,nck->nk", mp.b[k], self.UV0[mp.f[k]].astype(np.float32))
                old[k] = K.sample(pic.astype(np.float32), uv)
        one = np.ones(len(p), np.float32)
        r = type("Places", (), {})()
        r.p, r.n, r.old, r.one, r.mp = p, n, old, one, mp
        r.head, r.paw, r.ear, r.tail = mp.of(hd), mp.of(paw), mp.of(self.of("ear")), mp.of(self.of("tail01", "tail02", "tail03", "tail04", "tail05"))
        r.leg = mp.of(self.of("forearm", "hand", "frontpaw", "shin", "foot", "hindpaw"))
        r.neck = mp.of(self.of("neck01", "neck02"))
        r.jaw = mp.of(self.of("jaw"))
        lum = old @ V3([0.3, 0.6, 0.1], np.float32)
        r.lum = lum / max(np.median(lum[r.head > 0.5]), 1e-3)
        lay = one[:, None] * V3([0, 1, -0.55], np.float32)
        lay = lay * (1 - r.leg[:, None]) + V3([0, 0.12, -1], np.float32) * r.leg[:, None]
        lay = lay * (1 - r.head[:, None]) + (V3([0, 0.75, 0.65], np.float32) @ self.T.T.astype(np.float32) + n * 0) * r.head[:, None]
        lay = np.where(r.ear[:, None] > 0.5, np.stack([np.sign(p[:, 0]), 0.3 * one, 0.2 * one], 1), lay)
        lay = np.where(r.tail[:, None] > 0.5, V3([0, 0.2, -1], np.float32), lay)
        lie = along_way(mp, (lay if way is None else way(r, lay)).astype(np.float32))
        h = hairs(p, n, lie, short[0] * one, short[1] * one * (1 - 0.5 * r.head), 18, 4)
        r.hair, r.lock = np.clip(K.even(h[:, 0]) * 0.8, -1.7, 1.7), np.clip(K.even(h[:, 1]) * 0.8, -1.7, 1.7)
        size = self.sk.J[self.sk.at["cog"]][2]
        r.hair *= 1 - 0.45 * r.head
        r.w1, r.w2, r.w3 = cloud(p, 0.30 * size, 3, 1), cloud(p, 0.07 * size, 3, 2), cloud(p, 0.012 * size, 3, 3)
        self.r = r
        col = coat(r).astype(np.float32)
        # The maker's photo gives the face and feet their folds.
        f = np.clip(r.lum, 0.35, 1.9)
        k = photo * np.maximum(r.head, r.paw)
        col = col * (1 - k + k * f)[:, None]
        hgt = (0.0009 * r.hair + 0.0016 * r.lock * (1 - 0.8 * r.head) * (1 - 0.6 * r.leg)) * size * bumps + getattr(r, "more", 0)
        rgh = 0.72 - 0.05 * r.hair
        if self.lean:  # the coat lies darker in the grooves and catches the light on the muscles
            o = flesh(p, self.sk, ease(0.15, 0.75, n[:, 0] * np.sign(p[:, 0]))) * (1 - r.head) * (1 - r.tail) * (1 - r.paw)
            col *= np.clip(1 + 14 * self.lean * o, 0.72, 1.14)[:, None]
        inner = ease(0.35, 0.8, r.ear) * ease(0.15, 0.55, -n[:, 1])
        col = mix(col, (0.23, 0.13, 0.105), 0.55 * inner * np.clip(0.75 - 0.4 * r.hair, 0, 1))
        col *= (1 - 0.5 * inner * ease(1.0, 0.4, np.abs(r.ear)))[:, None]
        for s in (1, -1):
            e, q = self.eye[s]
            d = np.linalg.norm(p - e, axis=1) / q
            col = mix(col, lids, ease(1.62, 1.28, d + 0.05 * r.w3) * eye_ring)
            rgh = np.where(d < 1.5, 0.42, rgh)
        if nose:
            c, q = self.head(nose[0]), nose[1] * self.s
            d = np.linalg.norm((p - c) / V3([1.15, 1.0, 1.0], np.float32), axis=1) / q
            k = ease(1.08, 0.88, d + 0.10 * r.w3) * r.head
            g = cells(p, 0.0055 * size * one, 6)
            leather = V3(wet, np.float32) * (np.clip(0.55 + 0.45 * r.lum, 0.25, 1.6) * (1 - 0.45 * ease(0.30, 0, g[:, 1])))[:, None]
            col = col * (1 - k[:, None]) + leather * k[:, None]
            hgt = hgt * (1 - k) + k * 0.0009 * size * ease(0, 0.5, g[:, 1])
            rgh = rgh * (1 - k) + 0.36 * k
        z = p[:, 2] + 0.10 * hoof * r.w3
        k = ease(hoof * 1.05, hoof * 0.93, z) * ease(0.2, 0.5, r.paw)
        ring = np.sin(p[:, 2] / (0.055 * hoof) + 1.5 * r.w3) * 0.5
        line = K.even(cloud(p * V3([1, 1, 0.12], np.float32), 0.0035 * size, 2, 9))
        horn = mix(np.tile(V3(hoofs[0], np.float32), (len(p), 1)), hoofs[1], np.clip(0.30 + 0.25 * line + 0.18 * ring + 0.35 * ease(hoof * 0.5, 0, p[:, 2]), 0, 1))
        col = col * (1 - k[:, None]) + horn * k[:, None]
        hgt = hgt * (1 - k) + k * (0.0009 * ring + 0.0006 * line) * size
        rgh = rgh * (1 - k) + (0.42 + 0.06 * line) * k
        col *= np.clip(1 - 0.35 * bump(hoof * 1.08, hoof * 0.12, z) * r.paw, 0, 1)[:, None]
        x.part(C.flat(V, F, UV, N, W), x.material("Skin", mp.write(x.stem("Skin"), K.unlin(np.clip(col, 0.002, 1)), hgt, np.clip(rgh, 0.2, 0.95))))

    def eyes(self, inner=(0.10, 0.055, 0.03), outer=(0.045, 0.024, 0.014), slot=0.30, pupil="slot", look=(1, -0.42, 0.06), grow=1.05, sink=0.0, **kw):
        m = self.x.material("Eye", {"colour": C.iris(self.x.stem("Eye_Color.jpg"), inner, outer, (pupil, slot), **dict(dict(reach=0.86, white=(0.05, 0.03, 0.026)), **kw)), "gloss": 0.05})
        for s in (1, -1):
            e, q = self.eye[s]
            d = unit(V3(look) * V3([s, 1, 1]))
            V, F, UV, N = C.eyeball(e - d * q * sink, q * grow, d)
            w = np.zeros((len(V), len(self.sk)))
            w[:, self.sk.at["head"]] = 1
            self.x.part(C.flat(V, F, UV, N, w), m)

    def sheet(self, rows, name="Hair", **kw):
        s = C.atlas(self.x.stem(name), rows, **kw)
        return s, self.x.material(name, s)

    def hair(self, sheet, want, way, length, width, row, **kw):
        """Locks over the skin. want, way, length, width, row are functions of the places (p, n, parts) or numbers; `want` per triangle."""
        V, F, N, W = self.V, self.F, self.N, self.W
        P = type("Roots", (), {})()
        parts = {"head": self.of(*HEAD[:2]), "ear": self.of("ear"), "jaw": self.of("jaw"), "leg": self.of("forearm", "hand", "frontpaw", "shin", "foot", "hindpaw"), "neck": self.of("neck01", "neck02"),
                 "tail": self.of("tail01", "tail02", "tail03", "tail04", "tail05"), "paw": self.of("frontpaw", "hindpaw"), "fore": self.of("scapula", "upperarm", "forearm", "hand", "spine03")}
        for k, v in parts.items():
            setattr(P, k, v[F].mean(1))
        P.p, P.n = V[F].mean(1), unit(N[F].mean(1))
        P.eye = np.minimum(*[np.linalg.norm(P.p - self.eye[s][0], axis=1) / self.eye[s][1] for s in (1, -1)])
        P.nose = self.nose_far(P.p)
        f, B = C.roots(V, F, np.broadcast_to(want(P), (len(F),)) * 1.0, seed=kw.pop("seed", 5))
        Q = type("Roots", (), {})()
        for k, v in parts.items():
            setattr(Q, k, np.einsum("nc,nc->n", B, v[F[f]]))
        Q.p, Q.n = np.einsum("nc,nck->nk", B, V[F[f]]), unit(np.einsum("nc,nck->nk", B, N[F[f]]))
        Q.eye = np.minimum(*[np.linalg.norm(Q.p - self.eye[s][0], axis=1) / self.eye[s][1] for s in (1, -1)])
        Q.nose = self.nose_far(Q.p)
        Q.rng = rng = np.random.default_rng(9)
        n = len(f)
        go = lambda a: a(Q) if callable(a) else a
        wy = np.broadcast_to(go(way), (n, 3)) + 0.16 * rng.normal(size=(n, 3))
        ln = np.broadcast_to(go(length), (n,)) * rng.uniform(0.78, 1.2, n)
        wd = np.broadcast_to(go(width), (n,)) * rng.uniform(0.75, 1.25, n)
        kw = {k: go(v) for k, v in kw.items()}
        self.x.part(C.locks(V, F, N, W, f, B, wy, ln, wd, go(row), sheet[0], **kw), sheet[1])
        return n

    def nose_far(self, p):
        """How far along the face, from the eyes (0) to the nose's tip (1)."""
        e = (self.eye[1][0] + self.eye[-1][0]) / 2
        d = unit(V3([0, -1, -0.32]) @ self.T.T)
        q = (p - e) @ d
        return q / max(q.max(), 1e-6) if len(q) else q

    def horns(self, rows, root, tip, rings=(0, 0.0), n=70, spokes=24, name="Horn", side=None, bone="head", flake=1.0, here=False):
        """A pair of horns from (x, y, z, radius[, radius across]) places on the maker's head. root, tip: linear colours. rings: (how many, how deep)."""
        flat = max(len(q) for q in rows) > 4
        rows = [tuple(q) + ((q[3],) if flat and len(q) == 4 else ()) for q in rows]
        Q = [np.r_[self.head(q[:3]) if not here else q[:3], V3(q[3:]) * self.s] for q in rows]
        V, F, UV, along, rnd = C.tube(Q, n=n, spokes=spokes, side=None if side is None else V3(side) @ self.T.T)
        N = C.normals(V, F)
        size = np.linalg.norm(np.diff(V3(Q)[:, :3], axis=0), axis=1).sum()
        w = along * rings[0]
        w = w + 0.25 * cloud(V, 0.2 * size, 2, 3)
        rib = (np.abs(np.mod(w, 1) - 0.5) * 2) ** 1.5 * ease(0.95, 0.65, along) if rings[0] else 0 * along
        V = V + N * (rings[1] * rib * V3(Q)[0, 3] + 0.03 * V3(Q)[0, 3] * cloud(V, 0.10 * size, 3, 4) * (1 - along))[:, None]
        N = C.normals(V, F)
        mp = C.Map(V, F, UV, N, 1024 if self.x.size > 2048 else 512)
        a, p = mp.of(along), mp.p
        d = unit(np.gradient(V3([V[along == t].mean(0) for t in np.unique(along)]), axis=0))
        at = np.clip(a * (len(d) - 1), 0, len(d) - 1).astype(int)
        lie = along_way(mp, d[at].astype(np.float32))
        h = hairs(p, mp.n, lie, np.full(len(p), 0.0045 * size, np.float32), np.full(len(p), 0.10 * size, np.float32), 18, 6)
        st, lk = np.clip(K.even(h[:, 0]) * 0.8, -1.7, 1.7), np.clip(K.even(h[:, 1]) * 0.8, -1.7, 1.7)
        c1 = cloud(p, 0.10 * size, 3, 8)
        rb = mp.of(rib)
        col = mix(np.tile(V3(root, np.float32), (len(p), 1)), tip, np.clip(ease(0.15, 0.95, a + 0.05 * c1), 0, 1))
        col = col * np.clip(1 + 0.20 * st + 0.16 * lk + 0.12 * c1 - 0.35 * rings[1] / 0.12 * (1 - rb) * (rings[0] > 0) * ease(0.95, 0.6, a), 0.25, 2)[:, None]
        col = mix(col, V3(root) * 0.35, 0.6 * ease(0.10, 0.0, a))
        mm = self.x.material(name, mp.write(self.x.stem(name), K.unlin(np.clip(col, 0.002, 1)), (0.0012 * st + 0.0014 * lk) * size * 1.2 * (1 - 0.6 * a) * flake, np.clip(0.50 - 0.16 * a + 0.05 * st, 0.2, 0.9)))
        w = np.zeros((len(V), len(self.sk)))
        w[:, self.sk.at[bone]] = 1
        one = C.flat(V, F, UV, N, w)
        two = dict(one, V=one["V"] * V3([-1, 1, 1]), N=one["N"] * V3([-1, 1, 1]), F=one["F"][:, ::-1])
        self.x.part(C.merged([one, two]), mm)

    def antlers(self, tubes, root, tip, n=26, spokes=12):
        """A branching pair: each tube is a line of (x, y, z, radius) places on the maker's head."""
        VV, FF, DD, AA, n0 = [], [], [], [], 0
        for rows in tubes:
            Q = [np.r_[self.head(q[:3]), V3([q[3]]) * self.s] for q in rows]
            V, F, _, along, _ = C.tube(Q, n=n, spokes=spokes)
            mid = V3([V[along == t].mean(0) for t in np.unique(along)])
            d = unit(np.gradient(mid, axis=0))
            VV.append(V)
            FF.append(F + n0)
            DD.append(d[np.clip((along * (len(d) - 1)).astype(int), 0, len(d) - 1)])
            AA.append(np.full(len(V), 0.0) + along * (0.45 if rows is not tubes[0] else 1.0) + (0.55 if rows is not tubes[0] else 0))
            n0 += len(V)
        V, F, D, A = np.concatenate(VV), np.concatenate(FF), np.concatenate(DD), np.concatenate(AA)
        N = C.normals(V, F)
        V = V + N * (0.0022 * cloud(V, 0.035, 3, 4) * (1.1 - A))[:, None]
        N = C.normals(V, F)
        UV = C.unwrap(V, F, np.ones(len(F)))
        mp = C.Map(V, F, UV, N, 1024)
        a, p = mp.of(A), mp.p
        h = hairs(p, mp.n, along_way(mp, mp.of(D).astype(np.float32)), np.full(len(p), 0.0022, np.float32), np.full(len(p), 0.07, np.float32), 18, 6)
        st, lk = np.clip(K.even(h[:, 0]) * 0.8, -1.7, 1.7), np.clip(K.even(h[:, 1]) * 0.8, -1.7, 1.7)
        c1 = cloud(p, 0.06, 3, 8)
        col = mix(np.tile(V3(root, np.float32), (len(p), 1)), tip, np.clip(ease(0.55, 1.0, a + 0.05 * c1) + 0.12 * st, 0, 1))
        col = col * np.clip(1 + 0.22 * st + 0.18 * lk + 0.14 * c1, 0.3, 2)[:, None]
        mm = self.x.material("Antler", mp.write(self.x.stem("Antler"), K.unlin(np.clip(col, 0.002, 1)), (0.0005 * st + 0.0007 * lk) * (1.1 - 0.7 * a), np.clip(0.62 - 0.15 * a + 0.05 * st, 0.2, 0.9)))
        w = np.zeros((len(V), len(self.sk)))
        w[:, self.sk.at["head"]] = 1
        one = C.flat(V, F, UV, N, w)
        two = dict(one, V=one["V"] * V3([-1, 1, 1]), N=one["N"] * V3([-1, 1, 1]), F=one["F"][:, ::-1])
        self.x.part(C.merged([one, two]), mm)

    def move(self, run="Run", walk="Walk", lift=0.75, doze=26, stride=1.0, even=0.09):
        """The Elk's movements on this body, and a butt by rule. `even`: how high a walking foot rises (kind_rig.evened)."""
        x, sk = self.x, self.sk
        x.even = even
        d = R.Donor(os.path.join(x.a.donors, "Elk.glb"))
        stand = ("Stand_Breathing_01", 0)
        go = lambda n, **k: R.carried(sk, d, n, ELK, stand, **k)
        k = self.of(*HEAD[:2], "ear", "neck02", "tail02", "tail03", "tail04", "tail05") < 0.3
        body, face = (self.V[k][::5], self.W[k][::5]), (self.V[self.of(*HEAD[:2]) > 0.7][::5], self.W[self.of(*HEAD[:2]) > 0.7][::5])
        k = self.of("tail02", "tail03", "tail04", "tail05") > 0.5
        tail = (self.V[k], self.W[k])
        c = {"Idle": go("Stand_Breathing_01"), "Walk": go(walk, loop=True, lift=lift, stride=stride), "Gallop": go(run, loop=True, stride=stride), "Eating": go("Stand_Eating_01"),
             "Hit": go("Hit_Stand_L01"), "Death": go("Death_Stand_R01"), "Rest": go("Lying_Breathing_01"), "Sleep": go("Lying_Breathing_01"),
             "LieDown": go("Trans_Stand_to_Lying"), "WakeUp": go("Trans_Lying_to_Stand")}
        for n in ("neck01", "neck02"):
            c["Sleep"].add(n, R.turn(X, doze))
        c["Sleep"].add("head", R.turn(X, -8))
        for n in ("Death", "Rest", "Sleep", "LieDown", "WakeUp"):
            M.settle(c[n], *body)
        reach_down(c["Eating"], *face)
        for n in ("Eating", "Rest", "Sleep", "LieDown", "WakeUp"):
            lift_off(c[n], *face, sk.J[sk.at["cog"]][2] * {"Eating": 0.0, "Rest": 0.24}.get(n, 0.015))
        for n in ("Rest", "Sleep", "LieDown", "WakeUp", "Death"):
            lift_off(c[n], *tail, 0.01 * sk.J[sk.at["cog"]][2], (("tail02", 0.6), ("tail03", 0.4)), "tail05", 1.0)
        a = go("Stand_Breathing_01", first=0, last=28)
        t = np.linspace(0, 1, a.n)
        G = {h + s: a.places()[:, sk.at[h + s]] for h in ("hand", "foot") for s in (".L", ".R")}
        q = M.keys(t, (0, 0), (0.28, 1), (0.46, 0.8), (0.62, -0.55), (0.75, -0.4), (1, 0))
        a.T[:, 1] -= 0.22 * sk.J[sk.at["cog"]][2] * M.keys(t, (0, 0), (0.25, -0.25), (0.5, 0.8), (0.62, 1), (1, 0))
        a.add("neck01", R.turn(X, 24 * q))
        a.add("neck02", R.turn(X, 16 * q))
        a.add("head", R.turn(X, 10 * q))
        for h, up, lo in (("hand", "upperarm", "forearm"), ("foot", "thigh", "shin")):
            for s in (".L", ".R"):
                R.reach(a, (up + s, lo + s, h + s), G[h + s])
        c["Attack"] = a
        x.clips = c


# ---- Muffalo, yak and musk ox: from one buffalo ----------------------------------------------------------------------------

OX = dict(src="buffalo", keep=[1], eyes=((2, 3), (4, 5)), middle=0.021)


def ox_hump(size, at, wide, fall=0.0, low=1.30, high=1.62):
    def shape(V, W, sk):
        V = V.copy()
        hd = W[:, [sk.at[n] for n in HEAD]].sum(1)
        V[:, 2] += size * bump(at, wide, V[:, 1]) * ease(low, high, V[:, 2]) * (1 - hd)
        return V
    return shape


def muffalo(x):
    h = Hoofed(x, joints={"cog": (0, .43, 1.26), "pelvis": (0, .52, 1.24), "spine01": (0, .34, 1.27), "spine02": (0, -.08, 1.31), "spine03": (0, -.50, 1.32), "neck01": (0, -.88, 1.30), "neck02": (0, -1.14, 1.21),
                          "head": (0, -1.32, 1.13), "tail01": (0, .68, 1.50), "tail02": (0, .80, 1.40), "tail03": (0, .87, 1.20), "tail04": (0, .88, .98), "tail05": (0, .88, .80), "scapula.L": (.16, -.76, 1.66),
                          "upperarm.L": (.22, -.78, 1.10), "forearm.L": (.25, -.55, .82), "hand.L": (.20, -.56, .43), "frontpaw.L": (.17, -.56, .155), "thigh.L": (.19, .54, 1.42), "shin.L": (.22, .60, .88), "foot.L": (.16, .84, .57),
                          "hindpaw.L": (.18, .87, .21)},
               girth={"all": .95, "pelvis": V3([.84, 1, .92]), "head": .98, "ear": .62}, tilt=24, shape=ox_hump(0.24, -0.62, 0.42), **OX)
    def coat(r):
        # Blue-grey wool, darker on the head, legs and belly.
        c = mix(np.tile(V3([0.040, 0.049, 0.064], np.float32), (len(r.p), 1)), (0.115, 0.138, 0.172), np.clip(0.38 + 0.28 * r.lock + 0.20 * r.hair + 0.20 * r.w1, 0, 1))
        k = np.clip(np.maximum(0.75 * r.head, 0.6 * r.leg), 0, 1)
        return mix(c, (0.030, 0.032, 0.037), k * np.clip(0.85 - 0.18 * r.hair, 0, 1))
    h.paint(coat, hoof=0.078, nose=((0, -2.20, 1.36), 0.105))
    h.eyes()
    h.horns([(.08, -1.70, 1.60, .055), (.21, -1.70, 1.61, .056), (.33, -1.72, 1.64, .048), (.415, -1.76, 1.74, .036), (.42, -1.80, 1.86, .020), (.385, -1.81, 1.95, .005)], (0.050, 0.044, 0.038), (0.014, 0.012, 0.012), rings=(9, 0.05))
    sh = h.sheet([((0.20, 0.225, 0.26), (0.46, 0.50, 0.555), dict(hair=60)), ((0.15, 0.165, 0.19), (0.34, 0.37, 0.415), dict(hair=60)), ((0.11, 0.118, 0.13), (0.235, 0.25, 0.275), dict(hair=60)), ((0.28, 0.305, 0.34), (0.58, 0.61, 0.65), dict(hair=52))])
    ox_wool(h, sh, mane=0.21, body=0.15, skirt=0.24, dark=2, mid=1, pale=3)
    h.move(walk="WalkSlow", lift=0.42, stride=0.78, even=0.07)


def ox_wool(h, sh, mane, body, skirt, dark, mid, pale, bare=None, beard=0.30, many=1.0, light=0.10, tuft=0.30, saddle=None, wide=0.062):
    """The shaggy coat of the big three: a deep mane over head, neck and shoulders, a hanging skirt, a beard, a tail tuft."""
    knee = h.sk.J[h.sk.at["forearm.L"]][2]
    front = lambda q: np.clip(ease(-0.10, -0.55, q.p[:, 1]), 0, 1)
    def want(q):
        k = (q.leg < 0.55) & (q.ear < 0.4) & (q.tail < 0.5) & (q.eye > 4.3) & ~((q.head > 0.45) & (q.nose > 0.18) & (q.jaw < 0.35)) & (q.p[:, 2] > knee * 0.72)
        if bare:
            k &= ~bare(q.p)
        return np.where(k, 640 * many * (1 + 0.5 * front(q) + 1.2 * (q.head > 0.5)), 0) * np.where((q.jaw > 0.3) & (q.nose > 0.62), 0, 1)
    def way(q):
        a = V3([0, 1.0, -1.05]) * (1 - 0.35 * front(q))[:, None] + V3([0, 0, -0.55]) * front(q)[:, None]
        a = a * (1 - q.head[:, None]) + (V3([0, -0.35, -0.55]) + V3([1.0, 0, 0]) * np.clip(q.p[:, 0] / 0.09 + 0.8 * q.rng.normal(size=len(q.p)), -1, 1)[:, None] * (q.jaw < 0.35)[:, None]) * q.head[:, None]
        a[:, 0] += 0.5 * np.clip(q.p[:, 0] / 0.08 + 0.7 * q.rng.normal(size=len(q.p)), -1, 1) * ease(0.75, 1.0, q.n[:, 2])
        return a
    low = lambda q: ease(1.15, 0.85, q.p[:, 2] / knee / 1.0 * 0.82) * (1 - q.head)
    def length(q):
        f = front(q)
        a = (body * (1 - f) + mane * f) * (1 - 0.35 * (q.head > 0.5)) * (1 - 0.6 * (q.head > 0.4) * ease(9, 5, q.eye)) + skirt * np.clip(low(q), 0, 1) + beard * 0.55 * (q.jaw > 0.35)
        inner = ease(0.08, 0.25, q.leg) * ease(0.0, 0.35, -q.n[:, 0] * np.sign(q.p[:, 0]))  # short between the legs, where they swing
        return np.minimum(a, 0.80 * q.p[:, 2] - 0.04 * knee) * (1 - 0.7 * inner)
    def row(q):
        a = np.where(q.rng.random(len(q.p)) < 0.32, mid, 0)
        a = np.where(q.rng.random(len(q.p)) < light * (q.p[:, 2] > knee * 1.5), pale, a)
        if saddle:
            a = np.where(q.rng.random(len(q.p)) < 0.85 * saddle(q), pale, a)
        d = (q.head > 0.45) | (q.rng.random(len(q.p)) < 0.85 * np.clip(low(q), 0, 1))
        return np.where(d, dark, a)
    h.hair(sh, want, way, length, lambda q: (wide - 0.016 * (q.head > 0.5)) * (1 - 0.65 * (q.head > 0.4) * ease(9, 5, q.eye)), row, lift=0.34, fall=lambda q: 0.55 + 0.3 * front(q), gap=lambda q: 0.012 + 0.055 * q.rng.random(len(q.p)), segs=4, hold=0.55, curl=0.10, thin=0.2)
    # Short hair at the coat's edge on legs and face, and the tail's tuft.
    h.hair(sh, lambda q: np.where((q.leg > 0.3) & (q.paw < 0.3) & (q.p[:, 2] > 0.13 * knee / 0.55), 900, 0), V3([0, 0.25, -1.0]), 0.055, 0.026, dark, lift=0.12, fall=0.3, gap=0.004, segs=2, seed=6)
    t = h.sk.J[h.sk.at["tail03"]][2]
    h.hair(sh, lambda q: np.where((q.tail > 0.6) & (q.p[:, 2] < t + 0.05), 4200 * many, 0), V3([0, 0.1, -1.0]), tuft, 0.040, dark, lift=0.22, fall=0.8, gap=0.0, segs=4, seed=7)


def yak(x):
    h = Hoofed(x, joints={"cog": (0, .40, 1.12), "pelvis": (0, .50, 1.12), "spine01": (0, .32, 1.13), "spine02": (0, -.08, 1.13), "spine03": (0, -.47, 1.13), "neck01": (0, -.80, 1.13), "neck02": (0, -1.03, 1.10),
                          "head": (0, -1.19, 1.06), "tail01": (0, .64, 1.36), "tail02": (0, .76, 1.30), "tail03": (0, .85, 1.10), "tail04": (0, .86, .86), "tail05": (0, .86, .66), "scapula.L": (.15, -.70, 1.44),
                          "upperarm.L": (.20, -.72, .95), "forearm.L": (.23, -.51, .70), "hand.L": (.185, -.52, .37), "frontpaw.L": (.155, -.52, .140), "thigh.L": (.18, .50, 1.28), "shin.L": (.21, .55, .76), "foot.L": (.15, .76, .50),
                          "hindpaw.L": (.17, .79, .190)},
               girth={"all": .84, "pelvis": V3([.86, 1, .9]), "head": .84, "ear": .55}, tilt=20, shape=ox_hump(0.13, -0.55, 0.34, low=1.1, high=1.4), **OX)
    def coat(r):
        # Dark brown, near black, with a rusty bloom on the back; a pale muzzle.
        c = mix(np.tile(V3([0.022, 0.0165, 0.014], np.float32), (len(r.p), 1)), (0.085, 0.052, 0.034), np.clip(0.25 + 0.28 * r.lock + 0.22 * r.hair + 0.20 * r.w1, 0, 1))
        return c
    h.paint(coat, hoof=0.066, nose=((0, -2.20, 1.36), 0.100), wet=(0.050, 0.045, 0.043))
    h.eyes()
    h.horns([(.08, -1.70, 1.61, .050), (.24, -1.70, 1.64, .050), (.41, -1.74, 1.67, .044), (.55, -1.83, 1.79, .035), (.585, -1.88, 1.97, .024), (.52, -1.86, 2.13, .013), (.46, -1.83, 2.20, .003)], (0.20, 0.17, 0.135), (0.022, 0.019, 0.018), rings=(7, 0.04))
    sh = h.sheet([((0.15, 0.115, 0.095), (0.335, 0.245, 0.185), dict(hair=60)), ((0.115, 0.095, 0.085), (0.235, 0.175, 0.145), dict(hair=60)), ((0.095, 0.082, 0.078), (0.185, 0.150, 0.132), dict(hair=60)), ((0.20, 0.145, 0.11), (0.47, 0.34, 0.25), dict(hair=52))])
    ox_wool(h, sh, mane=0.18, body=0.15, skirt=0.42, dark=2, mid=1, pale=3, beard=0.16, tuft=0.42)
    h.move(walk="WalkSlow", lift=0.42, stride=0.78, even=0.07)


def boss(q):
    """The musk ox's cap of horn over the brow, 0..1, at places on the maker's head."""
    x = np.abs(q[:, 0])
    t = (q - V3([0, -1.765, 1.69])) @ V3([0, -0.72, -0.69])
    w = 0.118 - 0.045 * ease(0.08, 0.22, x) + 0.008 * np.sin(q[:, 0] * 70)
    return ease(w, w - 0.022, np.abs(t)) * ease(0.250, 0.225, x) * ease(1.50, 1.54, q[:, 2]) * ease(0.003, 0.014, x)


def muskox(x):
    hump = ox_hump(0.08, -0.48, 0.34, low=0.95, high=1.2)
    def shape(V, W, sk):
        V = hump(V, W, sk)
        q = (V - sk.J[sk.at["head"]]) @ R.turn(X, 30) / 0.80 + V3([0, -1.54, 1.45])
        k = boss(q) * W[:, sk.at["head"]]
        return V + (k * 0.026)[:, None] * unit(V3([0.55, 1, 1]) * (q - V3([0, -1.60, 1.50])) @ R.turn(X, 30).T)
    h = Hoofed(x, joints={"cog": (0, .34, .90), "pelvis": (0, .42, .90), "spine01": (0, .27, .92), "spine02": (0, -.07, .94), "spine03": (0, -.41, .94), "neck01": (0, -.70, .93), "neck02": (0, -.88, .88),
                          "head": (0, -1.01, .82), "tail01": (0, .56, 1.06), "tail02": (0, .60, 1.00), "tail03": (0, .62, .94), "tail04": (0, .62, .89), "tail05": (0, .62, .85), "scapula.L": (.13, -.60, 1.22),
                          "upperarm.L": (.175, -.62, .78), "forearm.L": (.20, -.44, .56), "hand.L": (.165, -.45, .29), "frontpaw.L": (.14, -.45, .115), "thigh.L": (.155, .44, 1.03), "shin.L": (.18, .48, .61), "foot.L": (.135, .66, .40),
                          "hindpaw.L": (.15, .69, .155)},
               girth={"all": .74, "pelvis": V3([.80, 1, .8]), "head": .80, "ear": .40, "tail": .5}, tilt=30, shape=shape, **OX)
    def coat(r):
        # Dark brown guard hair, a pale saddle, whitish stockings and muzzle.
        c = mix(np.tile(V3([0.030, 0.022, 0.017], np.float32), (len(r.p), 1)), (0.120, 0.084, 0.056), np.clip(0.30 + 0.28 * r.lock + 0.22 * r.hair + 0.20 * r.w1, 0, 1))
        c = mix(c, (0.42, 0.35, 0.27), ease(0.44, 0.34, r.p[:, 2] + 0.03 * r.w2) * r.paw * np.clip(0.8 + 0.2 * r.hair, 0, 1))
        c = mix(c, (0.058, 0.046, 0.036), 0.6 * r.head)
        d = np.linalg.norm(r.p - h.head((0, -2.16, 1.36)), axis=1) / h.s
        c = mix(c, (0.40, 0.34, 0.27), ease(0.17, 0.10, d + 0.015 * r.w2 + 0.01 * r.hair) * r.head * 0.8)
        q = h.back(r.p)
        k = boss(q) * ease(0.4, 0.7, r.head) * (1 - r.ear)
        line = K.even(cloud(q * V3([0.10, 1, 1]), 0.010, 3, 12))
        horn = V3([0.27, 0.21, 0.145], np.float32) * np.clip(0.85 + 0.20 * line + 0.15 * r.w3, 0.25, 1.6)[:, None]
        r.more = 0.0012 * line * k
        return mix(c, (0.030, 0.024, 0.019), 0.85 * ease(0.02, 0.25, k)) * (1 - ease(0.35, 0.6, k))[:, None] + horn * ease(0.35, 0.6, k)[:, None]
    h.paint(coat, hoof=0.060, nose=((0, -2.225, 1.40), 0.058), wet=(0.036, 0.030, 0.028))
    h.eyes()
    # The horns' bases meet as a cap over the brow, go down beside the cheeks, and hook out and up.
    h.horns([(.150, -1.765, 1.60, .036, .080), (.205, -1.770, 1.55, .046, .088), (.250, -1.765, 1.46, .046, .072), (.280, -1.765, 1.37, .042, .054), (.310, -1.80, 1.285, .035, .038), (.367, -1.89, 1.255, .026), (.415, -1.975, 1.31, .014), (.425, -2.00, 1.38, .003)],
            (0.27, 0.21, 0.145), (0.030, 0.024, 0.020), side=(0, -0.72, -0.69), flake=1.8)
    sh = h.sheet([((0.17, 0.135, 0.105), (0.37, 0.285, 0.205), dict(hair=60)), ((0.135, 0.108, 0.088), (0.27, 0.205, 0.155), dict(hair=60)), ((0.105, 0.088, 0.076), (0.205, 0.160, 0.128), dict(hair=60)), ((0.36, 0.29, 0.22), (0.68, 0.585, 0.46), dict(hair=52))])
    saddle = lambda q: ease(0.34, 0.10, np.abs(q.p[:, 1] - 0.10)) * ease(1.02, 1.16, q.p[:, 2])
    ox_wool(h, sh, mane=0.20, body=0.17, skirt=0.40, dark=2, mid=1, pale=3, beard=0.20, tuft=0.10, bare=lambda p: boss(h.back(p)) + (np.abs(h.back(p)[:, 0]) < 0.02) * boss(h.back(p) + V3([0.03, 0, 0])) > 0.05, saddle=saddle, many=1.2, wide=0.055)
    h.move(walk="WalkSlow", lift=0.42, stride=0.78, even=0.07)


# ---- Caribou, sheep, gazelle -----------------------------------------------------------------------------------------------

def short_coat(h, sh, row, length=0.030, width=0.013, many=2600, lift=0.10, low=0.10, extra=None, bare=None, segs=2):
    """The soft edge of a short coat: small locks everywhere but on face, feet and ears."""
    def want(q):
        k = (True if bare is None else ~bare(q)) & (q.p[:, 2] > low) & (q.paw < 0.3) & (q.ear < 0.4) & (q.eye > 3.0) & ~((q.head > 0.5) & (q.nose > 0.1))
        return np.where(k, many, 0)
    def way(q):
        a = V3([0, 1.0, -0.55]) * (1 - q.leg)[:, None] + V3([0, 0.12, -1]) * q.leg[:, None]
        return a * (1 - q.head[:, None]) + V3([0, 1.0, 0.3]) * q.head[:, None]
    f = lambda q: length * (1 - 0.45 * q.leg) * (1 - 0.35 * q.head)
    h.hair(sh, want, way, f if extra is None else lambda q: f(q) + extra(q), width, row, lift=lift, fall=0.05, gap=lambda q: 0.001 + 0.005 * q.rng.random(len(q.p)), segs=segs, thin=0.2)


def caribou(x):
    h = Hoofed(x, src="elk", keep=[1, 2, 3], eyes=((2, 1), ()), middle=0.010,
               joints={"cog": (0, .47, .98), "pelvis": (0, .55, .95), "spine01": (0, .40, .99), "spine02": (0, .18, .99), "spine03": (0, -.04, .97), "scapula.L": (.07, -.25, 1.10), "upperarm.L": (.115, -.34, .88), "forearm.L": (.115, -.24, .65),
                       "hand.L": (.115, -.30, .375), "frontpaw.L": (.12, -.34, .142), "neck01": (0, -.41, .93), "neck02": (0, -.60, .99), "head": (0, -.88, 1.15), "thigh.L": (.105, .54, .96), "shin.L": (.12, .50, .68), "foot.L": (.065, .74, .460),
                       "hindpaw.L": (.065, .755, .142), "tail01": (0, .70, 1.05), "tail02": (0, .75, .99), "tail03": (0, .78, .95), "tail04": (0, .80, .92), "tail05": (0, .82, .90)},
               lean=0.7, girth={"all": .88, "head": .84, "neck01": .92, "hand": .98, "foot": .98, "frontpaw": 1.08, "hindpaw": 1.08}, tilt=4)
    def coat(r):
        p = r.p
        c = mix(np.tile(V3([0.070, 0.047, 0.032], np.float32), (len(p), 1)), (0.185, 0.130, 0.088), np.clip(0.35 + 0.22 * r.lock + 0.20 * r.hair + 0.15 * r.w1, 0, 1))
        pale = V3([0.56, 0.49, 0.40], np.float32) * (0.88 + 0.14 * r.hair + 0.08 * r.lock)[:, None]
        t = r.w2 * 0.03 + r.hair * 0.008
        neck = r.neck * ease(-0.36, -0.50, p[:, 1] + t) * (1 - r.head)
        flank = bump(0.70, 0.045, p[:, 2] + t) * ease(-0.30, -0.18, p[:, 1]) * ease(0.42, 0.25, p[:, 1]) * (1 - r.leg)
        rump = ease(0.72, 0.79, p[:, 1] + t) * ease(0.62, 0.72, p[:, 2]) * (1 - r.paw)
        belly = ease(-0.45, -0.75, r.n[:, 2] + 0.15 * r.w2) * (1 - r.leg) * ease(0.72, 0.66, p[:, 2])
        sock = bump(0.105, 0.030, p[:, 2] + 0.3 * t) * r.paw
        k = np.clip(np.maximum.reduce([0.9 * neck, 0.7 * flank, rump, 0.8 * belly, 0.85 * sock]), 0, 1)
        c = c * (1 - k[:, None]) + pale * k[:, None]
        c = mix(c, (0.052, 0.038, 0.029), 0.8 * r.leg * ease(0.60, 0.50, p[:, 2]) * (1 - sock))
        c = mix(c, (0.075, 0.053, 0.039), 0.75 * r.head)
        d = np.linalg.norm(p - h.head((0.03, -1.33, 1.43)), axis=1) / h.s
        c = mix(c, (0.50, 0.44, 0.37), 0.75 * r.head * ease(0.135, 0.075, d + 0.01 * r.w2))
        for s in (1, -1):
            c = mix(c, (0.42, 0.35, 0.28), 0.10 * r.head * ease(3.1, 1.6, r.w3 * 0.5 + np.linalg.norm(p - h.eye[s][0], axis=1) / h.eye[s][1]))
        return c
    h.paint(coat, hoof=0.060, nose=((0.03, -1.335, 1.455), 0.036), wet=(0.035, 0.028, 0.026), hoofs=((0.022, 0.018, 0.016), (0.055, 0.045, 0.038)))
    h.eyes(grow=0.90)
    h.antlers([[(.085, -1.00, 1.68, .030), (.15, -.93, 1.80, .025), (.27, -.78, 1.98, .022), (.39, -.70, 2.22, .020), (.43, -.78, 2.46, .018), (.37, -.95, 2.64, .014), (.31, -1.08, 2.70, .004)],
               [(.085, -1.00, 1.70, .020), (.075, -1.15, 1.75, .018), (.050, -1.28, 1.79, .019), (.040, -1.37, 1.83, .003)], [(.055, -1.24, 1.78, .015), (.05, -1.29, 1.86, .012), (.045, -1.32, 1.93, .003)],
               [(.13, -.94, 1.77, .019), (.18, -1.10, 1.86, .018), (.21, -1.25, 1.96, .016), (.21, -1.34, 2.07, .003)], [(.205, -1.21, 1.93, .015), (.27, -1.30, 1.98, .011), (.31, -1.36, 2.05, .003)],
               [(.385, -.70, 2.20, .015), (.42, -.58, 2.28, .011), (.43, -.50, 2.37, .003)], [(.43, -.80, 2.48, .016), (.48, -.76, 2.63, .011), (.49, -.75, 2.75, .003)], [(.38, -.93, 2.62, .013), (.42, -.95, 2.75, .010), (.42, -.99, 2.86, .003)]],
              (0.085, 0.058, 0.038), (0.40, 0.33, 0.25))
    sh = h.sheet([((0.28, 0.225, 0.18), (0.50, 0.415, 0.335), dict(hair=52)), ((0.60, 0.55, 0.49), (0.86, 0.81, 0.74), dict(hair=52)), ((0.21, 0.175, 0.15), (0.36, 0.30, 0.255), dict(hair=52))])
    def pale(q):
        n = (q.neck > 0.5) & (q.p[:, 1] < -0.45 + 0.06 * q.rng.normal(size=len(q.p))) & (q.head < 0.5)
        b = (q.p[:, 1] > 0.755) & (q.p[:, 2] > 0.68) | (q.n[:, 2] < -0.6) & (q.leg < 0.4) & (q.p[:, 2] < 0.70)
        return np.where(n | b, 1, np.where((q.leg > 0.5) | (q.head > 0.5), 2, 0))
    throat = lambda q: 0.13 * q.neck * ease(0.1, -0.6, q.n[:, 2]) * (1 - q.head)
    short_coat(h, sh, pale, length=0.042, width=0.019, many=1900, low=0.16, extra=lambda q: 0.03 * q.neck)
    h.hair(sh, lambda q: np.where((q.neck > 0.4) & (q.head < 0.6) & (q.n[:, 2] < 0.1), 2600 * ease(0.1, -0.5, q.n[:, 2]), 0), V3([0, 0.45, -1.0]), lambda q: 0.07 + throat(q), 0.030, 1, lift=0.2, fall=0.45, gap=lambda q: 0.004 + 0.02 * q.rng.random(len(q.p)), segs=4, seed=8, curl=0.05)
    h.hair(sh, lambda q: np.where(q.tail > 0.5, 5000, 0), V3([0, 0.5, -1.0]), 0.07, 0.022, 1, lift=0.2, fall=0.2, gap=0.0, segs=2, seed=7)
    h.move(lift=0.9, stride=0.88)


def sheep(x):
    def shape(V, W, sk):
        # The fleece's bulk: everything but head, ears and lower legs swells, in clumps.
        k = 1 - np.clip(W[:, [sk.at[n] for n in HEAD]].sum(1) * 1.3 + W[:, [sk.at[b + s] for b in ("forearm", "hand", "frontpaw", "foot", "hindpaw") for s in (".L", ".R")]].sum(1) * 1.4 + 0.5 * W[:, [sk.at["shin.L"], sk.at["shin.R"]]].sum(1), 0, 1)
        n = np.zeros_like(V)
        c = V3([0, -0.02, 0.50])
        q = V - c
        n = unit(q * V3([1, 0.35, 1]))
        return V + n * (k * (0.050 + 0.007 * cloud(V, 0.05, 2, 3)))[:, None]
    h = Hoofed(x, src="bighorn", keep=[1], eyes=((2, 3), (4, 5)), middle=0.0, shape=shape,
               joints={"cog": (0, .185, .61), "pelvis": (0, .22, .60), "spine01": (0, .15, .615), "spine02": (0, -.01, .62), "spine03": (0, -.17, .61), "neck01": (0, -.33, .62), "neck02": (0, -.40, .69), "head": (0, -.455, .775), "scapula.L": (.035, -.28, .66),
                       "upperarm.L": (.085, -.28, .47), "forearm.L": (.09, -.19, .355), "hand.L": (.075, -.22, .19), "frontpaw.L": (.070, -.235, .075), "thigh.L": (.08, .24, .61), "shin.L": (.095, .19, .40), "foot.L": (.080, .32, .260), "hindpaw.L": (.080, .325, .078),
                       "tail01": (0, .30, .63), "tail02": (0, .335, .58), "tail03": (0, .345, .52), "tail04": (0, .348, .46), "tail05": (0, .345, .42)},
               girth={"all": .80, "head": .80, "hand": .66, "foot": .66, "shin": .72, "forearm": .72, "frontpaw": .68, "hindpaw": .68, "ear": 1.0, "tail": 1.3}, tilt=-46)
    def coat(r):
        p = r.p
        wool = np.clip(1 - 1.5 * r.head - 2 * r.paw, 0, 1)
        g = cells(p, 0.016 * r.one, 5)
        c = mix(np.tile(V3([0.36, 0.29, 0.21], np.float32), (len(p), 1)), (0.64, 0.555, 0.44), np.clip(0.45 + 0.25 * r.lock + 0.2 * r.w1 + 0.3 * (g[:, 1] - 0.4), 0, 1))
        c = mix(c, (0.25, 0.185, 0.125), 0.55 * ease(0.42, 0.26, p[:, 2] + 0.04 * r.w2) * wool)  # mud from the ground up
        face = V3([0.60, 0.51, 0.42], np.float32) * (0.92 + 0.10 * r.hair + 0.05 * r.w2)[:, None]
        return c * wool[:, None] + face * (1 - wool[:, None])
    h.paint(coat, hoof=0.040, nose=((0, -0.775, 0.190), 0.034), wet=(0.30, 0.165, 0.14), hoofs=((0.040, 0.032, 0.026), (0.115, 0.092, 0.070)), lids=(0.09, 0.055, 0.045), photo=0.4)
    h.eyes(inner=(0.42, 0.28, 0.11), outer=(0.20, 0.12, 0.05), slot=0.34)
    sh = h.sheet([((0.50, 0.44, 0.37), (0.84, 0.79, 0.70), dict(hair=70, wave=0.10, tight=0.8, short=0.3)), ((0.44, 0.38, 0.31), (0.73, 0.665, 0.57), dict(hair=70, wave=0.12, tight=0.85, short=0.3)), ((0.60, 0.54, 0.47), (0.90, 0.86, 0.79), dict(hair=70, wave=0.10, tight=0.8, short=0.3))])
    def want(q):
        return np.where((q.leg < 0.55) & (q.ear < 0.3) & ((q.head < 0.55) | (q.nose < -0.35)) & (q.eye > 4) & (q.p[:, 2] > 0.20), 5200, 0)
    row = lambda q: np.where(q.p[:, 2] + 0.05 * q.rng.normal(size=len(q.p)) < 0.36, 1, np.where(q.rng.random(len(q.p)) < 0.25, 2, 0))
    h.hair(sh, want, lambda q: q.rng.normal(size=q.p.shape) * 0.9 + V3([0, 0.3, -0.7]), 0.050, 0.034, row, lift=0.75, fall=0.25, gap=lambda q: 0.004 + 0.016 * q.rng.random(len(q.p)), segs=3, curl=0.55, hold=0.6)
    h.move(lift=0.8, stride=0.9)


def gazelle(x):
    J = {"cog": (0, .039, .122), "pelvis": (0, .048, .122), "spine01": (0, .030, .122), "spine02": (0, 0, .120), "spine03": (0, -.028, .115), "neck01": (0, -.055, .118), "neck02": (-.001, -.072, .130), "head": (-.002, -.085, .146),
         "jaw": (-.004, -.094, .128), "tail01": (0, .062, .130), "tail02": (-.002, .069, .118), "tail03": (-.0045, .0705, .105), "tail04": (-.008, .070, .093), "tail05": (-.0105, .068, .086), "ear.L": (.0115, -.0885, .1555), "ear.R": (-.0135, -.084, .157),
         "scapula.L": (.008, -.030, .125), "upperarm.L": (.014, -.040, .092), "forearm.L": (.0165, -.030, .075), "hand.L": (.0165, -.037, .043), "frontpaw.L": (.0165, -.043, .013),
         "scapula.R": (-.008, -.026, .125), "upperarm.R": (-.014, -.034, .092), "forearm.R": (-.0165, -.020, .075), "hand.R": (-.0165, -.024, .043), "frontpaw.R": (-.0165, -.025, .013),
         "thigh.L": (.014, .045, .115), "shin.L": (.017, .040, .082), "foot.L": (.0165, .070, .052), "hindpaw.L": (.0165, .065, .014),
         "thigh.R": (-.014, .043, .115), "shin.R": (-.017, .030, .083), "foot.R": (-.0165, .057, .050), "hindpaw.R": (-.0165, .051, .014)}
    thick = {"all": .020, "neck01": .014, "neck02": .010, "head": .011, "jaw": .004, "ear": .004, "tail01": .006, "tail02": .006, "tail03": .006, "tail04": .006, "tail05": .006, "pelvis": .017, "scapula": .010, "upperarm": .011, "forearm": .007,
             "hand": .0045, "frontpaw": .005, "thigh": .014, "shin": .009, "foot": .005, "hindpaw": .005, "out": .003}
    h = Hoofed(x, src="gazelle", keep=[0], eyes=((2, 1), ()), middle=-.003, yaw=10, scale=4.9, rig=(J, thick),
               joints={"cog": (0, .19, .605), "pelvis": (0, .235, .60), "spine01": (0, .147, .60), "spine02": (0, 0, .59), "spine03": (0, -.137, .565), "neck01": (0, -.265, .585), "neck02": (0, -.335, .665), "head": (0, -.375, .765),
                       "scapula.L": (.04, -.147, .612), "upperarm.L": (.068, -.19, .45), "forearm.L": (.076, -.125, .37), "hand.L": (.074, -.15, .21), "frontpaw.L": (.072, -.172, .062), "thigh.L": (.068, .215, .565), "shin.L": (.078, .17, .40),
                       "foot.L": (.074, .315, .25), "hindpaw.L": (.072, .285, .066), "tail01": (0, .305, .64), "tail02": (0, .338, .58), "tail03": (0, .346, .515), "tail04": (0, .342, .455), "tail05": (0, .335, .42)},
               lean=0.9, girth={"all": .96, "head": 1.0, "hand": .84, "foot": .84, "frontpaw": .92, "hindpaw": .92})
    tone = lambda p, t: p[:, 2] - 0.13 * p[:, 1] + t
    def coat(r):
        p = r.p
        t = 0.010 * r.w2 + 0.004 * r.hair
        c = mix(np.tile(V3([0.290, 0.128, 0.050], np.float32), (len(p), 1)), (0.48, 0.255, 0.115), np.clip(0.42 + 0.20 * r.lock + 0.18 * r.hair + 0.15 * r.w1, 0, 1))
        white = V3([0.72, 0.665, 0.58], np.float32) * (0.90 + 0.08 * r.hair + 0.04 * r.lock)[:, None]
        z = tone(p, t)
        body = (1 - r.leg) * (1 - r.head) * (1 - r.tail)
        c = mix(c, (0.56, 0.35, 0.19), 0.6 * body * bump(0.535, 0.022, z) * ease(-0.24, -0.17, p[:, 1]) * ease(0.24, 0.16, p[:, 1]))
        band = body * bump(0.482, 0.028, z) ** 0.5 * (np.abs(z - 0.482) < 0.034) * ease(-0.200, -0.165, p[:, 1] + t) * ease(0.185, 0.140, p[:, 1] + t)
        outer = np.clip(r.mp.of(h.of("thigh", "shin", "upperarm", "scapula")) * 1.4, 0, 1) * ease(-0.2, 0.3, r.n[:, 0] * np.sign(p[:, 0]))
        under = ease(0.456, 0.446, z) * ease(-0.27, -0.16, p[:, 1] - 0.3 * (0.45 - p[:, 2])) * (1 - r.leg) * (1 - r.head) * (1 - outer)
        inside = ease(0.1, 0.5, -r.n[:, 0] * np.sign(p[:, 0])) * np.clip(r.leg + (p[:, 2] < 0.44), 0, 1) * (1 - r.head)
        rump = ease(0.45, 0.75, r.n[:, 1]) * ease(0.25, 0.30, p[:, 1]) * (np.abs(p[:, 0]) < 0.055 + t) * (p[:, 2] > 0.36) * (1 - r.tail)
        k = np.clip(np.maximum.reduce([under, 0.95 * inside, rump, ease(-0.3, -0.7, r.n[:, 2]) * r.neck * 0.5]), 0, 1)
        c = c * (1 - k[:, None]) + white * k[:, None]
        c = mix(c, (0.022, 0.016, 0.013), np.clip(band * 1.1, 0, 0.96) * np.clip(0.95 + 0.05 * r.hair, 0, 1))
        c = mix(c, (0.030, 0.022, 0.018), 0.92 * r.tail * ease(0.62, 0.58, p[:, 2]))
        face = np.clip(r.old * V3([1.12, 0.94, 0.78], np.float32), 0, 0.8) * np.clip(1 + 0.10 * r.hair, 0.6, 1.4)[:, None]
        k = ease(0.35, 0.8, r.head) * (1 - r.ear)
        return c * (1 - k[:, None]) + face * k[:, None]
    h.paint(coat, hoof=0.034, nose=((-.004, -.1115, .1165), .0042 * 4.9), wet=(0.030, 0.022, 0.021), photo=0.35, short=(0.0008, 0.030))
    h.eyes(inner=(0.055, 0.030, 0.018), outer=(0.030, 0.017, 0.012), grow=1.03)
    sh = h.sheet([((0.52, 0.365, 0.23), (0.655, 0.475, 0.31), dict(hair=80, thick=1.5, spread=0.95)), ((0.80, 0.76, 0.70), (0.93, 0.90, 0.85), dict(hair=80, thick=1.5, spread=0.95)), ((0.13, 0.11, 0.10), (0.24, 0.20, 0.175), dict(hair=80, thick=1.5, spread=0.95))])
    def row(q):
        z = tone(q.p, 0.003 * q.rng.normal(size=len(q.p)))
        a = np.where((z < 0.450) & (q.fore < 0.4) & (q.p[:, 1] > -0.16) & (q.p[:, 1] < 0.13) & (q.leg < 0.3) | (q.n[:, 0] * np.sign(q.p[:, 0]) < -0.35) & (q.p[:, 2] < 0.44) | (q.n[:, 1] > 0.7) & (np.abs(q.p[:, 0]) < 0.05) & (q.p[:, 1] > 0.27), 1, 0)
        return np.where((np.abs(z - 0.482) < 0.031) & (q.p[:, 1] > -0.175) & (q.p[:, 1] < 0.150) & (q.leg < 0.4) & (np.abs(q.n[:, 0]) > 0.3), 2, a)
    short_coat(h, sh, row, segs=1, length=0.0105, width=0.0050, many=26000, low=0.09, lift=0.07, bare=lambda q: (h.back(q.p)[:, 2] > 0.157 * 4.9) | (q.head > 0.7))
    h.hair(sh, lambda q: np.where((q.tail > 0.5) & (q.p[:, 2] < 0.62), 30000, 0), V3([0, 0.1, -1.0]), 0.055, 0.012, 2, lift=0.25, fall=0.4, gap=0.0, segs=2, seed=7)
    h.move(run="Sprint", stride=0.93)
    x.clips["Gallop"].add("neck01", R.turn(X, -13))  # carried higher than the elk's
    x.clips["Gallop"].add("head", R.turn(X, 9))


# ---- Cougar: not hoofed, but made the same way --------------------------------------------------------------------------------

def cougar(x):
    J = {"cog": (0, 39, 96), "pelvis": (0, 48, 95), "spine01": (0, 30, 97), "spine02": (0, 0, 96), "spine03": (0, -28, 94), "neck01": (0, -55, 90), "neck02": (0, -70, 97), "head": (0, -82, 104), "jaw": (0, -90, 91),
         "tail01": (0, 66, 98), "tail02": (0, 90, 99), "tail03": (0, 114, 99.5), "tail04": (0, 138, 100), "tail05": (0, 158, 101), "ear.L": (9.5, -90, 113), "scapula.L": (8, -38, 100), "upperarm.L": (13, -48, 72), "forearm.L": (15, -41, 52),
         "hand.L": (14.5, -45, 26), "frontpaw.L": (14, -50, 9), "thigh.L": (11, 50, 88), "shin.L": (14, 41, 55), "foot.L": (13, 63, 32), "hindpaw.L": (13, 54, 9)}
    thick = {"all": 18, "neck01": 14, "neck02": 12, "head": 10, "jaw": 4, "ear": 4, "tail01": 6, "tail02": 6, "tail03": 6, "tail04": 6, "tail05": 6, "scapula": 11, "upperarm": 11, "forearm": 7.5, "hand": 6, "frontpaw": 7,
             "thigh": 15, "shin": 9, "foot": 6, "hindpaw": 7, "out": 2}
    def shape(V, W, sk):
        V = V.copy()
        V[:, 2] += 0.012 * bump(0.40, 0.12, V[:, 1]) * ease(0.6, 0.7, V[:, 2])  # high hips
        k = 1 - W[:, [sk.at[n] for n in HEAD]].sum(1)
        V[:, 2] += 0.045 * bump(0.12, 0.17, V[:, 1]) * ease(0.52, 0.42, V[:, 2]) * k * (np.abs(V[:, 0]) < 0.2)  # a tucked belly
        return V
    x.blades = 0.11
    def calm(V, W, sk):  # the fold between foreleg and chest, and the deep grooves of the paws, evened out
        arm = bump(-0.24, 0.15, V[:, 1]) * ease(0.24, 0.32, V[:, 2]) * ease(0.56, 0.46, V[:, 2]) * ease(0.13, 0.08, np.abs(V[:, 0]))
        paw = W[:, [sk.at[b + q] for b in ("frontpaw", "hindpaw") for q in (".L", ".R")]].sum(1) * ease(0.012, 0.030, V[:, 2])
        side = 0.8 * bump(0.10, 0.22, V[:, 1]) * ease(0.32, 0.38, V[:, 2]) * ease(0.58, 0.50, V[:, 2])
        return np.maximum.reduce([arm, 0.10 * paw, side])
    h = Hoofed(x, calm=calm, src="puma", keep=[0, 1, 2, 4, 5, 9, 14], eyes=("of", 9), scale=0.0068, rise=78.6, rig=(J, thick), shape=shape,
               joints={"cog": (0, .265, .635), "pelvis": (0, .325, .63), "spine01": (0, .205, .645), "spine02": (0, 0, .64), "spine03": (0, -.19, .625), "neck01": (0, -.36, .605), "neck02": (0, -.455, .65), "head": (0, -.530, .70),
                       "scapula.L": (.055, -.26, .665), "upperarm.L": (.088, -.325, .48), "forearm.L": (.094, -.255, .345), "hand.L": (.088, -.290, .170), "frontpaw.L": (.085, -.325, .0485), "thigh.L": (.075, .335, .585), "shin.L": (.090, .255, .37),
                       "foot.L": (.080, .425, .220), "hindpaw.L": (.080, .375, .0485), "tail01": (0, .440, .640), "tail02": (0, .535, .603), "tail03": (0, .622, .480), "tail04": (0, .685, .310), "tail05": (0, .790, .225)},
               lean=1.0, girth={"all": V3([.90, 1, .92]), "head": .94, "tail": 1.12, "neck01": .92, "neck02": .95, "hand": .90, "foot": .92, "frontpaw": .80, "hindpaw": .80, "forearm": .95, "shin": .95})
    def coat(r):
        p = r.p
        t = 0.02 * r.w2 + 0.008 * r.hair
        c = mix(np.tile(V3([0.225, 0.118, 0.055], np.float32), (len(p), 1)), (0.43, 0.260, 0.140), np.clip(0.45 + 0.22 * r.lock + 0.34 * r.hair + 0.15 * r.w1 + 0.10 * r.w2, 0, 1))
        c = mix(c, (0.085, 0.045, 0.026), np.clip(-0.35 - 0.45 * r.hair, 0, 0.5) * (1 - r.head))  # dark tips
        c = mix(c, (0.150, 0.080, 0.042), 0.5 * bump(0, 0.045, p[:, 0]) * ease(0.5, 0.9, r.n[:, 2]) * (1 - r.head))
        pale = V3([0.58, 0.475, 0.355], np.float32) * (0.90 + 0.09 * r.hair + 0.05 * r.lock)[:, None]
        under = ease(-0.05, -0.85, r.n[:, 2] + t * 4) * (1 - r.paw) * (1 - r.tail)
        inside = ease(-0.3, 0.95, -r.n[:, 0] * np.sign(p[:, 0]) + t * 4) * ease(0.50, 0.32, p[:, 2]) * (1 - r.head) * (1 - r.tail) * 0.8
        chest = ease(-0.36, -0.42, p[:, 1] + t) * bump(0, 0.06, p[:, 0]) * ease(-0.2, 0.1, -r.n[:, 1]) * ease(0.62, 0.52, p[:, 2]) * (1 - r.head)
        k = np.clip(np.maximum(under * (1 - 0.7 * ease(0.03, 0.09, np.abs(p[:, 0])) * ease(0.50, 0.34, p[:, 2])), 0.8 * chest), 0, 1) * ease(0.24, 0.36, p[:, 2])
        c = c * (1 - inside[:, None]) + V3([0.50, 0.365, 0.245], np.float32) * (0.90 + 0.11 * r.hair + 0.06 * r.lock)[:, None] * inside[:, None]
        c = c * (1 - k[:, None]) + pale * k[:, None]
        tip = ease(0.76, 0.84, p[:, 1]) * r.tail
        c = mix(c, (0.030, 0.021, 0.016), 0.92 * tip)
        # The face: white muzzle, chin and brows' inner corners, dark patches where the whiskers grow, black behind the ears.
        q = h.back(p) / 0.0068 - V3([0, 0, 0])
        face = r.head * (1 - r.ear)
        ax = np.abs(q[:, 0])
        e = 0.8 * r.w2 + 0.4 * r.hair
        muz = face * ease(0, 1.5, 93.0 - q[:, 2] + e) * ease(-92, -96, q[:, 1] + e)
        chin = face * ease(0, 2.0, 87.0 - q[:, 2] + e) * ease(-72, -84, q[:, 1] + e)
        brow = face * bump(4.0, 1.6, ax) * bump(103.6, 1.7, q[:, 2]) * ease(-92, -95, q[:, 1]) * 0.45
        cheek = face * bump(6.8, 2.0, ax) * bump(95.0, 1.8, q[:, 2]) * 0.35
        c = mix(c, (0.70, 0.62, 0.52), np.clip(np.maximum.reduce([muz, chin, brow, cheek]), 0, 0.95) * np.clip(0.92 + 0.08 * r.hair, 0, 1))
        dark = face * bump(5.6, 1.5, ax + 0.3 * e) * bump(90.6, 2.6, q[:, 2] + 0.5 * e) * ease(-93, -97, q[:, 1])
        c = mix(c, (0.045, 0.030, 0.023), 0.85 * np.clip(dark * 1.3, 0, 1))
        c = mix(c, (0.045, 0.032, 0.026), 0.85 * ease(0.4, 0.8, r.ear) * ease(0.0, 0.5, r.n[:, 1]))
        M0 = h.M0[r.mp.f]
        g = cells(p, 0.0022 * r.one, 6)
        pat = (1 - 0.4 * ease(0.3, 0, g[:, 1]))[:, None]
        for i, v in ((1, (0.36, 0.165, 0.130)), (2, (0.055, 0.035, 0.030)), (4, (0.30, 0.11, 0.10)), (5, (0.70, 0.62, 0.48)), (14, (0.050, 0.036, 0.032))):
            k = M0 == i
            c[k] = (V3(v, np.float32) * pat * (1 + 0.12 * r.w3)[:, None])[k]
        r.wet = np.isin(M0, (1, 2, 4, 5))
        return c
    h.paint(coat, hoof=0.0005, photo=0.35, short=(0.0005, 0.010), bumps=0.6, lids=(0.022, 0.016, 0.014))
    h.eyes(inner=(0.40, 0.27, 0.10), outer=(0.24, 0.17, 0.07), slot=0.34, pupil="round", look=(0.36, -1, 0.10), reach=0.92, rim=0.12, grow=1.0)
    sh = h.sheet([((0.47, 0.35, 0.24), (0.60, 0.47, 0.34), dict(hair=80, thick=1.5, spread=0.95)), ((0.74, 0.68, 0.60), (0.89, 0.845, 0.77), dict(hair=80, thick=1.5, spread=0.95)), ((0.56, 0.45, 0.33), (0.72, 0.60, 0.46), dict(hair=80, thick=1.5, spread=0.95)), ((0.16, 0.13, 0.115), (0.27, 0.22, 0.19), dict(hair=80, thick=1.5, spread=0.95))])
    def row(q):
        a = np.where((q.n[:, 2] < -0.5) & (q.leg < 0.4) | (-q.n[:, 0] * np.sign(q.p[:, 0]) > 0.55) & (q.p[:, 2] < 0.40), np.where((q.leg > 0.3) | (q.n[:, 2] > -0.5), 2, 1), 0)
        return np.where((q.tail > 0.5) & (q.p[:, 1] > 0.80), 3, np.where(q.tail > 0.5, 0, a))
    short_coat(h, sh, row, segs=1, length=0.0115, width=0.0052, many=24000, low=0.10, lift=0.08, bare=lambda q: q.head > 0.6)
    ws = []
    rng = np.random.default_rng(4)
    for s in (1, -1):
        for a in range(12):
            o = h.head(V3([s * (4.6 + 0.35 * (a % 4)), -101.0 + 0.9 * (a % 4), 90.2 + 0.95 * (a // 4)]) * 0.0068)
            g = unit(V3([s * 1.0, 0.45 + 0.4 * rng.random(), -0.15 + 0.22 * (a // 4) + 0.1 * rng.normal()])) * rng.uniform(0.07, 0.12)
            q = C.tube([np.r_[o, .0004], np.r_[o + g * 0.5 + V3([0, 0, .005]), .00028], np.r_[o + g - V3([0, 0, .012]), .00008]], n=8, spokes=4)
            w = np.zeros((len(q[0]), len(h.sk)))
            w[:, h.sk.at["head"]] = 1
            ws.append(C.flat(q[0], q[1], np.full((len(q[1]), 3, 2), 0.5), C.normals(q[0], q[1]), w))
    pale = h.x.stem("Whisker_Color.jpg")
    K.save(pale, np.full((8, 8, 3), 0.86, np.float32) + np.random.default_rng(1).normal(size=(8, 8, 1)).astype(np.float32) * 0.03)
    x.part(C.merged(ws), x.material("Whisker", {"colour": pale, "gloss": 0.35}))
    sk = h.sk
    k = h.of("tail02", "tail03", "tail04", "tail05") < 0.3
    body = (h.V[k][::9], h.W[k][::9])
    k = h.of(*HEAD[:2]) > 0.7
    face = (h.V[k][::9], h.W[k][::9])
    tail = (h.V[h.of("tail02", "tail03", "tail04", "tail05") > 0.5][::3], h.W[h.of("tail02", "tail03", "tail04", "tail05") > 0.5][::3])
    cat = R.Donor(os.path.join(x.a.donors, "Leopard.glb"))  # a real cat's walk and run
    c = {"Idle": M.small_pose(sk, 6.0, look=0.7), "Walk": R.followed(sk, cat, "Walk", LEOPARD, pace=1.15, low=0.035),
         "Gallop": R.followed(sk, cat, "Run", LEOPARD, low=0.03, turns={"spine": 0.8, "pelvis": 0.85}), "Attack": M.small_act(sk, "Attack", far=0.20), "Hit": M.small_act(sk, "Hit"), "Eating": M.cat_eat(sk),
         "Rest": M.cat_down(sk, *body), "Sleep": M.cat_down(sk, *body, how="sleep"), "Sit": M.cat_down(sk, *body, how="sit"),
         "LieDown": M.cat_down(sk, *body, seconds=1.6, into=lambda t: ease(0, 1, t)), "WakeUp": M.cat_down(sk, *body, seconds=1.3, into=lambda t: ease(1, 0, t)), "Death": M.small_die(sk, *body)}
    for n in ("Walk", "Gallop"):
        t = 2 * np.pi * np.linspace(0, 1, c[n].n)
        M.tail_sway(c[n], t, 3.5)
        if n == "Gallop":
            c[n].add("tail01", R.turn(X, 24))
            c[n].add("tail03", R.turn(X, 14))
    M.lay_tail(c["Death"], 0.03, ease(0.4, 0.9, np.linspace(0, 1, c["Death"].n)))
    for n in ("Sit", "Rest", "Sleep", "LieDown", "WakeUp"):  # it lies on its folded legs, not in the ground with them
        P = c[n].places()
        c[n].T[:, 2] += [max(-R.skin(c[n], h.V[::9], h.W[::9], f, P)[:, 2].min(), 0) for f in range(c[n].n)]
        for up, lo, end in (("upperarm", "forearm", "hand"), ("thigh", "shin", "foot")):
            for q in (".L", ".R"):
                R.reach(c[n], (up + q, lo + q, end + q), P[:, sk.at[end + q]])
    reach_down(c["Eating"], *face)
    for n in ("Eating", "Sleep"):
        lift_off(c[n], *face, 0.0)
    for n in c:
        lift_off(c[n], *tail, 0.004, (("tail01", 0.4), ("tail02", 0.3), ("tail03", 0.3)), "tail05", 1.0)
    x.clips = c
