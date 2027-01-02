"""Captives on men and women of all sizes, by the game's own rule (Bound.cpp, WireRope.cpp) and with its models: a rough film.
    PAIR_WORK=... blender -b -P tools/captives/film.py -- <folder of props.py> <out folder> [still N] scene...      scenes: line wall ground"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bound as CB
from bound import FREE, FRONT, BEHIND, SPREAD, how
from rule import *
import rend as R, bpy, json
from mathutils import Matrix
from clips import RING_UP, RING_LOW
PROPS, OUT, *W = sys.argv[sys.argv.index("--") + 1:]; FPS = int(os.environ.get("FILM_FPS", "15")); SPEED = {k: v.get("metresPerSecond") for k, v in json.load(open(CB.HERE + "/clips.json")).items()}
RAD = dict(wrist=.034, ankle=.050, neck=.070); near = lambda m: (lambda u: u[0] @ u[2])(np.linalg.svd(m))
unit = lambda v: v / np.linalg.norm(v)


def mix(a, b, u):
    if u <= 0: return a
    if u >= 1: return b
    u = u * u * (3 - 2 * u); D = np.array([near(x * (1 - u) + y * u) for x, y in zip(a[0], b[0])]); return D, None, a[1][I["pelvis"]] * (1 - u) + b[1][I["pelvis"]] * u


class Person:
    def __init__(s, k): s.b = who(k); s.r = {}; s.fig = None; s.rad = {}
    def pose(s, name, t, at, yaw, rate=1.):
        c = clip(name); q = s.r.setdefault(name, Retarget(s.b, c)); n = (c.L - 1) / 30; t = t * rate; t = t % n if name in B_LOOPS else min(t, n); D, X = q.at(t * 30); return place(D, X, (*at, 0), yaw)
    def bind(s, D, X, holds, rings=None, weight=1.):
        b = s.b; f = D[I["spine_03"]] @ [0, -1, 0]; x = BB(b, D, X); P = lambda n: [X[I[f"{n}_{k}"]] for k in "lr"]; hand, foot = CB.solve(x[:48], x[48], x[49], x[50:53], P("foot"), P("ball"), holds, rings, weight)
        g = np.array(f); g[2] = 0; g = unit(g) if np.linalg.norm(g) > .2 else np.array([0, -1., 0]); D, X = arms(b, D, X, g, np.cross(g, [0, 0, 1]), hand.ravel())
        for k, n in enumerate("lr"):
            if foot[k][0] > 0:
                a, c, e = (I[f"{z}_{n}"] for z in ("thigh", "calf", "foot")); l1, l2 = np.linalg.norm(X[c] - X[a]), np.linalg.norm(X[e] - X[c]); v = foot[k][1:4] - X[a]; d = min(np.linalg.norm(v), .998 * (l1 + l2)); u = unit(v); w = foot[k][4:7]; w = unit(w - u * (w @ u)); q = np.clip((l1 * l1 + d * d - l2 * l2) / (2 * l1 * d), -1, 1); knee = X[a] + u * l1 * q + w * l1 * math.sqrt(1 - q * q); sole = D[e].copy(), D[I["ball_" + n]].copy()
                D, X = turn(b, D, X, "thigh_" + n, between(X[c] - X[a], knee - X[a])); D, X = turn(b, D, X, "calf_" + n, between(X[e] - X[c], X[a] + u * d - X[c])); D, X = turn(b, D, X, "foot_" + n, sole[0] @ D[e].T)
        return D, X
    def radius(s, joint, toward, up):
        """How thick it is there, clothes and all."""
        k = (joint, up)
        if k not in s.rad:
            H = s.b["head"]; a, t = H[I[joint]], unit(H[I[toward]] - H[I[joint]]); far = []
            for p in s.b["parts"]:
                if p["name"] in ("low-poly", "eyebrow001") or "hair" in p["dir"]: continue
                d = p["v"] - a; h = d @ t; m = (abs(h - up) < .018) & (np.linalg.norm(d, axis=1) < .16); side = joint[-2:] if joint[-2] == "_" else None; m &= p["W"][:, [i for i, n in enumerate(BONES) if (side and n.endswith(side) and any(z in n for z in ("arm", "hand", "calf", "foot", "thumb"))) or (side is None and ("neck" in n or n == "head"))]].sum(1) > .5; seen = np.zeros(len(m), bool); seen[np.unique(p["f"])] = True; m &= seen; q = d[m] - np.outer(h[m], t); far += list(np.linalg.norm(q, axis=1))
            s.rad[k] = float(np.percentile(far, 90)) if far else .04
        return s.rad[k]


B_LOOPS = {k for k, v in json.load(open(CB.HERE + "/clips.json")).items() if v["loop"]}
class Stock:
    """Linked copies of each model, as many as a frame needs."""
    def __init__(s): s.me, s.o, s.n = {}, {}, {}
    def begin(s): s.n = {k: 0 for k in s.o}
    def put(s, name, at, x, z, scale=1.):
        if name not in s.me:
            a = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=f"{PROPS}/{name}/{name}.glb"); new = [o for o in bpy.data.objects if o not in a]; o = next(o for o in new if o.type == "MESH"); s.me[name] = o.data
            for q in new: bpy.data.objects.remove(q)
            s.o[name], s.n[name] = [], 0
        if s.n[name] >= len(s.o[name]): o = bpy.data.objects.new(name, s.me[name]); R.sc.collection.objects.link(o); s.o[name].append(o)
        o = s.o[name][s.n[name]]; s.n[name] += 1; z = unit(z); x = unit(x - z * (x @ z)); m = np.eye(4); m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = x * scale, np.cross(z, x) * scale, z * scale, at; o.matrix_world = Matrix(m.tolist()); o.hide_render = False
    def end(s):
        for k, v in s.o.items():
            for o in v[s.n[k]:]: o.hide_render = True
    def clear(s):
        for v in s.o.values():
            for o in v: bpy.data.objects.remove(o)
        s.o = {k: [] for k in s.o}


def dressed(st, p, D, X, holds, collar=False, rings=None):
    """The cuffs, irons and ropes on a body, and the chains between them. Returns the collar's rings: behind, before."""
    rope = bool(holds[3]); h = p.b["h"]; wr, an, hog = holds[0], holds[1] or holds[2], holds[2]; ends = {}
    def cuff(model, rad, joint, toward, up, to, ringAt, fat=1.):
        a, t = X[I[joint]], unit(X[I[toward]] - X[I[joint]]); q = p.radius(joint, toward, up) * fat + .003; k = q / RAD[rad]; c = a + t * up; o = to - c; o = unit(o - t * (o @ t)); st.put(model, c, o, t, k); return c + o * ringAt * k
    if wr or hog:
        for i, n in enumerate("lr"): other = "rl"[i]; to = rings[i] if wr == SPREAD and rings is not None else X[I["hand_" + other]]; ends["w" + n] = cuff("Bound_Wrap" if rope or hog else "Bound_Cuff", "wrist", "hand_" + n, "lowerarm_" + n, .030 * h, to, .050 if rope or hog else .062)
    if an:
        for i, n in enumerate("lr"): other = "rl"[i]; to = rings[2 + i] if wr == SPREAD and rings is not None else X[I["foot_" + other]]; ends["a" + n] = cuff("Bound_Wrap" if rope or hog else "Bound_Iron", "ankle" if not (rope or hog) else "wrist", "foot_" + n, "calf_" + n, .055 * h, to, .050 if rope or hog else .083)
    def chain(a, b, length, model="Bound_Link", pitch=.0285, turned=True):
        for l in CB.sag(a, b, max(length, np.linalg.norm(b - a) * 1.002), pitch, turned): st.put(model, l[0], l[1], l[2])
    if wr == SPREAD and rings is not None:
        for i, n in enumerate("lr"): chain(ends["w" + n], rings[i], .0, "Bound_LinkHeavy", .0415); chain(ends["a" + n], rings[2 + i], .22, "Bound_LinkHeavy", .0415)
    else:
        if wr and not rope and not hog: chain(ends["wl"], ends["wr"], .075)
        if holds[1] and not hog: chain(ends["al"], ends["ar"], .36 * h)
        if hog: chain((ends["wl"] + ends["wr"]) / 2, (ends["al"] + ends["ar"]) / 2, .0, "Bound_Rope", .052, False); chain(ends["al"], ends["ar"], 0., "Bound_Rope", .052, False)
    if collar:
        a, t = X[I["neck_01"]], unit(X[I["head"]] - X[I["neck_01"]]); f = D[I["neck_01"]] @ [0, -1, 0]; f = unit(f - t * (f @ t)); q = p.radius("neck_01", "head", .035 * h) * .97 + .004; k = q / RAD["neck"]; c = a + t * .035 * h; st.put("Bound_Collar", c, f, t, k); return c - f * .122 * k, c + f * .122 * k


