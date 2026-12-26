"""Wings and tails on the people of an execution: how they give way, for whoever kills and whoever is killed (show.py --wear, and the check at the end).

The rules, as the game would have them (docs/design/executions.md):
  - Someone face down with wings: the wings fold (WingRest's packed shape) and slide apart to a V, each to its own side of the spine, before the foot or the knee
    comes down between them. Under a foot they flap a little; at the death they fall open.
  - Whoever has a tail and lies face down: it lies along the ground beside one leg, on the side away from the killer. Whoever kneels or stands over them with a tail: it
    hangs behind them and swings to the side the kneeling leg isn't on.
  - The killer's own wings are pulled in tight, as in a doorway.

wings.bin: the shapes of WingRest (RestPose.h) for feathers and for leather: at rest, folded, tight, packed lying, packed sitting. wF, wL: the two wing models. All in WEAR.

    python3 wear.py NAME killer,victim      the gaps between wings and tail and the other one, every frame (needs no Blender)"""
import hashlib, math, os, sys
import numpy as np
from play import *
import bodies

WEAR = os.environ.get("EXECUTION_WEAR", "/root/work/wear"); ORDER = ["wing_01", "wing_02", "wing_03"] + [f"quill_{i}" for i in range(8)] + [f"quilltip_{i}" for i in range(8)]
REST, FOLDED, TIGHT, LYING, SEATED = range(5); MIRROR = np.array([-1., 1, 1]); ROOT = np.array([.055, 0, 0])


def rot(q): x, y, z, w = q; return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def back_at(b, z):
    """Where the clothed back is at this height, at rest."""
    v = np.concatenate([p["v"] for p in b["parts"] if "/hair/" not in p.get("dir", "")]); v = v[(np.abs(np.abs(v[:, 0]) - .05) < .03) & (np.abs(v[:, 2] - z) < .04)]; return float(np.percentile(v[:, 1], 95))


class Wings:
    """Both wings of a body b, feathers or leather. at(D, X, ...) gives the model's points."""
    def __init__(s, b, kind="feather", lod=1):
        z = np.load(f"{WEAR}/{'wF' if kind == 'feather' else 'wL'}.npz"); s.z = z; s.kind = kind; s.p = z["p"].astype(float); names = [str(x) for x in z["g"]]; s.w = [np.stack([z["w"][:, names.index(n + d)] for n in ORDER], 1).astype(float) for d in ("_l", "_r")]
        s.shape = np.fromfile(WEAR + "/wings.bin", "f4").reshape(2, 5, 19, 9)[int(kind != "feather")].astype(float); s.rest = [rot(q) for q in s.shape[REST][:, 3:7]]; s.b, s.k = b, b["h"]; H = b["head"]
        s.root = np.array([H[I["spine_03"]][0], back_at(b, H[I["spine_03"]][2] + .02) - .012, H[I["spine_03"]][2] + .02])

    def wing(s, shape, splay=0., droop=0.):
        """The points of both, folded so, turned apart about the back's own way out (degrees), and tipped down the flank (degrees)."""
        out = np.zeros_like(s.p); a = s.shape[shape] if np.isscalar(shape) else shape
        for side in (0, 1):
            q = s.p * (MIRROR if side else 1) - ROOT; r = np.zeros_like(q)
            for k in range(19):
                w = s.w[side][:, k]; m = w > 0
                if not m.any(): continue
                u = (q[m] - s.shape[REST][k, :3]) @ s.rest[k]; drawn, thin = a[k, 7], a[k, 8]; u = u * [1 - thin, 1 - drawn, 1 - thin]; r[m] += w[m, None] * (u @ rot(a[k, 3:7]).T + a[k, :3])
            r = r @ (about((0, 0, 1), -droop) @ about((0, 1, 0), -splay)).T; r = (r + ROOT) * (MIRROR if side else 1); own = s.w[side].sum(1) > .01; out[own] = r[own]
        return out * s.k + s.root

    def at(s, D, X, q): j = I["spine_03"]; return (q - s.b["head"][j]) @ D[j].T + X[j]

    def now(s, who, name, t, hit, D, X):
        """The wings of one of the two at a moment of an execution."""
        wide, open_ = spread(name, t, hit) if who == "victim" else (4., 0.); kind = LYING if who == "victim" and CONTACT[name.split("_")[0]][0] < 50 else SEATED if who == "victim" else TIGHT
        q = s.at(D, X, s.wing(s.shaped(kind, FOLDED, open_), wide, .4 * wide if who == "victim" else 0.)); low = q[:, 2] < .012; q[low, 2] = .012 + .003 * np.sin(q[low, 0] * 90); return q      # it lies on the ground, never in it

    def shaped(s, a, b, u): return s.shape[a] * (1 - u) + s.shape[b] * u if u > 0 else s.shape[a]


