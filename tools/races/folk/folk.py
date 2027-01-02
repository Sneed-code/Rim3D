"""Elves and dwarves: real people's faces (the 24 scanned ways, assets/people_faces) under a race's own bones, by rule. Nobody's likeness, no AI-made heads.
The same body mesh, points and bones as everybody, so clips, expressions, clothes, gore and anatomy carry over; nothing of the body is taken away.
Not in the game (sneed 2027-01-02): docs/status/lhgufk.md. MH = MakeHuman's data (tools/makehuman/mh_data.py).

    python3 folk.py <MH> check | export        check: eyes, head step, sizes; export: assets/folk/<m|f>_<race>_<part>.target.gz"""
import glob, gzip, json, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.join(HERE, "..", "..", ".."); sys.path.insert(0, os.path.join(REPO, "tools", "makehuman"))
import mh_builds as B, mh_races as MR, mh_eyes as ME, head_only  # noqa: E402
both, push = MR.both, MR.push
from people import RACES  # noqa: E402

S = B.SKIN


def target(path, n):
    d = np.zeros((n, 3))
    with gzip.open(path, "rt") as f: a = np.array([l.split() for l in f if l.strip() and l[0] != "#"], float)
    d[a[:, 0].astype(int)] = a[:, 1:]; return B.metres(d)