def line():
    """Four chained neck to neck behind a slave caravan; the second catches a foot, goes down and gets up again."""
    P = [Person(k) for k in ("man", "woman", "bigman", "smallwoman")]; v = min(.42 * p.b["h"] * .92 * 1.5 / math.sqrt(p.b["h"]) for p in P); gap, T0, T1, x = 1.12, 2.6, 6.1, -2.9; S = [CB.Swing(1.22, .0415) for _ in P[1:]]; walked = 0.; stood = [0.] * 4; go = 1.; hold = how(FRONT, True); was = None
    for i in range(int(9.0 * FPS)):
        t = i / FPS; want = 0. if T0 - .1 < t < T1 else 1.; go += np.clip(want - go, -1 / FPS / .35, 1 / FPS / .5); walked += v * go / FPS; out = []; neck = []
        for j, p in enumerate(P):
            at = (x + walked + gap * (1.5 - j) + .8, 0); w = p.pose("CaptiveWalk" if j % 2 == 0 else "CaptiveWalk", walked / (SPEED["CaptiveWalk"] * p.b["h"]) + .37 * j, at, math.pi / 2); still = 1 - go
            if still > 0: s = p.pose("CaptiveStumble", max(0, t - T0), at, math.pi / 2) if j == 1 else p.pose("CaptiveRestless", t + 2.3 * j, at, math.pi / 2); m = mix(w, s, still); w = m if m[1] is not None else (m[0], fk(p.b, m[0], m[2]))
            D, X = p.bind(*w, hold); out.append((p, D, X, hold))
        yield out, lambda st, out=out: chained(st, out, S)
