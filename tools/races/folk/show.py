"""Pictures of the elves and dwarves without Unreal: the shared body with the race's shapes, the newest shared human skin and eyes (tools/makehuman/face_preview.py), the game's
hair styles, beards of their own (beard.py) and the game's garments in scanned cloth. Always clothed.
    python3 show.py <MH> <work> make elf:f0 dwarf:m1 ...         a scene per person, <work>/<race>_<sex><i>/
    python3 show.py <MH> <work> group out.png elf:f0 ... [px= s=]   |   face out.png dwarf:m0 [yaw= wide= px= s= dz=]
<work>: Creator*.npz (the game's bodies and garments), eye/ and micro.png (eye_sheet.py, lash_cards.py, skin_micro.py), brows (brows.cpp built). Light and glow are Blender's: a preview."""
import json, os, subprocess, sys
import numpy as np, cv2
import folk, people
from folk import B, ME, MR, S, REPO
from scipy.spatial import cKDTree
import eye_bake as EB, eye_preview as PV, eye_turn as ET, eye_pieces as EP, face_preview as FP, skin_preview as SP, skin_layers
HERE = os.path.dirname(os.path.abspath(__file__)); SHEETS = "/mnt/project-files/materials/textures"; unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)
TILE = dict(Linen=.24, Twill=.22, Cotton=.26, Silk=.24, Wool=.22, Knit=.24, Leather=.5, Suede=.5, Bronze=.25, Brass=.25, Felt=.5)


def normals(p, t):
    n = np.zeros_like(p); f = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]); [np.add.at(n, t[:, k], f) for k in range(3)]; return unit(n)
def near(src, val, q, k=6):
    d, i = cKDTree(src).query(q, k=k); w = 1 / np.maximum(d, 1e-5) ** 2; w /= w.sum(1, keepdims=True); return (val[i] * w[..., None]).sum(1)
