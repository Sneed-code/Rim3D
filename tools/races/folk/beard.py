"""Beards, grown by rule on the person's own skin: where a beard grows is the skin rules' own sheet (scalp.png, blue), how it falls is a style's few numbers.
Strands never go under skin or cloth: every point is pushed out of whatever stands nearest. Styles: STYLES; a person names one in people.LOOKS."""
import numpy as np
from scipy.spatial import cKDTree

STYLES = {     # long: metres at the chin; side: share of it on the cheeks; lip: the moustache's; wave: metres; lean: how much it draws together towards its end; braids: list of (x of the chin, length, radius)
    "Full": dict(count=34000, long=.30, side=.38, lip=.060, wave=.0045, lean=.16, volume=.030, curl=8),
    "Forked": dict(count=30000, long=.15, side=.45, lip=.055, wave=.0025, lean=.2, volume=.022, curl=5, braids=[(-.021, .21, .0105), (.021, .21, .0105)], rings=(.02, .55, .97)),
    "Round": dict(count=32000, long=.15, side=.55, lip=.032, wave=.0052, lean=.10, volume=.034, curl=11),
    "Plaited": dict(count=30000, long=.14, side=.50, lip=.110, wave=.003, lean=.3, volume=.026, curl=6, braids=[(0., .17, .0135)], rings=(.03, .96), lipbraid=True),
}
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


class Out:
    "what strands stay out of: points with normals (skin where it shows, cloth over it)"
    def __init__(o, p, n): o.p, o.n = p, unit(n); o.t = cKDTree(p)
    def push(o, q, low):
        s = q.shape[:-1]; a = q.reshape(-1, 3); d, k = o.t.query(a, k=4); w = 1 / np.maximum(d, 1e-5); w /= w.sum(1, keepdims=True); n = unit((o.n[k] * w[..., None]).sum(1)); c = (o.p[k] * w[..., None]).sum(1)
        g = ((a - c) * n).sum(1); low = np.broadcast_to(low, s).ravel(); near = d[:, 0] < .05; return (a + (np.maximum(low - g, 0) * near)[:, None] * n).reshape(q.shape)
    def free(o, H, rounds=5):
        "last of all: no point past the root stays under skin or cloth; the strand bends aside softly"
        H = H.copy()
        for _ in range(rounds):
            a = H.reshape(-1, 3); d, k = o.t.query(a, k=8); g = ((a[:, None] - o.p[k]) * o.n[k]).sum(2); g = np.where(d < np.maximum(d[:, :1] * 1.6, .012), g, 9).min(1); n = unit(o.n[k].mean(1)); m = (np.clip(.0006 - g, 0, .02) * (d[:, 0] < .035))[:, None] * n; m = m.reshape(H.shape); m[:, 0] = 0; w = m.copy()
            for _ in range(2): w[:, 1:-1] = np.where(np.linalg.norm(w[:, 1:-1], axis=-1, keepdims=True) > 1e-6, w[:, 1:-1], .5 * (w[:, :-2] + w[:, 2:]))
            H += w
        return H
    def front(o, x, z):
        "how far forward the surface comes at a height"
        m = (abs(o.p[:, 0] - x) < .035) & (abs(o.p[:, 2] - z) < .02); return o.p[m, 1].min() if m.any() else np.nan


def smooth(H, n=1):
    for _ in range(n): H[:, 1:-1] = .5 * H[:, 1:-1] + .25 * (H[:, :-2] + H[:, 2:])
    return H


def locks(H, rng, n, pull, wave, curl):
    "strands gather into locks, each lock with its own bend"
    c = rng.choice(len(H), n, replace=False); _, k = cKDTree(H[c, 0]).query(H[:, 0]); u = np.linspace(0, 1, H.shape[1])[None, :, None]; own = H[c][k]
    H = H + (own - H) * pull * u ** 1.1; ph = rng.uniform(0, 6.28, (n, 2))[k]; f = (curl * rng.uniform(.7, 1.3, n))[k]; a = np.minimum(u[..., 0] * 3, 1) * wave * rng.uniform(.5, 1.3, n)[k][:, None]
    H = H + np.stack([np.sin(u[..., 0] * f[:, None] + ph[:, :1]) * a, np.cos(u[..., 0] * f[:, None] * .8 + ph[:, 1:]) * a * .6, 0 * a], -1); return H