def chained(st, out, S):
    n = [dressed(st, p, D, X, h, collar=True) for p, D, X, h in out]
    for a, b, s in zip(n, n[1:], S):
        for l in s.step(a[0], b[1], 1 / FPS): st.put("Bound_LinkHeavy", l[0], l[1], l[2])


def wall():
    """One on the frame, one on the wall: tired, and pulling at the chains."""
    P = [Person("bigman"), Person("woman")]; at = [(-1.35, 0), (1.25, 0)]; hold = how(SPREAD, True); y = [.0, .0]
    for i in range(int(8. * FPS)):
        t = i / FPS; out = []
        for j, p in enumerate(P):
            r = np.array([[g * o, .03 if j == 0 else .33, u] for o, u in (RING_UP, RING_LOW) for g in (1, -1)]); r[:, :1] *= 1 if j else 1.06; r = r + [*at[j], 0]; place_ = (at[j][0], at[j][1] + (.0 if j == 0 else .19)); a = p.pose("CaptiveHang", t + 3 * j, place_, 0.); 
            if j == 0: b = p.pose("CaptiveHangPull", t, place_, 0.); u = min(1, max(0, (t - 4.) / .6)) * min(1, max(0, (7.4 - t) / .6)); m = mix(a, b, u); a = m if m[1] is not None else (m[0], fk(p.b, m[0], m[2]))
            D, X = p.bind(*a, hold, r); out.append((p, D, X, hold, r))
        def things(st, out=out):
            st.put("ShackleFrame", np.array([at[0][0], .0, 0]), np.array([1., 0, 0]), np.array([0, 0, 1.])); st.put("WallShackles", np.array([at[1][0], at[1][1] - .09, 0]), np.array([1., 0, 0]), np.array([0, 0, 1.]))
            for p, D, X, h, r in out: dressed(st, p, D, X, h, rings=r)
        yield [o[:4] for o in out], things


def ground():
    """Kneeling, sitting with the hands before and behind, and hogtied."""
    cast = [("smallwoman", "CaptiveKneel", how(BEHIND, True), (-1.75, .35), 25, 0), ("man", "CaptiveSit", how(FRONT, True), (-.65, .5), 10, 1.), ("bigwoman", "CaptiveSitBehind", how(BEHIND, rope=True), (.5, .5), -12, 2.), ("tallman", "CaptiveHogtiedStruggle", how(hogtied=True, rope=True), (1.05, -.75), 62, 0)]; P = [Person(c[0]) for c in cast]
    for i in range(int(6.7 * FPS)):
        out = []
        for p, c in zip(P, cast): D, X = p.bind(*p.pose(c[1], i / FPS + c[5], c[3], math.radians(c[4])), c[2]); out.append((p, D, X, c[2]))
        yield out, lambda st, out=out: [dressed(st, *o) for o in out]


CAM = dict(line=((.2, -6.2, 1.5), (0.1, 0, .92), 38, 2.6), wall=((-.15, -5.0, 1.45), (-.05, 0, 1.08), 40, .43), ground=((-.1, -4.9, 2.1), (.0, .0, .40), 38, 2.4))
if __name__ == "__main__":
    still = int(W[1]) if W[0] == "still" else 0; W = W[2:] if still else W; w_ = 1100 if still else 854; os.makedirs(OUT, exist_ok=True)
    for name in W:
        R.start(w_, w_ * 9 // 16 // 2 * 2, 12 if still else 6); R.sc.cycles.max_bounces = 2; at, to, lens, back = CAM[name]; R.room(back); R.cam(at, to, lens); st = Stock(); figs = {}
        for i, (people, things) in enumerate(globals()[name]()):
            if still and i % still:
                if name == "line": st.begin(); things(st)      # the chains swing on
                continue
            st.begin(); things(st); st.end()
            for p, D, X, _ in people:
                if p not in figs: figs[p] = R.Fig(p.b)
                figs[p].set(D, X)
            R.shot(f"{OUT}/{name}_{i:03d}.jpg")