def rings(t, n):
    import scipy.sparse as sp
    e = np.r_[t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]; A = sp.coo_matrix((np.ones(len(e) * 2), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(n, n)).tocsr(); A.data[:] = 1; return sp.diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A


def patched(c0, t):
    "a single missing face in a garment (the fisherman's jumper has one on the breastbone) is closed"
    u, i, j = np.unique(c0.round(5), axis=0, return_index=True, return_inverse=True); w = j.ravel()[t]; e = np.r_[w[:, [0, 1]], w[:, [1, 2]], w[:, [2, 0]]]; at = np.r_[t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]; have = set(map(tuple, e.tolist())); nxt = {b: (a, q) for (a, b), q in zip(e.tolist(), at[:, 1]) if (b, a) not in have}; new = []
    while nxt:
        s = next(iter(nxt)); loop, k = [], s
        while k in nxt: k, q = nxt.pop(k); loop.append(q)
        if 3 <= len(loop) <= 6 and k == s: new += [(loop[0], loop[j], loop[j + 1]) for j in range(1, len(loop) - 1)]
    return np.r_[t, np.array(new, t.dtype)] if new else t


def stiff(c0, t, c, big=.03):
    "buttons and buckles ride on the cloth in one piece: they turn and move but never bend"
    import scipy.sparse as sp
    from scipy.sparse.csgraph import connected_components
    _, j = np.unique(c0.round(5), axis=0, return_inverse=True); w = j.ravel()[t]; n = w.max() + 1; lab = connected_components(sp.coo_matrix((np.ones(len(w) * 2), (np.r_[w[:, 0], w[:, 1]], np.r_[w[:, 1], w[:, 2]])), shape=(n, n)), False)[1][j.ravel()]; c = c.copy()
    for k in np.unique(lab):
        m = np.nonzero(lab == k)[0]; a = c0[m]
        if np.ptp(a, 0).max() > big: continue
        ca, cb = a.mean(0), c[m].mean(0); near_ = np.nonzero((np.linalg.norm(c0 - ca, axis=1) < .05) & (lab != k))[0]; A, B_ = (c0[near_], c[near_]) if len(near_) > 6 else (a, c[m]); U, _, V = np.linalg.svd((A - A.mean(0)).T @ (B_ - B_.mean(0))); R = (U @ np.diag([1, 1, np.sign(np.linalg.det(U @ V))]) @ V); c[m] = (a - ca) @ R + cb
    return c


class Dressed:
    def __init__(o, F, race, sex, i, work):
        o.F, o.race, o.sex, o.i = F, race, sex, i; R = people.RACES[race]; o.who = R[sex][i]; o.look = people.LOOKS[o.who["name"]]; z = o.z = np.load(os.path.join(work, {"f": "CreatorFemale.npz", "m": "CreatorMale.npz"}[sex])); m = json.loads(bytes(z["meta"]).decode()); o.bones = m["bones"]
        b0 = F.base[sex]; o.lo = b0[:S, 2].min(); up = np.array([0, 0, -o.lo]); o.b0 = b0 + up; o.w = {**R["builds"][sex], **o.who.get("builds", {})}; o.p = F.person(race, sex, i) + F.uneven(o.who["seed"], o.who.get("uneven", 1.0)) + up; o.p[:, 2] -= 0
        q = np.array([f for f in F.h.faces if max(f) < S]); o.quads = q; o.tri = np.r_[q[:, [0, 1, 2]], q[:, [0, 2, 3]]]; o.tri = o.tri[(o.tri[:, 0] != o.tri[:, 1]) & (o.tri[:, 1] != o.tri[:, 2]) & (o.tri[:, 0] != o.tri[:, 2])]
        o.skinw = z["body/bones"], z["body/weights"]; o.at = cKDTree(z["body/base"]).query(o.b0[:S])[1]; o.pose = z["pose/stand"]; o.arm = np.array([x.startswith(("upperarm", "lowerarm", "hand", "index", "middle", "ring", "pinky", "thumb", "arm_soft")) for x in o.bones]); o.hip = .5 * (b0[F.h.joint_verts["thigh_l"]].mean(0)[2] + b0[F.h.joint_verts["thigh_r"]].mean(0)[2]) - o.lo; o.k = 1 + R["legLength"]; o.leg = np.array([x.startswith(("thigh", "calf", "foot", "ball")) for x in o.bones]); o.hipx = abs(b0[F.h.joint_verts["thigh_l"]].mean(0)[0]); o.close = 4.0 if race == "elf" else {"m": 1.6, "f": 2.4}[sex]
    def arms(o, q, b, w):
        "the race's arm length, as the game's own arm setting does it: drawn in along the straight of the arm, the hand whole"
        k = 1 + people.RACES[o.race].get("armLength", 0); hang = np.radians(getattr(o, "hang", 0))
        q = q.copy(); aw = (w * o.arm[b]).sum(1) / w.sum(1)
        for s, c in ((1, "l"), (-1, "r")):
            at = lambda n: (o.pose[o.bones.index(n)] @ np.r_[o.p[o.F.h.joint_verts[n]].mean(0), 1])[:3]; a, h = at("upperarm_" + c), at("hand_" + c); ax = (h - a) / np.linalg.norm(h - a); t = np.clip((q - a) @ ax, 0, np.linalg.norm(h - a)); side = (q[:, 0] * s > 0) * aw; q -= (side * t * (1 - k))[:, None] * ax; v = q - a; an = -hang * s * side; q = np.stack([a[0] + v[:, 0] * np.cos(an) - v[:, 2] * np.sin(an), q[:, 1], a[2] + v[:, 0] * np.sin(an) + v[:, 2] * np.cos(an)], 1)
            if getattr(o, "turn", 0):        # the forearm turned out about the elbow, so a broad body's hands hang beside the thighs and not across them
                e = at("lowerarm_" + c); e = a + (e - a) * k; v = e - a; h0 = -hang * s; e = a + [v[0] * np.cos(h0) - v[2] * np.sin(h0), v[1], v[0] * np.sin(h0) + v[2] * np.cos(h0)]
                an = np.radians(o.turn) * s * (q[:, 0] * s > 0) * (w * o.fore[b]).sum(1) / w.sum(1); v = q - e; q = np.stack([e[0] + v[:, 0] * np.cos(an) - v[:, 1] * np.sin(an), e[1] + v[:, 0] * np.sin(an) + v[:, 1] * np.cos(an), q[:, 2]], 1)
        return q
    def stand(o, p, b, w):
        "the game's own standing pose, and the race's leg length as its skeleton will have it"
        M = o.pose[b]; h = np.c_[p, np.ones(len(p))]; q = np.einsum("nkij,nj,nk->ni", M, h, w / w.sum(1, keepdims=True))[:, :3]; q = o.arms(q, b, w); lg = (w * o.leg[b]).sum(1); side = np.sign(p[:, 0]); an = np.radians(o.close) * lg * side; r = q - [0, 0, o.hip]; q = np.stack([side * o.hipx + (q[:, 0] - side * o.hipx) * np.cos(an) + r[:, 2] * np.sin(an), q[:, 1], o.hip + r[:, 2] * np.cos(an) - (q[:, 0] - side * o.hipx) * np.sin(an)], 1); a = (w * o.arm[b]).sum(1); z = q[:, 2]; foot, top = .10, o.hip * .97; less = (1 - o.k) * (top - foot); leg = np.where(z < foot, z, np.where(z < top, foot + (z - foot) * o.k, z - less)); q[:, 2] = a * (z - less) + (1 - a) * leg; return q
    def let_down(o, b, w, clear=.010):
        "the arms let down to the sides as far as the race's `hang` (degrees), but never nearer to trunk and legs than cloth needs"
        o.hang = people.RACES[o.race].get("hang", {}).get(o.sex, 0)
        if not o.hang: return
        P = o.F.parts(); arm, rest = np.nonzero(P["fore"][:S] + P["hand"][:S] > .9)[0], np.nonzero(P["trunk"][:S] + P["thigh"][:S] > .97)[0]
        o.fore = np.array([x.startswith(("lowerarm", "hand", "index", "middle", "ring", "pinky", "thumb")) for x in o.bones]); o.turn = 0
        while o.hang > -14:
            q = o.stand(o.p[:S], b, w); n = normals(q, o.tri); d, j = cKDTree(q[rest]).query(q[arm]); near = d < .09; out = ((q[arm] - q[rest][j]) * n[rest][j]).sum(1)
            o.room = float(out[near].min()) if near.any() else .09
            if o.room >= clear: return
            if o.turn < 14: o.turn += 2
            else: o.hang -= 1
    def body(o):
        b, w = o.skinw[0][o.at], o.skinw[1][o.at]; o.sw = b, w; o.let_down(b, w); q = o.p.copy(); q[:S] = o.stand(o.p[:S], b, w); head = o.p[:, 2] > o.p[o.F.h.joint_verts["neck_01"]].mean(0)[2]; d = (1 - o.k) * (o.hip * .97 - .10); rest = np.arange(len(q)) >= S; q[rest] = o.p[rest] - [0, 0, d]; o.q = q; o.n = normals(q[:S], o.tri); return q
    def wear(o, name):
        "a garment of the game's on this body: its own build shapes, the race's shape from the skin under it, then clear of the skin by rule"
        z = o.z; c0 = z[f"g/{name}/base"].astype(float); t = patched(c0, z[f"g/{name}/tris"]); c = c0.copy(); rest = o.p[:S] - o.b0[:S]
        for k, v in o.w.items(): c += z[f"g/{name}/key/{k.replace(chr(95), str())}"] * v; rest = rest - o.F.builds(o.sex, {k: v})[:S]
        c += near(o.b0[:S], rest, c0, 10); b, w = z[f"g/{name}/bones"], z[f"g/{name}/weights"].astype(float)
        for k in ("Bend_ArmDown_l", "Bend_ArmDown_r"):
            if f"g/{name}/key/{k}" in z.files: c += z[f"g/{name}/key/{k}"]
        c = o.stand(c, b, w); _, same = np.unique(c0.round(5), axis=0, return_inverse=True); same = same.ravel(); A = rings(same[t], same.max() + 1); cnt = np.bincount(same)
        wel = lambda v: np.stack([np.bincount(same, v[:, j]) for j in range(3)], 1) / cnt[:, None]
        u = wel(c); tr = cKDTree(o.q[:S]); arm = o.sw[1] * o.arm[o.sw[0]]; arm = arm.sum(1); ca = np.bincount(same, (w * o.arm[b]).sum(1) / w.sum(1)) / cnt
        # the arm's skin never holds the chest's cloth off, nor the chest's the sleeve: each looks at its own part
        def clear(u, gap):
            mv = np.zeros_like(u)
            for part, cloth in ((np.nonzero(arm < .6)[0], ca < .55), (np.nonzero(arm > .4)[0], ca >= .45)):
                T = cKDTree(o.q[part]); d, i = T.query(u[cloth], k=4); i = part[i]; n = unit(o.n[i].mean(1)); g = ((u[cloth] - o.q[i].mean(1)) * n).sum(1); lack = np.maximum(gap - g, 0) * (d[:, 0] < .09); mv[cloth] = np.where(np.linalg.norm(mv[cloth], axis=1)[:, None] > lack[:, None], mv[cloth], lack[:, None] * n)
            return mv
        for s in range(8): mv = clear(u, .006); mv = mv if s > 5 else .5 * mv + .5 * np.maximum(1, 1) * (A @ mv); u = u + mv; u = u if s > 5 else .75 * u + .25 * (A @ u)
        # and every bit of skin the garment goes round lies under it: points the coarse cloth would cut through push their triangle out
        tt = same[t]; W = np.random.default_rng(2).dirichlet((1, 1, 1), 8); S_ = rings(o.tri, S)
        for s in range(7):
            pts = np.einsum("kj,njd->nkd", W, u[tt]).reshape(-1, 3); T = cKDTree(pts); own = np.repeat(ca[tt].mean(1), 8); d, i = T.query(o.q[:S]); ok = (d < .05) & (abs(own[i] - arm) < .5); g = ((pts[i] - o.q[:S]) * o.n).sum(1)
            if s == 0:
                cv = (ok & (g > 0)).astype(float)
                for _ in range(7): cv = np.maximum(cv, (S_ @ cv > .05))
                for _ in range(8): cv = np.minimum(cv, (S_ @ cv > .95))
                o.round = cv > .5
            lack = np.where(ok & o.round, np.clip(.0045 - g, 0, .03), 0); m = np.nonzero(lack > 0)[0]; push = np.zeros_like(u); best = np.zeros(len(u))
            for c_ in range(3):
                v = tt[i[m] // 8, c_]; o_ = np.argsort(lack[m]); push[v[o_]] = (lack[m, None] * o.n[m])[o_]
            u = u + push
            if s < 4: u = .85 * u + .15 * (A @ u)
        o.cov = getattr(o, "cov", np.zeros(S, bool)) | o.round
        c = stiff(c0, t, u[same]); return c, t, o.weave(c0, t, (w * o.arm[b]).sum(1) / w.sum(1), name), same
    def weave(o, c0, t, arm, name):
        "texture places in metres on the plain garment: round the trunk, along each leg and each sleeve"
        out = np.zeros((len(t), 3, 2)); q = c0[t]; mid = q.mean(1); A = arm[t].mean(1); J = {b: o.b0[o.F.h.joint_verts[b]].mean(0) for b in ("upperarm_l", "hand_l", "thigh_l", "foot_l")}; legs = name.startswith(("Pants", "Trousers", "Jeans"))
        for s in (1, -1):
            for part, m in (("arm", (A > .5) & (mid[:, 0] * s > 0)), ("leg", (A <= .5) & legs & (mid[:, 0] * s > 0))):
                if not m.any(): continue
                a, b = (J[x] * [s, 1, 1] for x in (("upperarm_l", "hand_l") if part == "arm" else ("thigh_l", "foot_l"))); d = unit(b - a); x = unit(np.cross(d, [0, 1, 0])); y = np.cross(x, d); r = q[m] - a; an = np.arctan2(r @ y, r @ x); an = an[:, :1] + (an - an[:, :1] + np.pi) % (2 * np.pi) - np.pi; out[m] = np.stack([an * (.055 if part == "arm" else .085), r @ d], -1)
        m = (A <= .5) & ~(legs & (mid[:, 0] != 0)); an = np.arctan2(q[m][..., 0], -q[m][..., 1] - .02); an = an[:, :1] + (an - an[:, :1] + np.pi) % (2 * np.pi) - np.pi; out[m] = np.stack([an * .15, q[m][..., 2]], -1); return out.reshape(-1, 2)
    def boots(o, high=.26):
        "a boot by rule: the hull of the foot and the shin, slice by slice, a welt and a sole, a turned-down top and a strap"
        from skimage.measure import marching_cubes
        from scipy.ndimage import gaussian_filter
        out = []; top = .10 + (high - .10) * o.k
        for s in (1, -1):
            W = np.random.default_rng(4).dirichlet((1, 1, 1), 24); tt = o.tri[(o.q[o.tri][:, :, 2].max(1) < top + .05) & (o.q[o.tri][:, 0, 0] * s > 0)]; f = np.einsum("kj,njd->nkd", W, o.q[tt]).reshape(-1, 3); f = f[f[:, 2] < top + .03]; was = (o.q[:S, 0] * s > 0) & (o.q[:S, 2] < top + .03) & ((o.sw[1] * o.arm[o.sw[0]]).sum(1) < .2); lo, h = f.min(0) - .05, .0035; N = np.ceil((f.max(0) + .05 - lo) / h).astype(int); V = np.zeros(N, "u1")
            for ax, other, pts in ((1, (0, 2), f[f[:, 2] < .115]), (2, (0, 1), f)):
                for j in range(N[ax]):
                    v = lo[ax] + j * h; m = abs(pts[:, ax] - v) < .009
                    if m.sum() < 3: continue
                    g = ((pts[m][:, other] - lo[list(other)]) / h); hull = cv2.convexHull(g.astype("f4")); im = np.zeros((N[other[1]], N[other[0]]), "u1"); cv2.fillConvexPoly(im, np.round(hull).astype("i4"), 1); im = cv2.dilate(im, np.ones((5, 5), "u1"))
                    if ax == 1: V[:, j, :] |= im.T
                    else: V[:, :, j] |= im.T
            zc = lo[2] + np.arange(N[2]) * h; D = gaussian_filter(V.astype(float), 2.4); low = zc < .020
            flat = D[:, :, np.argmin(abs(zc - .030))]; sole = gaussian_filter((flat > .36).astype(float), 1.2)
            for j in np.nonzero(low)[0]: D[:, :, j] = sole * (zc[j] > -.012)
            wide = gaussian_filter(D, (2.0, 2.0, 0)); cuff = np.clip(1 - abs(zc - (top - .026)) / .022, 0, 1) ** .3; strap = np.clip(1 - abs(zc - (top - .10)) / .011, 0, 1) ** .3; D = D + wide * .42 * np.maximum(cuff, strap * .5)[None, None]; D[:, :, zc > top] = 0
            p, t, _, _ = marching_cubes(D, .5); p = p * h + lo; u = p[:, [1, 2]] / TILE["Leather"]; hide = ((p[:, 2] < .018)[:, None] * np.array([-.62, -.62, -.62]) + 1) * np.array([.085, .046, .026]) * (1 - .25 * np.clip(1 - abs(p[:, 2] - (top - .10)) / .012, 0, 1))[:, None]
            ang = np.arctan2(p[:, 1] - f[:, 1].mean(), p[:, 0] - f[:, 0].mean()); u = np.where((p[:, 2] > .10)[:, None], np.c_[ang * .06, p[:, 2]] / TILE["Leather"], p[:, :2] / TILE["Leather"]); out.append((p, t[:, ::-1], u[t[:, ::-1]].reshape(-1, 2), hide))
        k = len(out[0][0]); return np.r_[out[0][0], out[1][0]], np.r_[out[0][1], out[1][1] + k], np.r_[out[0][2], out[1][2]], np.r_[out[0][3], out[1][3]], top
    def belt(o, pts, height, wide=.045, thick=.006):
        zz = np.linspace(-1, 1, 7); rim = []
        m = pts[abs(pts[:, 2] - height) < wide * .7]; hull = cv2.convexHull((m[:, :2] * 1000).astype("f4"))[:, 0] / 1000; c = hull.mean(0); hull = np.r_[hull, hull[:1]]; l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(hull, axis=0), axis=1))]; n = 160; a = np.linspace(0, l[-1], n, endpoint=False); ring = np.stack([np.interp(a, l, hull[:, j]) for j in (0, 1)], 1)
        for _ in range(6): ring = .5 * ring + .25 * (np.roll(ring, 1, 0) + np.roll(ring, -1, 0))
        t = unit(np.roll(ring, -1, 0) - np.roll(ring, 1, 0)); no = np.c_[t[:, 1], -t[:, 0]]; no *= np.sign(((ring - c) * no).sum(1, keepdims=True)); pro = [(.001, -1), (thick, -.97), (thick * 1.15, -.85), (thick, -.75), (thick, .75), (thick * 1.15, .85), (thick, .97), (.001, 1)]; K = len(pro); P = np.concatenate([np.c_[ring + no * (u + .002), np.full(n, height + v * wide / 2)] for u, v in pro]); f = [(j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i) for j in range(K - 1) for i in range(n)]; uv = [(v) for j in range(K - 1) for i in range(n) for v in ((i / n * l[-1] / .5, j * .012), ((i + 1) / n * l[-1] / .5, j * .012), ((i + 1) / n * l[-1] / .5, (j + 1) * .012), (i / n * l[-1] / .5, (j + 1) * .012))]
        fr = ring[np.argmin(ring[:, 1] + 3 * abs(ring[:, 0]))]; return P, f, np.array(uv), np.array([fr[0], fr[1] - thick - .002, height])