CONTACT = dict(slash1=(1.0, 4.9), blunt1=(1.0, 4.9), axe1=(.15, 5.9), spear=(-.6, 9.), fists=(.8, 99.), slash2=(99., 99.), axe2=(99., 99.), blunt2=(99., 99.))     # from when to when something stands on the back


def spread(name, t, hit):
    """(degrees the folded wings slide apart, how far they fall open) of the one on the ground. A flutter while the foot is on them."""
    n = name.split("_")[0]; a, b = CONTACT[n]; wide = 82. if n == "fists" else 52. if n in ("slash1", "blunt1") else 36.; u = float(ease(a - .55, a + .05, t)); flap = 3.5 * math.sin(9. * t) * math.sin(2.3 * t + .6) * u * (t < hit); over = max(0., t - hit); limp_ = float(ease(0., .7, over)); return 6 + (wide - 6) * u + flap + (6. * limp_ if n != "fists" else 0) + (22 * limp_ if a > 50 else 0), .30 * limp_


class Tail:
    """A tail as a string of eight points with weight: it hangs from the back, lies on the ground, and is pushed out of every leg and body near it. Its first two pieces go with
    the hips. Worked out once, start to end, for one of the two."""
    N = 8

    def __init__(s, A, who, side=1.):
        z = np.load(WEAR + "/kin_panther_CreatorFemale.npz"); me = A.K if who == "killer" else A.V; b = me.b; H = b["head"]; s.k = b["h"] / .94; line = z["tail_bones"].astype(float); s.long = np.linalg.norm(np.diff(line, axis=0), axis=1) * s.k
        height = H[I["pelvis"]][2] * .55 + H[I["thigh_l"]][2] * .45; s.root = np.array([H[I["pelvis"]][0], back_at(b, height) - .03, height]); s.rest = s.root + (line - line[0]) * s.k; s.z = z; frames = lambda t: (A.killer(t) if who == "killer" else A.lies(t)); other = lambda t: (A.lies(t) if who == "killer" else A.killer(t))
        s.t0 = getattr(A, "start", 0.); steps = int((A.end + 1.3 - s.t0) * FPS) + 1; own, foe = apart.Rods(b), apart.Rods((A.V if who == "killer" else A.K).b); r = np.interp(np.arange(8), [0, 5, 7], [.036, .030, .022]) * s.k; pel = I["pelvis"]; s.path = []; p = v = None; SUB = 6; s.r, s.own, s.foe = r, own, foe
        poses = [A.killer(t)[1] for t in (1., 3.)] + [A.lies(t)[1] for t in (1., 3., A.end)]; key = hashlib.md5(np.round(np.concatenate(poses), 3).tobytes() + open(__file__, "rb").read()).hexdigest()[:12]; kept = f"{WEAR}/tail_{who}_{key}.npy"
        if os.path.exists(kept): s.path = np.load(kept); return
        F = [(frames(s.t0 + f / FPS), other(s.t0 + f / FPS)) for f in range(steps)]
        for f in range(-60, steps):
            (D, X), (E, Y) = F[max(f, 0)]; (D0, X0), (E0, Y0) = F[max(f - 1, 0)]
            for q in range(SUB):
                u = (q + 1) / SUB; W = D0[pel] * (1 - u) + D[pel] * u; x = X0 * (1 - u) + X[...] * u; y = Y0 * (1 - u) + Y * u; at = lambda c: x[pel] + W @ (c - H[pel]); goal = np.array([at(c) for c in s.rest])
                if p is None: p = goal.copy(); p[:, 2] = np.maximum(p[:, 2], .04); p[2:, 1] += side * .05 * np.arange(6); v = np.zeros_like(p)
                h = 1 / FPS / SUB; old = p.copy(); v[:, 2] -= 9.8 * h; v *= .985; p = p + v * h; lies = 1 - float(np.clip(W[2, 2] * 1.6, 0, 1)); own_ = .65 - .4 * lies; goal[1] = goal[0] + unit((goal[1] - goal[0]) * (1 - lies) + (W @ np.array([.12 * side, .22, -1.])) * s.long[0] * lies) * s.long[0]; goal[2] = goal[1] + unit((goal[2] - goal[1]) * (1 - lies) + (W @ np.array([.25 * side, .0, -1.])) * s.long[1] * lies) * s.long[1]; rods = [("own " + k, o) for k, o in own.at(x).items() if k.split("_")[0] in ("thigh", "calf", "foot", "belly")] + [(k, o) for k, o in foe.at(y).items() if k.split("_")[0] in ("thigh", "calf", "foot", "belly", "chest", "hand", "lowerarm", "upperarm")]
                for _ in range(4):
                    p[0], p[1] = goal[0], goal[0] * 0 + p[1] * (1 - own_) + goal[1] * own_; p[2] += (goal[2] - p[2]) * own_ * .2
                    for k in range(7): d = p[k + 1] - p[k]; l = np.linalg.norm(d); g = d * (1 - s.long[k] / l); p[k + 1] -= g * (.5 if k else 1.); p[k] += g * (.5 if k else 0.)
                    for k in range(1, 7): m = (p[k - 1] + p[k + 1]) / 2 - p[k]; bend = np.linalg.norm(m); stiff = max(0., bend - .022 * s.k) / max(bend, 1e-9) * .10; p[k] += m * stiff; p[k - 1] -= m * stiff * .5 * (k > 1); p[k + 1] -= m * stiff * .5
                    for name, ((a, c), rr) in rods:      # out of legs and bodies, sideways rather than up
                        for k in range(2, 8):
                            for w in (1., .5):
                                c0 = p[k] * w + p[k - 1] * (1 - w); e = c - a; g = a + e * np.clip((c0 - a) @ e / (e @ e + 1e-9), 0, 1); o = c0 - g; l = np.linalg.norm(o); near = rr + r[k] - l
                                if near > 0: push = (o if who == "killer" or name[:4] == "own " else o * [1, 1, .15]) / max(l, 1e-6) * near; p[k] += push * w; p[k - 1] += push * (1 - w) * (k > 2)
                    low = p[:, 2] < r; p[low, 2] = r[low]
                v = (p - old) / h; v[:, 2] = np.minimum(v[:, 2], .5); ground = p[:, 2] < r + .004; v[ground, :2] *= .75; v[ground, 2] = 0; sp = np.linalg.norm(v, axis=1); v *= np.minimum(1, 3. / np.maximum(sp, 1e-6))[:, None]
            if f >= 0: s.path.append(p.copy())
        s.path = np.array(s.path); g = np.exp(-.5 * (np.arange(-4, 5) / 1.6) ** 2); g /= g.sum(); s.path = np.stack([np.stack([np.convolve(np.pad(s.path[:, i, c], 4, "edge"), g, "valid") for c in range(3)], 1) for i in range(8)], 1); np.save(kept, s.path)

    def line(s, t): x = np.clip((t - s.t0) * FPS, 0, len(s.path) - 1.001); i = int(x); return s.path[i] * (1 - x + i) + s.path[i + 1] * (x - i)

    @staticmethod
    def fine(p, n=49):
        """A smooth line through the points, with a frame at each place that doesn't twist."""
        q = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]]); u = np.linspace(0, len(p) - 1.0001, n); i = u.astype(int); f = (u - i)[:, None]; a, b, c, d = q[i], q[i + 1], q[i + 2], q[i + 3]; L = .5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f ** 2 + (3 * b - a - 3 * c + d) * f ** 3)
        T = np.gradient(L, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True); return L, T

    def frames(s, p, side):
        L, T = s.fine(p); M = []; x = side
        for t in T: x = unit(x - t * (x @ t)); M.append(np.stack([x, np.cross(t, x), t]))
        return L, np.array(M)

    def skin(s, pts, t, D):
        """Points of the model's tail (in the model's own place) as the tail lies at t."""
        L0, M0 = s.frames(s.z["tail_bones"].astype(float), np.array([1., 0, 0])); L1, M1 = s.frames(s.line(t), D[I["pelvis"]] @ np.array([1., 0, 0])); shape = pts.shape; q = pts.reshape(-1, 3).astype(float); out = np.empty_like(q)
        if not hasattr(s, "near") or s.near[0] != len(q):
            k = np.concatenate([((q[a:a + 4000, None] - L0[None]) ** 2).sum(-1).argmin(1) for a in range(0, len(q), 4000)]); s.near = len(q), k, np.einsum("nij,nj->ni", M0[k], q - L0[k])
        _, k, loc = s.near; return (L1[k] + np.einsum("nij,ni->nj", M1[k], loc * s.k * 1.3)).reshape(shape)

    def furry(s, t, D):
        """The fur's strands, in a cache of their own beside the skin's."""
        mine = getattr(s, "near", None); s.near = getattr(s, "near2", (0,)); q = s.skin(s.z["tail_lock"], t, D); s.near2 = s.near; s.near = mine or (0,); return q