class Folk:
    def __init__(o, data):
        o.h = B.Human(data); o.n = len(o.h.rest); o.ways = [target(f, o.n) for f in sorted(glob.glob(os.path.join(REPO, "assets", "people_faces", "*.target.gz")))]
        o.base = {s: B.metres(o.h.rest + o.h.macro(**B.BASE[s])) for s in "fm"}; o.tri = ME.triangles(o.h)
        from scipy.spatial import cKDTree
        p = o.base["f"][:S]; o.mir = cKDTree(p).query(p * [-1, 1, 1])[1]

    def sliders(o, d): return B.metres(sum((o.h.target(k, w) for k, w in d.items() if w), np.zeros((o.n, 3))))

    def older(o, sex):
        "a grown person's face: MakeHuman's own old head less its young one, the average figure"
        g = {"f": "female", "m": "male"}[sex]; T = o.h.T; c = np.zeros((o.n, 3))
        for a, w in (("old", 1), ("young", -1)):
            for k in (f"caucasian-{g}-{a}", f"universal-{g}-{a}-averagemuscle-averageweight"):
                    i = "targets/macrodetails/" + k
                    if i + ".index" in T.files: c[T[i + ".index"]] += T[i + ".vector"] * (w * 1e-3)
        c = B.metres(c); p = o.base[sex]; near = np.minimum(*(np.linalg.norm(p - ME.ball(p, s)[0], axis=1) for s in (1, -1)))
        return c * (1 - .75 * np.exp(-(near / .024) ** 4))[:, None]        # MakeHuman's old lids hang off the ball; the lids are mh_eyes.py's work

    def sym(o, d):
        "both halves alike (uneven sides are mh_uneven.py's, by the person's number)"
        e = d.copy(); e[:S] = (d[:S] + d[:S][o.mir] * [-1, 1, 1]) / 2; return e

    def eye(o, p): return (ME.ball(p, 1)[0] + ME.ball(p, -1)[0]) / 2

    def head(o, race, sex, i):
        """All of a person's head on the plain body: {'face': move of everything but the ears, 'ears': theirs}"""
        R = RACES[race]; who = R[sex][i]; p0 = o.base[sex]; eye0 = o.eye(p0)
        d = o.sliders({**R["head"], **R.get("head_" + sex, {})}) + o.sliders(who["head"]) + who.get("age", R["age"][sex]) * o.older(sex)
        d += ME.form(o.h, p0, sex) * R.get("form", 1.0)
        rng = np.random.default_rng(who["seed"]); w = np.clip(rng.normal(0, 0.62, 24), -1.1, 1.1); w *= min(1, 2.9 / np.linalg.norm(w)); w = np.array(who.get("ways", w)) * who.get("real", R["real"]); d += sum(a * b for a, b in zip(o.ways, w))
        top = o.sliders(who.get("skull", {})); d += top
        hd = MR.Head(o.h, p0); q = MR.pushed(hd, p0 + d, R["bones"] + R.get("bones_" + sex, []) + who["bones"], 1.0)
        k = R["size"][sex] * who.get("size", 1.0)            # the whole head, about the foot of the skull
        neck = p0[o.h.joint_verts["head"]].mean(0)
        q = q + (q - neck) * (k - 1)
        q = p0 + o.sym(q - p0) * (head_only.share(p0, eye0) * o.above(sex))[:, None]
        # the eyes: lids with a fold, the ball in the middle of them
        L = dict(ME.LIDS[sex]); L.update(R.get("lids", {})); L.update(who.get("lids", {})); q = ME.seated(o.h, ME.folded(o.h, q, **L), rise=who.get("rise", 0.0010))
        q[:S] = p0[:S] + (q[:S] - p0[:S] + (q[:S] - p0[:S])[o.mir] * [-1, 1, 1]) / 2
        e = o.ears(q, {**R["ears"], **who.get("ears", {})}) if "ears" in R else np.zeros_like(q)
        return {"face": q - p0, "ears": e}

    def above(o, sex):
        "0 on the points every race's check calls body (head_only.body_numbers, one list for both sexes), easing to 1 within 3 cm"
        from scipy.spatial import cKDTree
        if not hasattr(o, "_a"): o._a = {}
        if sex not in o._a: p = o.base[sex]; x = np.clip(cKDTree(p[head_only.body_numbers()]).query(p)[0] / .03, 0, 1); o._a[sex] = x * x * (3 - 2 * x)
        return o._a[sex]

    def earskin(o):
        "the ear's own points: what stands off the side of the plain head, with soft edges nowhere near the skull"
        if not hasattr(o, "_e"):
            m = np.linalg.norm(o.sliders(both("ear-wing-incr", 1.0)), axis=1); p = o.base["m"]; x = np.clip((m / m.max() - 0.14) / 0.30, 0, 1); x[S:] = 0; o._e = x * x * (3 - 2 * x)
        return o._e

    def ears(o, p, r):
        """MakeHuman's own pointed ear (it moves the ear alone), then drawn out by rule: everything above the ear's middle goes the way the tip points,
        the further up the more, and narrows; long = metres added, up/back/out = which way, lobe = how much of the lobe stays."""
        d = o.sliders({**both("ear-shape-pointed", r["point"]), **both("ear-wing-incr", r["wing"]), **both("ear-scale-incr", r.get("scale", 0)), **both("ear-lobe-decr", r.get("nolobe", 0.5)), **both("ear-rot-backward", r.get("lean", 0))})
        own = o.earskin(); is_ear = own > 0
        q = p + d
        for s in (1, -1):
            m = is_ear & (q[:, 0] * s > 0); e = q[m]; go = np.array([s * r["out"], r["back"], r["up"]], float); go /= np.linalg.norm(go); t = e @ go; lo, hi = np.percentile(t[own[m] > .9], 25), t.max(); u = np.clip((t - lo) / (hi - lo), 0, 1); f = u ** 1.6
            mid = np.array([(e * np.exp(-((t - x) / .006) ** 2)[:, None]).sum(0) / np.exp(-((t - x) / .006) ** 2).sum() for x in np.linspace(lo, hi, 12)]); c = np.stack([np.interp(t, np.linspace(lo, hi, 12), mid[:, j]) for j in range(3)], 1); off = e - c; off -= np.outer(off @ go, go)
            side = np.array([0, 1., 0]) - go * go[1]; side /= np.linalg.norm(side); wide = off @ side
            e = e + go * (r["long"] * f)[:, None] - side * (wide * r.get("slim", .18) * np.sin(np.pi * np.clip(u, 0, 1) ** .8))[:, None] + np.array([s * .35 * r.get("curl", 0), 0, .0]) * (r["long"] * u ** 3)[:, None] + np.array([0, r.get("sweep", 0.0), 0]) * (u ** 2.4)[:, None]
            q[m] += (e - q[m]) * own[m][:, None]
        return q - p

    def body(o, race, sex):
        "{'body','hands','feet'}: shapes below the neck; nothing of the anatomy's own sliders is touched"
        R = RACES[race]; out = {}; p0 = o.base[sex]; below = 1 - head_only.share(p0, o.eye(p0))[:, None]
        for part in ("body", "hands", "feet"): out[part] = o.sliders({**R.get(part, {}), **R.get(part + "_" + sex, {})})
        out["body"] = out["body"] * np.where(head_only.body(p0, o.eye(p0))[:, None], 1.0, 1.0)
        if "stock" in R: out["body"] = out["body"] + o.stocky(p0 + out["body"], R["stock"][sex]) * np.where(head_only.body(p0, o.eye(p0)), 1.0, 1 - head_only.share(p0, o.eye(p0)))[:, None]
        out["below"] = below; return out

    def parts(o):
        "whose each point is (trunk, neck, head, upper arm, forearm, hand, thigh, shin, foot), from MakeHuman's own skin weights, softened over the skin"
        if hasattr(o, "_p"): return o._p
        kinds = dict(neck=("neck",), arm=("upperarm",), fore=("lowerarm",), hand=("wrist", "finger", "metacarpal"), thigh=("upperleg",), shin=("lowerleg",), foot=("foot", "toe"), trunk=("root", "spine", "pelvis", "breast", "clavicle", "shoulder", "special")); K = list(kinds) + ["head"]; w = np.zeros((o.n, len(K)))
        for k, v in o.h.weights.items():
            if v: a = np.array(v, float); w[a[:, 0].astype(int), next((i for i, n in enumerate(kinds) if k.startswith(kinds[n])), len(K) - 1)] += a[:, 1]
        from scipy.spatial import cKDTree
        import scipy.sparse as sp
        bare = np.nonzero(w.sum(1) < .01)[0]; full = np.setdiff1d(np.arange(S), bare); p = o.base["m"]; w[bare] = w[full[cKDTree(p[full]).query(p[bare])[1]]]; w /= w.sum(1, keepdims=True)
        t = o.h.faces; e = np.array([(a[i], a[(i + 1) % len(a)]) for a in t if max(a) < S for i in range(len(a)) if a[i] != a[(i + 1) % len(a)]]); A = sp.coo_matrix((np.ones(2 * len(e)), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(S, S)).tocsr(); A = sp.diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A
        for _ in range(12): w[:S] = .5 * w[:S] + .5 * (A @ w[:S])
        o._p = dict(zip(K, w.T)); return o._p

    def stocky(o, p, r):
        """The same body broader and deeper, every part in proportion: the trunk about its middle, each limb about its own bone, blended by whose skin it is, so nothing
        is pulled out on its own and nothing is flattened. r: wide, deep = the trunk at hip, waist, chest, shoulder; arm, fore, hand, thigh, shin, foot, neck = how thick. Returns moves."""
        from scipy.interpolate import PchipInterpolator as Curve
        J = {k: p[v].mean(0) for k, v in o.h.joint_verts.items()}; hip, sh = J["thigh_l"][2], J["upperarm_l"][2]; zs = [hip - .12, hip, hip + .42 * (sh - hip), hip + .76 * (sh - hip), sh, sh + .12]; ends = lambda v: [v[0], *v, v[-1]]; W, D = Curve(zs, ends(r["wide"])), Curve(zs, ends(r["deep"])); lim = lambda z: np.clip(z, zs[0], zs[-1]); yc = J["spine_02"][1] - .01
        trunk = lambda q: np.stack([q[:, 0] * (W(lim(q[:, 2])) - 1), (q[:, 1] - yc) * (D(lim(q[:, 2])) - 1), 0 * q[:, 2]], 1); P = o.parts(); out = P["trunk"][:, None] * trunk(p)
        # the neck: thickest where it runs into the shoulders; the shoulders stand high beside it (lift) and the big muscle from neck to shoulder is filled up (traps)
        nk = (J["neck_01"] + J["head"]) / 2; soft = lambda t: (lambda t: t * t * (3 - 2 * t))(np.clip(t, 0, 1)); k = np.interp(p[:, 2], [J["neck_01"][2], J["head"][2]], np.broadcast_to(r["neck"], 2)) - 1; out += (P["neck"] * k)[:, None] * (p - nk) * [1, 1, 0]
        limb = P["arm"] + P["fore"] + P["hand"]; ax_ = abs(p[:, 0]); ease = soft((p[:, 2] - zs[2]) / (sh - zs[2])); out[:, 2] += r.get("lift", 0) * P["trunk"] * ease * soft(ax_ / .05) * (1 - soft((ax_ - .08) / .09)) - r.get("drop", 0) * np.maximum(limb, P["trunk"] * ease * soft((ax_ - .11) / .08))        # from the neck down to the shoulder cap in one slope
        bump = np.exp(-((abs(p[:, 0]) - .085) / .062) ** 2 - ((p[:, 2] - sh - .045) / .060) ** 2 - ((p[:, 1] - J["neck_01"][1] - .025) / .060) ** 2); out += (r.get("traps", 0) * bump * (P["trunk"] + P["neck"] + P["arm"]))[:, None] * np.array([.0, .25, 1.])
        for s, c in ((1, "l"), (-1, "r")):
            half = np.clip(.5 + p[:, 0] * s / .09, 0, 1); half = half * half * (3 - 2 * half)        # no seam down the middle
            for root, chain in (("upperarm_", (("arm", "upperarm_", "lowerarm_"), ("fore", "lowerarm_", "hand_"), ("hand", "hand_", "middle_01_"))), ("thigh_", (("thigh", "thigh_", "calf_"), ("shin", "calf_", "foot_"), ("foot", "foot_", "ball_")))):
                shift = trunk(J[root + c][None])[0]
                for part, a, b in chain:
                    a, b = J[a + c], J[b + c]; ax = (b - a) / np.linalg.norm(b - a); off = p - a; t = off @ ax / np.linalg.norm(b - a); off = off - np.outer(off @ ax, ax); k = (Curve(np.linspace(0, 1, len(r[part])), r[part])(np.clip(t, 0, 1)) - 1)[:, None] if np.ndim(r[part]) else r[part] - 1
                    if part == "hand": m = (p - a) * k
                    elif part == "foot": m = (p - a) * [k, k * .6, 0]
                    else:
                        m = off * k
                        if part == "thigh": inner = np.clip(-off[:, 0] * s / .05, 0, 1); m = m * (1 - .55 * inner * inner * (3 - 2 * inner))[:, None]        # the inner sides keep clear of each other
                    out += (P[part] * half)[:, None] * (shift + m)
        for k, v in o.h.joint_verts.items():        # the joints' own marks go with their joint
            v = [i for i in v if i >= S]
            if v: out[v] = out[v].mean(0)
        return out

    def uneven(o, seed, much=1.0):
        "no face is the same left and right: the game's own ways (mh_uneven.py), rolled from the person's number; the game puts them on itself, so they are never in the files"
        import mh_uneven
        if not hasattr(o, "_u"): o._u = {w: target(os.path.join(REPO, "assets", "mh_uneven", w.lower() + ".target.gz"), o.n) for w in mh_uneven.WAYS}
        return sum(o._u[w] * v for w, v in mh_uneven.roll(seed, much).items())

    def person(o, race, sex, i, build=True):
        "everything worn, MakeHuman's stance; the builds (fat, muscle, frame) as the game's body sliders would"
        R = RACES[race]; h = o.head(race, sex, i); b = o.body(race, sex); p = o.base[sex] + h["face"] + h["ears"] + b["body"] + b["hands"] + b["feet"]
        if build: p = p + o.builds(sex, {**R["builds"][sex], **R[sex][i].get("builds", {})})
        return p

    def builds(o, sex, w):
        d = np.zeros((o.n, 3))
        for k, v in w.items():
            f = os.path.join(REPO, "assets", "mh_builds", f"{sex}_{k.lower()}.target.gz")
            if os.path.exists(f): d += target(f, o.n) * v
            elif k in ("Thin", "Heavy", "Muscular"):
                key = {"Thin": dict(weight=0.0), "Heavy": dict(weight=1.0), "Muscular": dict(muscle=1.0)}[k]; d += B.metres(o.h.macro(**{**B.BASE[sex], **key}) - o.h.macro(**B.BASE[sex])) * v
            else: raise KeyError(k)
        return d


def main(data, what="check"):
    F = Folk(data); bad = 0
    for race in RACES:
        for sex in "fm":
            p0 = F.base[sex]
            for i, who in enumerate(RACES[race][sex]):
                h = F.head(race, sex, i); q = p0 + h["face"] + h["ears"]; m = [ME.measure(q, F.tri, s) for s in (1, -1)]; still = np.abs((h["face"] + h["ears"])[:S][head_only.body(p0[:S], F.eye(p0))]).max() * 1000; wrong = any(x is None or abs(x["off"]) > ME.OFF or not .0055 < x["open"] < .0120 for x in m) or still > .01; bad += wrong
                print(f"{race:6} {sex}{i} {who['name']:9} iris off the middle mm", [None if x is None else round(float(x["off"]) * 1000, 2) for x in m], "open mm", [None if x is None else round(float(x["open"]) * 1000, 1) for x in m], "body moved mm %.3f" % still, "WRONG" if wrong else "")
    return bad


if __name__ == "__main__":
    if sys.argv[2:3] == ["export"]: import export; sys.exit(1 if export.main(sys.argv[1], *sys.argv[3:4]) else 0)
    sys.exit(1 if main(*sys.argv[1:3]) else 0)