def buckle(c, w, h, r=.0032):
    "a cast frame with a tongue, lying on a belt"
    def tube(path, closed):
        path = np.array(path); n = len(path); d = unit(np.roll(path, -1, 0) - np.roll(path, 1, 0)) if closed else unit(np.gradient(path, axis=0)); x = np.tile([0, -1., 0], (n, 1)); y = unit(np.cross(d, x)); a = np.linspace(0, 2 * np.pi, 12, endpoint=False); P = (path[:, None] + r * (np.cos(a)[None, :, None] * x[:, None] + 1.35 * np.sin(a)[None, :, None] * y[:, None])).reshape(-1, 3); return P, [(i * 12 + j, i * 12 + (j + 1) % 12, ((i + 1) % n) * 12 + (j + 1) % 12, ((i + 1) % n) * 12 + j) for i in range(n if closed else n - 1) for j in range(12)]
    a = np.linspace(0, 2 * np.pi, 48, endpoint=False); e = 4.5; s = lambda v: np.sign(v) * abs(v) ** (2 / e); P, f = tube([c + [w * s(np.cos(k)), -.003, h * s(np.sin(k))] for k in a], True); Q, g = tube([c + [v, -.0062 + .002 * abs(v / w), 0] for v in np.linspace(-w, w * 1.05, 14)], False); return np.r_[P, Q], f + [tuple(i + len(P) for i in q) for q in g]


