"""Does anything go through anything? Every move on several pairs of dressed bodies (people.py), ten moments a second: killer and victim
into one another, the weapon into its own bearer (always wrong) and into the victim outside a cut, either of them into the ground.
    python3 tools/executions/check.py [Move ...] [--pairs man,tallman bigman,smallwoman] [--fps 10]
Prints the worst of each and exits 1 past the limits. Depths in cm, by the nearest skin or cloth and the way it faces."""
import argparse, multiprocessing, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from people import *
from pose import skin
from scipy.spatial import cKDTree

LIMIT = {"bodies": 4.5, "own weapon": 3, "weapon in victim": 2.5, "ground": 4.5, "hand short": 6}  # soft flesh and cloth give a little where a knee or a fist presses
PAIRS = ["man,tallman", "bigman,smallwoman", "smallwoman,giantobese", "woman,woman"]


class Skin:
    """A person's outside: points, the way each faces, and what bone each goes with."""
    def __init__(s, p):
        s.p = p; b = p.b.b; keep = [i for i, q in enumerate(b["parts"]) if q["name"] not in ("low-poly", "eyebrow001")]; s.keep = keep; F, k = [], 0
        for i in keep: q = b["parts"][i]; F.append(q["f"] + k); k += len(q["v"])
        s.f = np.concatenate(F); s.bone = np.concatenate([b["parts"][i]["W"].argmax(1) for i in keep]); s.used = np.zeros(k, bool); s.used[s.f.ravel()] = True
    def at(s, D, X):
        v = skin(s.p.b.b, D, X); v = np.concatenate([v[i] for i in s.keep]); a, b, c, d = (v[s.f[:, i]] for i in range(4)); n = np.cross(c - a, d - b); w = np.where(np.linalg.norm(d - a, axis=1)[:, None] < 1e-9, np.cross(b - a, c - a), n); N = np.zeros_like(v)
        for i in range(4): np.add.at(N, s.f[:, i], w)
        return v, N / np.maximum(1e-9, np.linalg.norm(N, axis=1, keepdims=True))


def inside(P, v, n, tree, used, near=.12):
    """How deep points are under a skin (cm), 0 outside: by the three nearest places of it, all of which must agree."""
    d, i = tree.query(P, k=3, distance_upper_bound=near); ok = np.isfinite(d).all(1); out = np.zeros(len(P))
    if ok.any(): i = used[i[ok]]; q = -((P[ok][:, None] - v[i]) * n[i]).sum(-1); out[ok] = np.maximum(0, q.min(1)) * 100
    return out


def through(P, solid, DX, use):
    """How deep points are in a body's measured tubes (cm): the nearest places of skin alone can mistake a fold of cloth for an inside."""
    out = np.zeros(len(P))
    for t in solid.tubes(solid.pose(*DX))[use]: a, ab = t[:3], t[3:6] - t[:3]; w = np.clip((P - a) @ ab / max(1e-9, ab @ ab), 0, 1); out = np.maximum(out, t[6] * (1 - w) + t[7] * w - np.linalg.norm(P - a - w[:, None] * ab, axis=1))
    return out * 100


def one(job):
    move, who, fps = job; pair = Pair(move, *who.split(",")); K, V = Skin(pair.k), Skin(pair.v); worst = {k: (0., 0., "") for k in LIMIT}; reach, behind, _ = pair.arm; cues = [(b["at"], b["cue"]) for b in pair.m["beats"]]; sever = pair.cues.get("sever", 1e9)
    handbones = [i for i in range(len(BONES)) if any(k in BONES[i] for k in ("hand", "thumb", "index", "middle", "ring", "pinky"))]; headbones = BRANCH[I["neck_01"]]; armbones = handbones + [I["lowerarm_l"], I["lowerarm_r"]]  # the arms go with what they hold
    def note(k, d, t, what):
        if d > worst[k][0]: worst[k] = (round(float(d), 1), round(float(t), 2), what)
    for t in np.arange(0, pair.T + 1e-6, 1 / fps):
        o = pair.at(t); (kv, kn), (vv, vn) = K.at(*o["K"]), V.at(*o["V"]); ku, vu = np.nonzero(K.used)[0], np.nonzero(V.used)[0]
        if t > sever: vu = vu[~np.isin(V.bone[vu], headbones)]  # the head is off: it goes with the hand
        for sd, d in o["miss"].items(): note("hand short", d * 100, t, sd)
        kt, vt = cKDTree(kv[ku]), cKDTree(vv[vu]); a = inside(kv[ku], vv, vn, vt, vu); b = inside(vv[vu], kv, kn, kt, ku); a[np.isin(K.bone[ku], handbones)] *= .5  # fingers close into cloth and hair
        for d, idx, S in ((a, ku, K), (b, vu, V)): i = d.argmax(); note("bodies", d[i], t, ("killer's " if S is K else "victim's ") + BONES[S.bone[idx[i]]])
        for v, u, S, w in ((kv, ku, K, "killer's "), (vv, vu, V, "victim's ")): i = v[u][:, 2].argmin(); note("ground", -v[u][i, 2] * 100, t, w + BONES[S.bone[u[i]]])
        if o["weapon"] is not None:
            g, x, slid = o["weapon"]; s = np.linspace(-behind + slid, reach + slid, 60); s = s[(s < -.07) | (s > .07)]; P = g + x[None] * s[:, None]; ok = ~np.isin(K.bone[ku], armbones); ku2 = ku[ok]; d = inside(P, kv, kn, cKDTree(kv[ku2]), ku2, .2); d = np.minimum(d, 1.5 + through(P, pair.solids[0], o["K"], ~np.isin(pair.solids[0].bone, armbones))); i = d.argmax(); note("own weapon", d[i], t, f"at {s[i]:.2f} m of it")
            if o["touching"] <= .05: d = inside(P, vv, vn, vt, vu, .2); i = d.argmax(); note("weapon in victim", d[i], t, f"at {s[i]:.2f} m of it")
    return move, who, worst


if __name__ == "__main__":
    a = argparse.ArgumentParser(); a.add_argument("moves", nargs="*"); a.add_argument("--pairs", nargs="*", default=PAIRS); a.add_argument("--fps", type=float, default=10); a = a.parse_args(); bad = 0
    import people; people._lib = people.lib()
    for w in {n for p in a.pairs for n in p.split(",")}: Body2(w)
    with multiprocessing.get_context("fork").Pool(int(os.environ.get("THREADS", 4))) as pool:
        for move, who, worst in pool.imap(one, [(m, w, a.fps) for m in (a.moves or MOVES) for w in a.pairs], chunksize=1):
            over = {k: v for k, v in worst.items() if v[0] > LIMIT[k]}; bad += len(over); print(f"{move:14} {who:22}", "ok  " if not over else "OVER", " | ".join(f"{k} {v[0]} at {v[1]} {v[2]}" for k, v in (over or {}).items()), flush=True)
    print("over the limit:", bad); sys.exit(bad > 0)