if __name__ == "__main__":
    name, (k, v) = sys.argv[1], sys.argv[2].split(","); A = act(name, k, v); T = np.arange(getattr(A, "start", 0.), A.end, 1 / 10); own = {"killer": A.killer, "victim": A.lies}; rods = {"killer": apart.Rods(A.K.b), "victim": apart.Rods(A.V.b)}; other = dict(killer="victim", victim="killer")
    for who in ("killer", "victim"):
        for kind in ("feather", "leather"):
            W = Wings((A.K if who == "killer" else A.V).b, kind); worst = {}; pick = np.arange(0, len(W.p), 9); W.p, W.w = W.p[pick], [w[pick] for w in W.w]
            for t in T:
                q = W.now(who, name, t, A.hit, *own[who](t)); X = own[other[who]](t)[1]
                for n, ((a, b), r) in rods[other[who]].at(X).items():
                    e = b - a; u = np.clip((q - a) @ e / (e @ e), 0, 1)[:, None]; g = 100 * (np.linalg.norm(q - a - u * e, axis=1) - r); deep = float(np.percentile(g, .4))
                    if deep < -1 and deep < worst.get(n, (0,))[0]: worst[n] = deep, t
            print(f"{who}'s {kind} wings in the other's", "; ".join(f"{n} {d:.0f} cm at {t:.1f}" for n, (d, t) in sorted(worst.items(), key=lambda x: x[1])[:6]) or "nothing")
        s = Tail(A, who); worst = {}
        for t in T:
            p = s.line(t)
            for tag, R, X in (("own", s.own, own[who](t)[1]), ("other's", s.foe, own[other[who]](t)[1])):
                for n, (rod, r) in R.at(X).items():
                    if tag == "own" and n in ("belly", "chest"): continue
                    d = min(apart.apart(rod, (p[i], p[i + 1])) - s.r[i + 1] for i in range(2, 7)) - r
                    if 100 * d < worst.get((tag, n), (-1.5,))[0]: worst[tag, n] = 100 * d, t
        print(f"{who}'s tail in", "; ".join(f"{a} {n} {d:.0f} cm at {t:.1f}" for (a, n), (d, t) in worst.items()) or "nothing", "| fastest %.1f m/s" % (np.abs(np.diff(s.path, axis=0)).max() * FPS))
