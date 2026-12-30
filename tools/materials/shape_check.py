"""shape_check.py: what no surface can save, for a model of either game (check_surfaces.py calls it; numpy only).
 unlaid     over 5 % of a slot has no texture placement: no picture can lie on it, it comes out as one colour
 stretched  over 12 % of the model shows its picture pulled more than 3 times longer one way than the other
 clay       a stone, wood or metal relief whose front has no true planes (cut stone 74 % and more, clay about 50 %, limit 62 %), or a straight bar that wobbles
 stamped    the same flat ornament three times or more in one model with clear space between
Built from the city's gate.py and crude_check.py, which also look at loose ends and round ornament."""
import re, collections
import numpy as np
HARD = re.compile(r"stone|marble|granite|slate|plaster|clay|concrete|sandstone|limestone|travertine|basalt|PalGrey", re.I)


def weld(P):
    k = np.round(P * 2000).astype("i8"); h = (k[:, 0] * 6364136223846793005 + k[:, 1] * 1442695040888963407 + k[:, 2] * 2862933555777941757)
    return np.unique(h, return_inverse=True)[1].ravel()


def loose(P, F):
    W = weld(P)[F]; lab = np.arange(W.max() + 1)
    while True:
        m = lab[W].min(1); new = lab.copy()
        for q in range(3): np.minimum.at(new, W[:, q], m)
        new = new[new]
        if (new == lab).all(): return lab[W[:, 0]]
        lab = new


def laid(P, U, F):
    """area, area with no placement, area pulled out of shape"""
    a, b = P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]]; n = np.cross(a, b); A = np.linalg.norm(n, axis=1); ok = A > 1e-9
    if U is None: return A.sum() / 2, A.sum() / 2, 0.
    s, t = U[F[:, 1]] - U[F[:, 0]], U[F[:, 2]] - U[F[:, 0]]; L = np.linalg.norm(a, axis=1) + 1e-12; x2 = (a * b).sum(1) / L; y2 = A / L
    # texture placement per metre along the surface, as a 2 x 2 matrix; its two singular values say how far each way is pulled
    i, j = s / L[:, None], None; j = (t - i * x2[:, None]) / np.maximum(y2, 1e-12)[:, None]
    e, f, g = (i * i).sum(1), (i * j).sum(1), (j * j).sum(1); d = np.sqrt(np.maximum((e - g) ** 2 / 4 + f * f, 0)); hi, lo = np.sqrt((e + g) / 2 + d), np.sqrt(np.maximum((e + g) / 2 - d, 0))
    none = ok & (lo < 1e-5); return A.sum() / 2, A[none].sum() / 2, A[ok & ~none & (hi > 3 * lo)].sum() / 2


def true_planes(area, unit, n):
    q = unit @ n; fr = np.abs(q) > .35
    if area[fr].sum() <= 0: return 1.
    k = np.round(unit[fr] * 28).astype(int); _, i = np.unique(k[:, 0] * 4096 + k[:, 1] * 64 + k[:, 2], return_inverse=True); a = np.bincount(i.ravel(), area[fr]); return float(np.sort(a)[::-1][:6].sum() / a.sum())


def wobble(Q, e):
    z = Q[:, 2]; b = np.linspace(z.min(), z.max(), 13); m = np.array([[Q[(z >= l) & (z <= r)][:, k].mean() if ((z >= l) & (z <= r)).sum() > 5 else np.nan for k in (0, 1)] for l, r in zip(b, b[1:])]); m = m[~np.isnan(m).any(1)]
    if len(m) < 8: return 0.
    t = np.arange(len(m)); r = m[:, 1] - np.polyval(np.polyfit(t, m[:, 1], 1), t); return float(np.ptp(r) / e[1]) if np.abs(np.diff(np.sign(r))).sum() / 2 > 3 else 0.


def faults(prims):
    """prims: [(slot name, points in metres, placement or None, triangles)] -> {fault: what and where}"""
    out = {}; whole = pulled = 0.; stamps = collections.defaultdict(list); slots = collections.defaultdict(lambda: [0., 0.])
    for name, P, U, F in prims:
        if not len(F): continue
        A, no, pull = laid(P, U, F); slots[name][0] += A; slots[name][1] += no; whole += A; pulled += pull
        if not HARD.search(name) or len(F) < 150: continue
        T = P[F]; n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); a = np.linalg.norm(n, axis=1); u = n / (a[:, None] + 1e-15); il = loose(P, F); o = np.argsort(il, kind="stable"); cut = np.r_[0, np.flatnonzero(np.diff(il[o])) + 1, len(il)]
        for s, t in zip(cut[:-1], cut[1:]):
            if t - s <= 150: continue
            f = o[s:t]; X = T[f].reshape(-1, 3); c = X.mean(0); _, E = np.linalg.eigh((X - c).T @ (X - c) / len(X)); Q = (X - c) @ E; e = np.ptp(Q, axis=0); at = [round(float(v), 1) for v in c]
            if len(f) > 2500 and e[0] < .45 * e[1] and true_planes(a[f], u[f], E[:, 0]) < .62: out.setdefault("clay", f"{name} at {at}: carving without true planes")
            if len(f) > 900 and e[2] > 7 * e[1] and e[1] < 1.9 * max(e[0], 1e-3) and wobble(Q, e) > .07: out.setdefault("clay", f"{name} at {at}: a straight bar that wobbles")
            if .3 < e[1] and e[2] < 1.6 * e[1] and e[0] < .35 * e[1] and sum(a[f][np.abs(u[f] @ E[:, q]) > .985].sum() for q in range(3)) < .86 * a[f].sum(): stamps[(len(f), *np.round(np.sort(e) * 50).astype(int), name)].append(c)
    for k, v in stamps.items():
        if len(v) > 2 and min(np.linalg.norm(p - q) for i, p in enumerate(v[:40]) for q in v[:i]) > 3.2 * max(k[1:4]) / 50: out["stamped"] = f"{k[-1]}: the same ornament {len(v)} times"
    bad = [f"{k} ({n / a:.0%})" for k, (a, n) in slots.items() if n > .05 * a and n > .002]
    if bad: out["unlaid"] = ", ".join(bad[:4]) + " has no texture placement"
    if pulled > .12 * whole: out["stretched"] = f"{pulled / whole:.0%} of the model"
    return out