def braid(rng, n, path, r, steps):
    "n strands in a three-strand plait along a path of points; returns strands and the path's frame"
    l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))]; t = np.linspace(0, 1, steps); c = np.stack([np.interp(t * l[-1], l, path[:, i]) for i in range(3)], 1); D = unit(np.gradient(c, axis=0)); X = unit(np.cross(D, [0, 1, 0])); Y = np.cross(X, D)
    j = rng.integers(0, 3, n); a = 2 * np.pi * (t[None] * l[-1] / (r * 6.2)) + 2 * np.pi * j[:, None] / 3; taper = np.interp(t, [0, .1, .85, .9, 1], [1, 1, .72, .45, .95]); q = np.sqrt(rng.random(n)) * .56 * r; b = rng.uniform(0, 6.28, n)
    ox = np.sin(a) * r * .72 + (q * np.cos(b))[:, None]; oy = np.sin(2 * a) * r * .34 + (q * np.sin(b) * .8)[:, None]; ox, oy = ox * taper, oy * taper; end = np.clip((t - .9) / .1, 0, 1); ox += end * (rng.normal(0, .5, n) * r)[:, None]; oy += end * (rng.normal(0, .4, n) * r)[:, None]
    return c[None] + ox[..., None] * X[None] + oy[..., None] * Y[None] + rng.normal(0, r * .018, (n, steps, 3)).cumsum(1) * .25, c, D, taper


def ring(c, d, r, h=.007, thick=.0016):
    "a worn metal band round a plait: points, faces"
    x = unit(np.cross(d, [.3, 1, .1])); y = np.cross(d, x); pro = np.array([(0, -h / 2), (thick * .8, -h / 2), (thick, -h / 2 + .001), (thick * .75, -h / 2 + .0022), (thick * .75, h / 2 - .0022), (thick, h / 2 - .001), (thick * .8, h / 2), (0, h / 2)]); N = 40; a = np.linspace(0, 2 * np.pi, N, endpoint=False); P = np.array([c + d * v + (x * np.cos(k) + y * np.sin(k)) * (r + u) for k in a for u, v in pro]); m = len(pro)
    return P, [(i * m + j, i * m + (j + 1) % m, ((i + 1) % N) * m + (j + 1) % m, ((i + 1) % N) * m + j) for i in range(N) for j in range(m)]


def grow(style, skin_p, tri, tri_n, where, mouth, out, seed, k=1.0):
    """skin_p points, tri triangles, tri_n point normals, where(points' triangles, weights) -> 0..1 how much beard grows; mouth its middle.
    Returns groups of strands [(strands, radius)] and metal rings [(points, faces)]."""
    S = STYLES[style]; rng = np.random.default_rng(seed); q = skin_p[tri]; area = np.linalg.norm(np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]), axis=1); N = S["count"]
    i = rng.choice(len(tri), N * 16, p=area / area.sum()); u = rng.random((len(i), 2)); u = np.where(u.sum(1, keepdims=True) > 1, 1 - u, u); w = np.c_[1 - u.sum(1), u]; p = np.einsum("ik,ikj->ij", w, q[i]); n = unit(np.einsum("ik,ikj->ij", w, tri_n[tri[i]])); lips = (p[:, 2] > mouth[2] + .004) & (abs(p[:, 0]) < .032) & (p[:, 1] < mouth[1] + .030); keep = np.nonzero(rng.random(len(p)) < np.clip(where(i, w) * np.where(lips, 2.6, 1) * .5, 0, 1))[0][:N]; p, n = p[keep], n[keep]
    x, z = p[:, 0], p[:, 2] - mouth[2]; lip = (z > .002) & (abs(x) < .034) & (p[:, 1] < mouth[1] + .030); sgn = np.sign(x + 1e-9); chin = np.exp(-(x / .040) ** 2) * np.clip((.012 - z) / .03, .25, 1); L = S["long"] * k * (S["side"] + (1 - S["side"]) * chin); L = L * np.array([.78, .9, 1., 1.08])[((x * 90 + 9.3).astype(int) + (z * 70 + 9.1).astype(int)) % 4]; L = np.where(lip, S["lip"] * (.62 + .45 * np.clip(abs(x) / .018, 0, 1)), L) * rng.uniform(.62, 1.08, len(p)); M = 26; ds = (L / (M - 1))[:, None]
    flow = np.stack([-x * S["lean"] * 6, np.full(len(p), -.16), np.full(len(p), -1.)], 1); flow[lip] = np.stack([sgn * 1.0, np.full(len(p), -.05), np.full(len(p), -.62)], 1)[lip]; flow = unit(flow); d = unit(n * np.where(lip, .60, .55)[:, None] + flow * .9 + rng.normal(0, .12, n.shape)); H = [p]; layer = rng.random(len(p)) ** .8
    for s in range(M - 1): d = unit(d * .80 + flow * .20 + np.where(lip[:, None] & (s > 7), [0, .02, -.16], [0, 0, 0])); H.append(H[-1] + d * ds)
    H = np.stack(H, 1); uu = np.linspace(0, 1, M)[None]; H = locks(H, rng, 260, .74, S["wave"] * 1.5, S["curl"]); lift = np.where(lip, .006, S["volume"])[:, None] * layer[:, None] * np.sin(np.clip(uu * 1.6, 0, 1) * np.pi / 2) + .0004
    for _ in range(3): H = out.push(H, lift); H = smooth(H); H[:, 0] = p
    H += rng.normal(0, .00016, H.shape).cumsum(1); H = out.push(H, np.minimum(.0003 + uu * .004, .0015)); H[:, 0] = p; G = [(H, np.linspace(1, .45, M) * 6.5e-5 * rng.uniform(.8, 1.25, (len(H), 1)))]; rings = []
    for bx, length, r in S.get("braids", []):
        bx = bx * k; near = np.nonzero((abs(x - bx) < .022) & (z < -.012) & ~lip)[0]; near = near[:5200] if len(near) > 5200 else near; root = p[near]; z0 = root[:, 2].min() - .030; zs = np.linspace(z0, z0 - length, 30); fy = np.array([out.front(bx, v) for v in zs]); fy = np.where(np.isnan(fy), root[:, 1].min() + .02, fy); top = root[:, 1].min() - .004; y = np.minimum(np.linspace(top, top + .015, 30), fy - r - .004); y = np.minimum.accumulate(y[::-1])[::-1] if y[-1] < y[0] else y; y = np.convolve(np.pad(y, 4, "edge"), np.ones(9) / 9, "valid")
        B, c, D, taper = braid(rng, len(near), np.stack([bx * (1 + .25 * np.linspace(0, 1, 30)), y, zs], 1), r, 90); t = np.linspace(0, 1, 14)[None, :-1, None]; go = np.linalg.norm(B[:, 0] - root, axis=1)[:, None, None]; A = root[:, None] * (1 - t) ** 2 + 2 * t * (1 - t) * (root + n[near] * .010 + [0, -.006, -.012])[:, None] + B[:, :1] * t ** 2; A = out.push(A, .0005 + .004 * np.sin(t[..., 0] * np.pi)); A[:, 0] = root; Q = np.concatenate([A, B], 1); G.append((smooth(Q), np.full(Q.shape[:2], 6e-5)))
        rings += [ring(c[int(f * 89)], D[int(f * 89)], r * taper[int(f * 89)] * 1.10, h=.011 if f < .5 else .008) for f in S["rings"]]
    return G, rings