def make(data, work, race, sex, i, eye=True):
    F = folk.Folk(data); tag = f"{race}_{sex}{i}"; home = os.path.join(work, tag); os.makedirs(home, exist_ok=True); D = Dressed(F, race, sex, i, work); L = D.look; q = D.body(); h = F.h; out = {}; cloth = []; rng = np.random.default_rng(D.who["seed"])
    for n in ("eye", "micro.png"):
        if not os.path.exists(os.path.join(home, n)): os.symlink(os.path.join(work, n), os.path.join(home, n))
    # clothes
    boot = D.boots(.40 if race == "elf" else .38); under, hides = [], []; cover = np.zeros(S, bool); arm = (D.sw[1] * D.arm[D.sw[0]]).sum(1); outer = []
    def put(name, p, f, uv, stuff, dye, **k):
        mean = float((lambda a: np.where(a <= .04045, a / 12.92, ((a + .055) / 1.055) ** 2.4))(cv2.imread(f"{SHEETS}/T_KD_{stuff}_BaseColor.jpg")[::8, ::8].astype(float) / 255).mean()); cloth.append(dict(name=name, stuff=stuff, mean=mean, **k)); out.update({name + "_p": p, name + "_f": np.array(f), name + "_uv": uv, name + "_dye": np.broadcast_to(dye, p.shape) if np.ndim(dye) == 1 else dye})
    for g, stuff, dye in L["wear"][::-1]:
        p, t, uv, same = D.wear(g); uv = uv / TILE[stuff]
        if g.startswith(("Pants", "Viking" + "Pants", "Trousers", "Jeans")):        # tucked into the boots
            d, j = cKDTree(q[:S]).query(p); a = np.clip((boot[4] + .035 - p[:, 2]) / .03, 0, 1)[:, None]; a[(p[:, 2] > boot[4] + .035)] = 0; p = p * (1 - a) + (q[j] + D.n[j] * .002) * a; keep = (p[t][:, :, 2] > boot[4] - .045).any(1); uv = uv.reshape(-1, 3, 2)[keep].reshape(-1, 2); t = t[keep]
        if outer:        # the next layer lies over the one under it
            o_p = np.concatenate([a for a, _ in outer]); o_n = np.concatenate([b for _, b in outer]); T = cKDTree(o_p)
            for _ in range(4): d, j = T.query(p, k=4); n = unit(o_n[j].mean(1)); gap = ((p - o_p[j].mean(1)) * n).sum(1); p = p + n * (np.maximum(.005 - gap, 0) * (d[:, 0] < .05))[:, None]
        put(g, p, t, uv, stuff, np.array(dye), sub=2, folds=11 if stuff in ("Silk", "Linen", "Cotton") else 8, crease={"Knit": .006, "Wool": .011}.get(stuff, .014), sheen=.35 if stuff in ("Wool", "Knit") else .12, thick=.0022, bump=1.0)
        _, one_ = np.unique(D.z[f"g/{g}/base"].round(5), axis=0, return_inverse=True); tt = one_.ravel()[t]; ed = np.sort(np.r_[tt[:, [0, 1]], tt[:, [1, 2]], tt[:, [2, 0]]], 1); ue, c_ = np.unique(ed, axis=0, return_counts=True); pos = np.zeros((one_.max() + 1, 3)); pos[one_.ravel()] = p; ue = ue[c_ == 1]; hides.append(np.r_[pos[ue[:, 0]], pos[ue[:, 1]]])
        w = np.random.default_rng(1).dirichlet((1, 1, 1), (len(t), 6)); pts = np.einsum("nkj,njd->nkd", w, p[t]).reshape(-1, 3); pn = np.repeat(unit(np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])), 6, 0); d, j = cKDTree(q[:S]).query(pts); flip = np.sign(((pts - q[j]) * pn).sum(1).mean()); pn = pn * (flip if flip else 1); outer.append((pts, pn)); d, j = cKDTree(pts).query(q[:S]); c = (d < .045) & (((pts[j] - q[:S]) * D.n).sum(1) > -.002) & ((pn[j] * D.n).sum(1) > .2); cover |= c | D.round
    put("boots", *boot[:3], "Leather", boot[3], sub=0, folds=14, crease=.006, sheen=0, bump=1.2); cover |= (q[:S, 2] < boot[4] - .02) & (arm < .2)
    allp = np.concatenate([a for a, _ in outer]); alln = np.concatenate([b for _, b in outer])
    if L["wear"][0][0] in ("VikingTunic", "CardiganLong", "SweaterFisherman", "ShirtUntucked", "ShirtStriped", "Blouse", "Tank", "TeeTucked", "TeeCrude") and L["wear"][0][0] != "CardiganLong":
        shift = (1 - D.k) * (D.hip * .97 - .10); waist = D.hip + (.085 if sex == "m" else .12) - shift; body = np.r_[allp[abs(allp[:, 0]) < .30], q[:S][arm < .3]]; near_ = np.r_[cKDTree(q[:S][arm < .5]).query(allp[abs(allp[:, 0]) < .30])[0] < .05, np.ones((arm < .3).sum(), bool)]; d_arm = np.r_[cKDTree(q[:S][arm > .7]).query(allp[abs(allp[:, 0]) < .30])[0] > .035, np.ones((arm < .3).sum(), bool)]
        P, f, uv, at = D.belt(body[near_ & d_arm], waist, wide=.060 if race == "dwarf" else .038); put("belt", P, f, uv, "Leather", np.array([.050, .028, .017]) if race == "dwarf" else np.array([.10, .055, .028]), sub=1, crease=.002, folds=20, sheen=0, bump=1.3); P, f = buckle(at, .034 if race == "dwarf" else .020, .036 if race == "dwarf" else .023, .0042 if race == "dwarf" else .0028); put("buckle", P, f, np.zeros((len(f) * 4, 2)) + np.array([(P[i][0] / .25, P[i][2] / .25) for q_ in f for i in q_]), "Bronze" if race == "dwarf" else "Silver", np.array([.62, .36, .15]) if race == "dwarf" else np.array([.75, .73, .69]), sub=1, metal=1, crease=.0006, folds=90, sheen=0)
    # skin under cloth is not drawn (the game cuts it away too), well inside every hem
    A = rings(D.tri, S); inner = cover.astype(float)
    for _ in range(3): inner = np.where(A @ inner > .999, inner, 0)
    hem = np.concatenate(hides); hid = (inner > .5) & (cKDTree(hem).query(q[:S])[0] > .085); f = [a for a in h.faces if max(a) < S]; fu = [h.uv[b] for a, b in zip(h.faces, h.uv_faces) if max(a) < S]; show = [not hid[a].all() for a in f]; bf = np.array([a for a, s in zip(f, show) if s]); bu = np.array([b for b, s in zip(fu, show) if s]).reshape(-1, 2)
    p = q; nearE = np.minimum(*(np.linalg.norm(p[bf.ravel()] - ME.ball(p, s)[0], axis=1) for s in (1, -1))); hole = np.hypot((bu[:, 0] - .8715) / .0040, (np.abs(1 - bu[:, 1] - .5166) - .0165) / .0050); thick = np.interp(nearE, [.019, .030], [.12, 1.]) * np.interp(hole, [1., 2.6], [.15, 1.]); ear = F.earskin(); far = np.clip(cKDTree(p[:S][ear[:S] > .9]).query(p[:S])[0] / .032, 0, 1); ear = 1 - far * far * (3 - 2 * far); thick = thick * (1 - .6 * ear[bf.ravel()]);        # a slow change: a quick one shows as a seam before the ear
    out.update(body_p=p[:S], body_f=bf, body_uv=bu, body_thick=thick, body_hole=np.interp(hole, [.7, 1.5], [.35, 1.]))
    # eyes: the shell drawn from its own table (eye_turn.py), laid on this face's own ball
    mid = {s: ME.ball(p, s)[0] for s in (1, -1)}; rad = ME.ball(p, 1)[1]; out["mid"] = (mid[1] + mid[-1]) / 2; R_ = np.r_[0, np.linspace(.0015, .0562, 26)]; an = np.linspace(0, 2 * np.pi, 48, endpoint=False)
    for s in (1, -1):
        uv = np.array([[*ET.SHELL]] + [[ET.SHELL[0] + r * np.cos(a), ET.SHELL[1] + r * np.sin(a)] for r in R_[1:] for a in an]); n = ET.shell_frame(uv, s)[0]; P = mid[s] + n * [1, -1, 1] * rad; fs = [(0, 1 + j, 1 + (j + 1) % 48) for j in range(48)]; fs = [(a, b, c, c) for a, b, c in fs] + [(1 + (k - 1) * 48 + j, 1 + k * 48 + j, 1 + k * 48 + (j + 1) % 48, 1 + (k - 1) * 48 + (j + 1) % 48) for k in range(1, 26) for j in range(48)]; fs = [tuple(dict.fromkeys(a)) for a in fs]; tri_ = [(a[0], a[i_], a[i_ + 1]) for a in fs for i_ in range(1, len(a) - 1)]; nn = np.cross(P[tri_[60][1]] - P[tri_[60][0]], P[tri_[60][2]] - P[tri_[60][0]]); tri_ = tri_ if (nn * (P[tri_[60][0]] - mid[s])).sum() > 0 else [a[::-1] for a in tri_]
        out.update({f"eye{s}_p": P, f"eye{s}_f": np.array(tri_), f"eye{s}_uv": EB.disc(uv)[np.array(tri_).ravel()]})
    # pieces, lashes, brows
    for key, folder, name in (("pieces", "eye_pieces", "eyelash_pieces"), ("lash", "eye_lashes", "eyelash_life"), ("brow", "people_brows/" + {"f": "eyebrow001", "m": "eyebrow002"}[sex], {"f": "eyebrow001", "m": "eyebrow002"}[sex])):
        a, fc, uv = FP.worn(os.path.join(REPO, "assets", *folder.split("/")), name, p, D.b0 if sex == "f" else F.base["f"]); out.update({key + "_p": a, key + "_f": np.array(fc), key + "_uv": uv})
    out["pieces_look"] = EP.look(out["pieces_uv"]); bs = L["brow"]; subprocess.run([os.path.join(work, "brows"), work, f"{home}/brow_{sex}.raw", sex, bs[0], *map(str, bs[1:]), str(D.who["seed"])], check=True); b = np.fromfile(f"{home}/brow_{sex}.raw", "u1").reshape(1024, 1024, 2); cv2.imwrite(f"{home}/brow_{sex}.png", np.dstack([b[..., :1]] * 3 + [b[..., 1:]]))
    # beard
    strands = 0; stone = [1.] * 9
    sc = SP.rgba(SP.RULES + "scalp.png")[..., 2]; U = h.uv; uvq = np.array([h.uv[b] for a, b in zip(h.faces, h.uv_faces) if max(a) < S]); tuv = np.r_[uvq[:, [0, 1, 2]], uvq[:, [0, 2, 3]]]; qt = np.r_[D.quads[:, [0, 1, 2]], D.quads[:, [0, 2, 3]]]; ok = (qt[:, 0] != qt[:, 1]) & (qt[:, 1] != qt[:, 2]) & (qt[:, 0] != qt[:, 2]) & (tuv[..., 0].min(1) > .62); qt, tuv = qt[ok], tuv[ok]
    def sheet(im, i, w, area):
        uv = np.einsum("ik,ikj->ij", w, tuv[i]); v = 1 - uv[:, 1]; v = np.where(v < .5166, 1.0332 - v, v); x, y = (uv[:, 0] - area[0]) / area[2], (v - area[1]) / area[3]; ok = (x > 0) & (x < 1) & (y > 0) & (y < 1); H_, W_ = im.shape; return im[np.clip((y * H_).astype(int), 0, H_ - 1), np.clip((x * W_).astype(int), 0, W_ - 1)] * ok
    lipim = SP.rgba(SP.RULES + "makeup.png")[..., 3]; c3 = np.full((len(qt), 3), 1 / 3); lm = sheet(lipim, np.arange(len(qt)), c3, (.78, .5166, .15, .15)) > .5; cen = q[qt].mean(1); lm &= (cen[:, 2] < mid[1][2] - .035) & (abs(cen[:, 0]) < .04); mouth = cen[lm].mean(0); out["mouth"] = mouth
    if L["beard"]:
        import beard as BD
        bare = arm < .3; OUT = BD.Out(np.r_[q[:S][bare], allp], np.r_[D.n[bare], alln]); G, rg = BD.grow(L["beard"], q[:S], qt, D.n, lambda i, w: np.clip(sheet(sc, i, w, (.60, .5166, .40, .40)) * 1.6, 0, 1) * (np.einsum("ik,ikj->ij", w, q[qt[i]])[:, 2] > D.q[h.joint_verts["neck_01"]].mean(0)[2] - .01), mouth, OUT, D.who["seed"])
        for H, r in [(OUT.free(H), r) for H, r in G]: out.update({f"strand{strands}_p": H.reshape(-1, 3), f"strand{strands}_r": r.ravel(), f"strand{strands}_n": np.full(len(H), H.shape[1])}); strands += 1
        for j, (P, f) in enumerate(rg): put(f"ring{j}", P, f, np.array([(P[i][0] / .1, P[i][2] / .1) for q_ in f for i in q_]), "Bronze", np.array([.62, .36, .15]), sub=1, metal=1, crease=.0004, folds=200, sheen=0)
    if L.get("plaits"):
        import beard as BD
        bare = (arm < .3) & (F.earskin()[:S] < .05); OUT = BD.Out(np.r_[q[:S][bare], allp], np.r_[D.n[bare], alln]); eo = F.earskin()[:S] > .6; G, rg = BD.plaits(L["plaits"], q[:S], D.n, {s: q[:S][eo & (q[:S, 0] * s > 0)] for s in (1, -1)}, OUT, D.who["seed"])
        for H, r in [(OUT.free(H), r) for H, r in G]: out.update({f"strand{strands}_p": H.reshape(-1, 3), f"strand{strands}_r": r.ravel(), f"strand{strands}_n": np.full(len(H), H.shape[1])}); strands += 1; stone[strands - 1] = 1.5
        for j, (P, f) in enumerate(rg): put(f"tie{j}", P, f, np.array([(P[i][0] / .1, P[i][2] / .1) for q_ in f for i in q_]), "Bronze" if race == "dwarf" else "Silver", np.array([.62, .36, .15]) if race == "dwarf" else np.array([.75, .73, .69]), sub=1, metal=1, crease=.0004, folds=200, sheen=0)
    if L["style"] != "Afro":
        import beard as BD
        sh = SP.rgba(SP.RULES + "scalp.png")[..., 0]; bare = ~cover & (arm < .3); OUT = BD.Out(q[:S][bare], D.n[bare]); brow = mid[1][2] + .030
        el = q[:S][(F.earskin()[:S] > .6) & (q[:S, 0] > 0)]; el = el[el[:, 0] < np.quantile(el[:, 0], .35)]; ey, ez, et = np.quantile(el[:, 1], .05), np.quantile(el[:, 2], .35), el[:, 2].max()
        def temple(z):        # a grown head has hair before the ears: a tapering lock down to the ear's middle, and the temple above it
            up = np.clip((z[:, 2] - ez) / (et - ez), 0, 1.8); far = .010 + .024 * np.maximum(up - .35, 0) ** 1.3; d = ey - .001 - z[:, 1]; return np.clip(1 - d / far, 0, 1) ** .7 * (d > -.045) * (abs(z[:, 0]) > .045) * np.clip((z[:, 2] - ez) / .012, 0, 1) * (z[:, 2] < et + .045) * .9
        def edge(i, w): r = sheet(sh, i, w, (.60, .5166, .40, .40)); z = np.einsum("ik,ikj->ij", w, q[qt[i]]); side = np.clip((abs(z[:, 0]) - .050) / .012, 0, 1); a = np.clip(np.maximum(4 * r * (1 - r), r * side), 0, 1) * (z[:, 2] > brow - .012 * side) * (z[:, 1] < mid[1][1] + .115); return np.maximum(a, temple(z))
        H, r = BD.baby(q[:S], qt, D.n, edge, OUT, D.who["seed"], 9000); out.update({f"strand{strands}_p": H.reshape(-1, 3), f"strand{strands}_r": r.ravel(), f"strand{strands}_n": np.full(len(H), H.shape[1])}); strands += 1; stone[strands - 1] = 1.1
    if bs[0] == "Bushy" or race == "dwarf":
        import beard as BD
        bare = ~cover & (arm < .3); OUT = BD.Out(q[:S][bare], D.n[bare]); fb = out["brow_f"]; ub = np.asarray(out["brow_uv"]).reshape(len(fb), -1, 2); H, r = BD.brows(out["brow_p"], fb, np.concatenate([ub[:, [0, 1, 2]], ub[:, [0, 2, 3]]], 1).reshape(-1, 3, 2) if ub.shape[1] == 4 else ub, b[..., 1] / 255., OUT, D.who["seed"], **({} if bs[0] == "Bushy" else dict(long=.0065, count=700))); out.update({f"strand{strands}_p": H.reshape(-1, 3), f"strand{strands}_r": r.ravel(), f"strand{strands}_n": np.full(len(H), H.shape[1])}); strands += 1; stone[strands - 1] = .8
    # hair: the game's style grown on this head by the game's own scripts; where cloth lies over the skin the hair rests on the cloth
    st = L["style"]; grow = os.path.join(home, "hair_" + st); d, j = cKDTree(allp).query(q[:S]); off = np.where(cover & (arm < .9), np.clip(((allp[j] - q[:S]) * D.n).sum(1), 0, .05) + .004, 0); g = q[:S] + D.n * off[:, None]; hd, nk = (q[h.joint_verts[b]].mean(0) for b in ("head", "neck_01")); key = json.dumps([np.round(g[::50], 4).tolist(), st, json.load(open(os.path.join(HERE, "hair.json")))["styles"].get(st)])
    if not os.path.exists(os.path.join(grow, "key")) or open(os.path.join(grow, "key")).read() != key:
        os.makedirs(grow, exist_ok=True)
        with open(grow + "/body.obj", "w") as o_: o_.write("o body\n" + "".join("v %.6f %.6f %.6f\n" % tuple(v) for v in g) + "".join("f " + " ".join(str(i_ + 1) for i_ in dict.fromkeys(a.tolist())) + "\n" for a in h.faces if max(a) < S))
        own = json.load(open(os.path.join(REPO, "tools/makehuman/hair_styles.json"))); own["styles"].update(json.load(open(os.path.join(HERE, "hair.json")))["styles"]); json.dump(own, open(grow + "/styles.json", "w"))
        json.dump(dict(head=hd.tolist(), neck=nk.tolist()), open(grow + "/joints.json", "w"))
        for tool, to in (("grow_hair.py", ["grown", "--no-hats"]), ("loosen_hair.py", ["grown", "out"])):
            to = [a if a[0] == "-" else os.path.join(grow, a) for a in to]; r = subprocess.run(["blender", "-b", "-noaudio", "--python-exit-code", "1", "--python", os.path.join(REPO, "tools/makehuman", tool), "--", grow + "/body.obj", *to, "--styles", st, "--joints", grow + "/joints.json"] + (["--config", grow + "/styles.json"] if tool == "grow_hair.py" else []), capture_output=True, text=True)
            if r.returncode: sys.exit(r.stdout[-2500:] + r.stderr[-2500:])
        open(os.path.join(grow, "key"), "w").write(key)
    full = f"{grow}/out/{st}.abc" if os.path.exists(f"{grow}/out/{st}.abc") else f"{grow}/grown/{st}.abc"; out["head"] = hd
    # skin sheets: the shared human skin under this person's own tone
    skin = {**SP.LOOK[sex], "skin": L["skin"], "lip": L["lip"], "live": 1., "age": .25 + .9 * D.who.get("age", people.RACES[race]["age"][sex]), "flush": .75 if race == "dwarf" else .4, "hair": tuple(np.clip(np.array(L["hair"]) ** (1 / 2.2), 0, 1) * .8)}; skin["stubble"] = .75 if L["beard"] else 0; layers = L.get("layers"); key = json.dumps([skin, 4, layers, skin_layers.stamp() if layers else 0], default=float); parts = {**{k: v[0] for k, v in SP.PARTS.items()}, "whole": (0., 0., 1., 1.)}
    if not os.path.exists(home + "/skinkey") or open(home + "/skinkey").read() != key:
        SP.PARTS["whole"] = ((0., 0., 1., 1.), 3072, 3072)
        for part in SP.PARTS: SP.go(home, sex, skin, part=part)
        for part in ("skin", "whole"):        # the roots of the hair on the scalp, as the game paints them (scalp_sheet.py)
            (u0, v0, uw, vh), W_, H_ = SP.PARTS[part]; f_ = f"{home}/{part}_{sex}_colour.png"; im = cv2.imread(f_, -1).astype("f4") / 65535; H_, W_ = im.shape[:2]; U_, V_ = np.meshgrid(u0 + (np.arange(W_) + .5) / W_ * uw, v0 + (np.arange(H_) + .5) / H_ * vh); U_, V_ = U_.astype("f4"), np.where(V_ < .5166, 1.0332 - V_, V_).astype("f4"); sc_ = SP.rgba(SP.RULES + "scalp.png"); ok_ = (U_ > .602) & (V_ < .915) & (U_ < .998); a = np.clip(.60 * SP.crop(sc_[..., 0], (.60, .5166, .40, .40), U=U_, V=V_) + .5 * SP.crop(sc_[..., 1], (.60, .5166, .40, .40), U=U_, V=V_), 0, .88) * ok_; hc = np.clip(np.array(L["hair"]) * .55, 0, 1) ** (1 / 2.2); im = im + (hc[::-1] - im[..., :3]) * a[..., None]; cv2.imwrite(f_, (np.clip(im, 0, 1) * 65535).astype("u2"))
        if layers: skin_layers.draw(home, sex, layers)        # the race's own files over the shared skin, which stays as it is
        open(home + "/skinkey", "w").write(key)
    np.savez(home + "/scene.npz", **out); tone = [float(x) for x in L["hair"]]; fs = subprocess.run(["true"])
    job = dict(scene=home + "/scene.npz", sex=sex, work=home, wear=os.path.join(HERE, "dress.py"), cloth=cloth, sheets=SHEETS, strands=strands, strand_tone=stone, parts=parts, micro=1.0 + skin_layers.NUM["pores"] * (layers or {}).get("weathered", 0), shine=1.2 + skin_layers.NUM["shine"] * (layers or {}).get("weathered", 0), lash=FP.LASH[sex], hair=[min(x * 1.0 + .003, .40) for x in tone], tone=tone, beard_tone=[x * .92 for x in tone], skip=["none"], height=people.RACES[race]["height"][sex], style=full, under=f"{grow}/grown/{st}Under.abc", iris=L["iris"], seed=D.who["seed"]); json.dump(job, open(home + "/job.json", "w")); print(tag, D.who["name"], "made", flush=True)