def plaits(kind, q, n, ear, out, seed, k=1.0):
    """Plaits of head hair worn in front. thick: two from behind the ears over the collarbones; temple: a thin one before each ear. ear: {side: points of that ear}."""
    rng = np.random.default_rng(seed + 5); G, rings = [], []
    for s in (1, -1):
        e = ear[s]; lobe = e[np.argmin(e[:, 2])]
        if kind == "temple":        # from the temple back over the ear, tied with its twin behind the head
            r, cnt = .0042, 1500; c = np.array([0, (q[:, 1][q[:, 2] > e[:, 2].mean()].min() + q[:, 1][q[:, 2] > e[:, 2].mean()].max()) / 2, 0]); top = np.median(e[:, 2]) + .030; back = q[:, 1][q[:, 2] > lobe[2]].max(); front = e[:, 1].min(); an = np.linspace(0, 1, 9); wide = abs(e[:, 0]).min() + .004
            P = np.array([[s * wide * np.cos(t * np.pi / 2) ** .6 + s * .007, front - .016 + (back + .012 - front + .016) * np.sin(t * np.pi / 2), top + .012 - .030 * t] for t in an] + [[s * .007, back + .016 + .004 * j, top - .030 - .028 * j] for j in range(1, 7)]); l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; P = np.stack([np.interp(np.linspace(0, l[-1], 60), l, P[:, j]) for j in range(3)], 1); way = np.linspace(0, 1, 60); high = np.interp(way, [0, .16, .40, .65, 1], [-.004, .006, .019, .024, .024]); lie = np.interp(way, [0, .55, .68], [1, 1, 0])[:, None]
            for w_ in range(14):        # it lies on the combed hair, as high off the scalp as the hair is thick there
                P[1:-1] = .5 * P[1:-1] + .25 * (P[:-2] + P[2:]); d_, k_ = out.t.query(P, k=6); n_ = unit(out.n[k_].mean(1)); g_ = ((P - out.p[k_].mean(1)) * n_).sum(1); P = P + (high - g_)[:, None] * n_ * np.where(g_ < high, 1, lie[:, 0])[:, None]
            B, cc, D, t = braid(rng, cnt, P, r, 170); G.append((B, np.full(B.shape[:2], 6.5e-5))); i = 153; rings.append(ring(cc[i], D[i], r * t[i] * 1.15, h=.007)); continue
        if kind == "thick": r, long, cnt = .0150, .36 * k, 7000; a = np.array([e[:, 0][np.argmax(e[:, 1])] - s * .012, e[:, 1].max() + .012, lobe[2] + .030]); pts = [a + [0, .004, .012], a, a + [s * .002, -.008, -.045], a + [s * .006, -.045, -.100]]; x = pts[-1][0] + s * .012
        top = pts[-1][2]; zs = np.linspace(top - .03, top - long, 16); fy = np.array([out.front(x, z) for z in zs]); fy = np.where(np.isnan(fy), pts[-1][1], fy) - r * 1.1; pts += [np.array([x, min(f, pts[-1][1] + .03), z]) for f, z in zip(fy, zs)]; P = np.array(pts); l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; P = np.stack([np.interp(np.linspace(0, l[-1], 60), l, P[:, j]) for j in range(3)], 1)
        for w_ in range(44):
            P[1:-1] = .5 * P[1:-1] + .25 * (P[:-2] + P[2:])
            if w_ < 36: P[6:] = out.push(P[6:], r * 1.05)
        B, c, D, t = braid(rng, cnt, P, r, 150); G.append((B, np.full(B.shape[:2], 6.5e-5)))
        for f in ((.90,) if kind == "temple" else (.55, .90)): i = int(f * 149); rings.append(ring(c[i], D[i], r * t[i] * 1.12, h=.009 if kind == "temple" else .012))
    return G, rings


def baby(q, tri, n, where, out, seed, count=2600):
    "the short fine hairs along the hairline and before the ears, combed back with the rest: where(triangles, weights) -> 0..1"
    rng = np.random.default_rng(seed + 9); a = q[tri]; area = np.linalg.norm(np.cross(a[:, 1] - a[:, 0], a[:, 2] - a[:, 0]), axis=1); i = rng.choice(len(tri), count * 60, p=area / area.sum()); w = rng.dirichlet((1, 1, 1), len(i)); p = np.einsum("ik,ikj->ij", w, a[i]); m = unit(np.einsum("ik,ikj->ij", w, n[tri[i]])); keep = np.nonzero(rng.random(len(p)) < where(i, w))[0][:count]; p, m = p[keep], m[keep]
    d = np.stack([p[:, 0] * 2.2, np.full(len(p), .75), np.full(len(p), .62)], 1) + rng.normal(0, .16, p.shape); d = unit(d - m * (d * m).sum(1, keepdims=True) + m * .22); u = np.linspace(0, 1, 12)[None, :, None]; L = rng.uniform(.012, .042, len(p))[:, None, None]; H = p[:, None] + (d[:, None] * u + np.array([0, .25, -.1]) * u ** 2) * L
    for _ in range(3): H = out.push(H, .0004 + .0035 * u[..., 0]); H = smooth(H); H[:, 0] = p
    return H, np.linspace(1, .3, 12) * 4.2e-5 * np.ones((len(H), 1))


def brows(card, f, uv, alpha, out, seed, long=.0095, count=1500):
    "bushy brows stand off the skin: hairs rooted where the game's brow card is thick, lying outwards and a little down"
    rng = np.random.default_rng(seed + 13); f = np.array([(a[0], a[i], a[i + 1]) for a in f for i in range(1, len(a) - 1)]); k = np.cumsum([0] + [len(a) for a in f]); a = card[f]; area = np.linalg.norm(np.cross(a[:, 1] - a[:, 0], a[:, 2] - a[:, 0]), axis=1); i = rng.choice(len(f), count * 12, p=area / area.sum()); w = rng.dirichlet((1, 1, 1), len(i)); p = np.einsum("ik,ikj->ij", w, a[i]); t = np.einsum("ik,ikj->ij", w, uv[i]); H_, W_ = alpha.shape; keep = np.nonzero(rng.random(len(p)) < alpha[np.clip(((1 - t[:, 1]) * H_).astype(int), 0, H_ - 1), np.clip((t[:, 0] * W_).astype(int), 0, W_ - 1)])[0][:count]; p = p[keep]
    s = np.sign(p[:, 0]); inner = np.clip(1 - (abs(p[:, 0]) - .012) / .016, 0, 1); _, j = out.t.query(p, k=4); n = unit(out.n[j].mean(1)); d = np.stack([s * (1 - .7 * inner), np.full(len(p), .05), .75 * inner + .16], 1) + rng.normal(0, .22, p.shape); d = unit(unit(d) + n * .55); u = np.linspace(0, 1, 10)[None, :, None]; L = (long * rng.uniform(.55, 1.15, len(p)) * np.interp(abs(p[:, 0]), [.030, .050], [1, .45]))[:, None, None]; H = p[:, None] + (d[:, None] * u + np.stack([s * .12, 0 * s, np.full(len(s), -.16)], 1)[:, None] * u ** 2) * L; H = out.push(H, .0003 + .002 * u[..., 0]); return H, np.linspace(1, .35, 10) * 5.5e-5 * np.ones((len(H), 1))