def eyes(job, cam, pixel, tag=""):
    "the game's eye shader for this camera (in the person's own space)"
    d = dict(np.load(job["scene"])); e = eyes.e = getattr(eyes, "e", None) or PV.Eye(os.path.join(job["work"], "eye"))
    for s in (1, -1):
        way = cam - d[f"eye{s}_p"].mean(0); way = cam - (d["mid"] + [s * .031, 0, 0]); col, rough, open_, lean = e.bake(s, (way[0], -way[1], way[2]), (0, 0, 0, 0), pixel=pixel, Seed=(job["seed"] * .137) % 1, Pupil=.30, Colour=tuple(job["iris"])); q = (ET.look(FP.raw(PV), s, 0., 0.) - ET.CENTRE[s]) / ET.IRIS_R; r = np.hypot(q[..., 0], q[..., 1]); d.update({f"eye{s}_col": col, f"eye{s}_rough": rough, f"eye{s}_dome": (.075 * np.clip(1 - (r / 1.12) ** 2, 0, 1) ** 1.5).astype("f4"), f"eye{s}_iris": lean[..., 2]})
    job["scene"] = job["scene"].replace("scene.npz", f"scene_{os.getpid()}{tag}.npz"); np.savez(job["scene"], **d); return d


def render(J, out, ex):
    path = f"/tmp/show_{os.getpid()}.json"; J["out"] = f"/tmp/show_{os.getpid()}.png"; json.dump(J, open(path, "w")); r = subprocess.run(["blender", "-b", "--python-exit-code", "1", "-P", os.path.join(REPO, "tools/makehuman/face_preview.py"), "--", path], capture_output=True, text=True)
    for g in J.get("group", [J]): os.remove(g["scene"])
    if "RENDERED" not in r.stdout: sys.exit(r.stdout[-3000:] + r.stderr[-3000:])
    im = cv2.imread(J["out"], -1)[..., 2::-1].astype(float) / 65535; k = J.get("fine", 1); im = im if k == 1 else cv2.resize(im, None, fx=1 / k, fy=1 / k, interpolation=cv2.INTER_AREA); finish(im, out, ex)


def finish(im, out, ex):
    "the game's own picture curve"
    sys.path.insert(0, "/mnt/project-files/eae9vc/curve/tools/look"); import make_curves as mc
    im = im * 2 * ex; T = mc.table("natural"); im = np.concatenate([mc.through_game(T, im[i:i + 200]) for i in range(0, len(im), 200)]); cv2.imwrite(out, np.clip(im[..., ::-1] * 255, 0, 255))


if __name__ == "__main__":
    data, work, what = sys.argv[1:4]; who = [a.split(":") for a in sys.argv[4:] if ":" in a]; g = lambda k, v: next((type(v)(a[len(k) + 1:]) for a in sys.argv if a.startswith(k + "=")), v); J = [json.load(open(f"{work}/{r}_{c}/job.json")) for r, c in who] if what != "make" else 0
    if what == "make": [make(data, work, r, c[0], int(c[1])) for r, c in who]
    elif what == "face":
        j = J[0]; z = np.load(j["scene"]); yaw, pit = np.radians(g("yaw", 20.)), np.radians(g("pitch", 2.)); at = z["mid"] + [0, .01, g("dz", -.03)]; to = np.array([np.sin(yaw) * np.cos(pit), -np.cos(yaw) * np.cos(pit), np.sin(pit)]); cam = at + to * 1.25; eyes(j, cam, .012); j["height"] = 1.0
        j.update(cam=cam.tolist(), look=at.tolist(), centre=z["mid"].tolist(), px=g("px", 1000) * g("fine", 2), py=g("py", 1200) * g("fine", 2), wide=g("wide", .34) * max(1, g("px", 1000) / g("py", 1200)), samples=g("s", 48), light="window", key=-42.0, fine=g("fine", 2), denoise=bool(g("clean", 1))); render(j, sys.argv[4], g("ex", 1.15))
    else:        # every figure drawn by itself and laid side by side: little memory, and only who changed is drawn again
        from concurrent.futures import ThreadPoolExecutor
        gap, n, px, py = g("gap", .84), len(J), g("px", 1800), g("py", 1000); wide = g("wide", n * gap + .30); cam = np.array([0, -g("far", 9.), 1.45]); base = dict(cam=cam.tolist(), look=[0, 0, g("mid", .97)], centre=[0, 0, 1.4], px=px, py=py, wide=wide, samples=g("s", 40), light="none", skip=[], key=0, stage=os.path.join(HERE, "dress.py"), sheets=SHEETS, ground=dict(stuff="ConcreteSmooth", tile=.4, suns=[((-.55, -.75, .75), 2.6, .10, (1, .95, .88)), ((.8, -.4, .5), .5, .9, (.8, .9, 1)), ((.3, .9, .6), .9, .3, (.9, .95, 1))])); jobs = [(dict(base, group=[]), "ground")]
        for k, j in enumerate(J):
            x = (k - (n - 1) / 2) * gap; j.update(at=[x, 0, 0], yaw=[-9, 8, -6, 10][k % 4], sub=2); j["wide_mm"] = 0; eyes(j, (cam - j["at"]) / j["height"], .1, f"g{k}"); jobs.append((dict(base, group=[j], border=[max(0, .5 + (x - .75) / wide), min(1, .5 + (x + 2.6) / wide)]), f"{who[k][0]}_{who[k][1]}"))
        def one(a):
            K, tag = a; K["out"] = f"{work}/layer_{tag}.png"; path = f"{work}/layer_{tag}.json"; json.dump(K, open(path, "w")); r = subprocess.run(["blender", "-b", "-t", "2", "--python-exit-code", "1", "-P", os.path.join(REPO, "tools/makehuman/face_preview.py"), "--", path], capture_output=True, text=True)
            if "RENDERED" not in r.stdout: print(tag, r.stdout[-1500:], r.stderr[-1500:], "killed" if r.returncode < 0 else ""); return None
            return cv2.imread(K["out"], -1).astype(float) / 65535
        with ThreadPoolExecutor(2) as pool: L = list(pool.map(one, jobs))
        im = L[0][..., 2::-1]; y = np.arange(py) / py; sky = im[:py // 20].mean((0, 1)) if g("mid", .97) > .5 else im[0].mean(0); grey = im[int(py * .97):].mean((0, 1)); a = np.clip((y - g("fade", .44)) / .42, 0, 1)[:, None, None]; a = a * a * (3 - 2 * a); im = (1 - a) * (sky * .30 + grey * .42) + a * im      # no hard horizon
        for l in L[1:]:
            if l is not None: im = im * (1 - l[..., 3:]) + l[..., 2::-1] * l[..., 3:]
        finish(im, sys.argv[4], g("ex", 1.3))
