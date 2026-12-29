"""A recorded clip's own skeleton, for the few whole-body changes an execution needs: the hips and back lead, feet stay where they were put,
arms ride along. Used by spear.py and sword.py."""
import json, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, "../mocap/pair"))
from paths import REPO, WORK

FPS = 30
TREE = dict(Hips=None, Spine="Hips", Spine1="Spine", Spine2="Spine1", Neck="Spine2", Head="Neck")
for S in ("Left", "Right"):
    TREE |= {S + "Shoulder": "Spine2", S + "Arm": S + "Shoulder", S + "ForeArm": S + "Arm", S + "Hand": S + "ForeArm", S + "UpLeg": "Hips", S + "Leg": S + "UpLeg", S + "Foot": S + "Leg", S + "ToeBase": S + "Foot"}
    for F in ("Thumb", "Index", "Middle", "Ring", "Pinky"):
        for j in range(1, 5): TREE[f"{S}Hand{F}{j}"] = f"{S}Hand{F}{j - 1}" if j > 1 else S + "Hand"


def curve(keys, t):
    """Through the keys at an easy pace, never past them (monotone cubic)."""
    x, y = map(np.array, zip(*keys)); d = np.diff(y) / np.diff(x); m = np.r_[0., [2 * a * b / (a + b) if a * b > 0 else 0. for a, b in zip(d, d[1:])], 0.]
    i = int(np.clip(np.searchsorted(x, t, "right") - 1, 0, len(d) - 1)); h = x[i + 1] - x[i]; u = np.clip((t - x[i]) / h, 0, 1)
    return y[i] * (1 + 2 * u) * (1 - u) ** 2 + m[i] * h * u * (1 - u) ** 2 + y[i + 1] * u * u * (3 - 2 * u) - m[i + 1] * h * u * u * (1 - u)


def paced(keys, t):
    """What moment of the recording plays at t: through (played at, recorded at), at an easy pace that never turns back."""
    x, y = map(np.array, zip(*keys)); d = np.diff(y) / np.diff(x); m = np.r_[d[0], [2 * a * b / (a + b) for a, b in zip(d, d[1:])], d[-1]]
    i = int(np.clip(np.searchsorted(x, t, "right") - 1, 0, len(d) - 1)); h = x[i + 1] - x[i]; u = np.clip((t - x[i]) / h, 0, 1)
    return y[i] * (1 + 2 * u) * (1 - u) ** 2 + m[i] * h * u * (1 - u) ** 2 + y[i + 1] * u * u * (3 - 2 * u) - m[i + 1] * h * u * u * (1 - u)


def ease(a, b, t): u = np.clip((t - a) / (b - a), 0, 1); return u * u * u * (u * (6 * u - 15) + 10)
def unit(v): return v / np.linalg.norm(v)
def ortho(m): U, _, V = np.linalg.svd(m); return U @ V


def between(a, b):
    a, b = unit(a), unit(b); v = np.cross(a, b); K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]); return np.eye(3) + K + K @ K / (1 + a @ b)


def about(axis, deg):
    a = unit(np.asarray(axis, float)); q = np.radians(deg); K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]]); return np.eye(3) + np.sin(q) * K + (1 - np.cos(q)) * K @ K


class Man:
    """The recording's own skeleton: turns of each bone in the world, joints from the hips out."""

    def __init__(s, name):
        z = np.load(f"{WORK}/clips/{name}.npz"); s.names = [str(x) for x in z["names"]]; s.i = {n: k for k, n in enumerate(s.names)}
        s.R, s.P, s.R0, s.H0 = z["R"].astype(float), z["P"].astype(float), z["R0"], z["H0"]
        s.par = [s.i.get(TREE.get(n) or "", -1) for n in s.names]; s.order = sorted(range(len(s.names)), key=s.depth)
        s.kids = {k: [c for c in range(len(s.names)) if k in s.line(c)] for k in range(len(s.names))}

    def line(s, k):
        out = [k]
        while s.par[out[-1]] >= 0: out.append(s.par[out[-1]])
        return out

    def depth(s, k): return len(s.line(k))

    def at(s, t):
        f = np.clip(t * FPS, 0, len(s.R) - 1.001); i = int(f); u = f - i; return np.array([ortho(a * (1 - u) + b * u) for a, b in zip(s.R[i], s.R[i + 1])]), s.P[i, s.i["Hips"]] * (1 - u) + s.P[i + 1, s.i["Hips"]] * u

    def fk(s, R, hip):
        X = np.empty((len(R), 3))
        for k in s.order: p = s.par[k]; X[k] = hip if p < 0 else X[p] + R[p] @ s.R0[p].T @ (s.H0[k] - s.H0[p])
        return X

    def turn(s, R, bone, by):
        for k in s.kids[s.i[bone]]: R[k] = by @ R[k]

    def limb(s, R, X, bones, to, keep=True, pole=None):
        """Two bones reach a place, bending the way they already do; the end keeps its own turn. Says how far it had to go."""
        a, b, c = (s.i[n] for n in bones); far = np.linalg.norm(to - X[c]); l1, l2 = np.linalg.norm(X[b] - X[a]), np.linalg.norm(X[c] - X[b]); v = to - X[a]; d = min(np.linalg.norm(v), (l1 + l2) * .998); u = unit(v)
        w = X[b] - X[a] if pole is None else pole; w = unit(w - u * (w @ u)); q = np.clip((l1 * l1 + d * d - l2 * l2) / (2 * l1 * d), -1, 1); joint = X[a] + u * l1 * q + w * l1 * np.sqrt(1 - q * q); end = R[c].copy(); kids = {k: R[k].copy() for k in s.kids[c]}
        s.turn(R, bones[0], between(X[b] - X[a], joint - X[a])); Y = s.fk(R, X[s.i["Hips"]]); s.turn(R, bones[1], between(Y[c] - Y[b], X[a] + u * d - joint))
        if keep:
            for k, m in kids.items(): R[k] = m
        return far


def smooth(m, wide=1.1):
    """A made clip without its small jitter (a Gaussian, `wide` frames)."""
    k = np.exp(-.5 * (np.arange(-4, 5) / wide) ** 2); k /= k.sum(); run = lambda a: np.apply_along_axis(lambda c: np.convolve(np.pad(c, 4, "edge"), k, "valid"), 0, a.reshape(len(a), -1)).reshape(a.shape)
    m.R = np.array([[ortho(b) for b in f] for f in run(m.R)]); hips = run(m.P[:, m.i["Hips"]]); m.P = np.array([m.fk(r, h) for r, h in zip(m.R, hips)]); return m


def swung(D, d0, d): return between(D @ d0, d) @ D      # a turn, bent the shortest way so that its bone d0 points along d


def frame(a, b): a = unit(a); b = unit(b - a * (a @ b)); return np.array([a, b, np.cross(a, b)]).T


def halfway(a, b, u): q = a.T @ b; w = np.degrees(np.arccos(np.clip((np.trace(q) - 1) / 2, -1, 1))); v = np.array([q[2, 1] - q[1, 2], q[0, 2] - q[2, 0], q[1, 0] - q[0, 1]]); return a if w < .1 or v @ v < 1e-12 else a @ about(v, w * u)


def elbows(m, R, X, poles=None):
    """The arms' bones turned about themselves so that each elbow bends about its own axis; joints and hands stay.
    An arm held straight has no axis: it takes the one it would have with its elbow toward its pole, or else hangs as at rest."""
    for S in ("Left", "Right"):
        a, b, c = (m.i[S + k] for k in ("Arm", "ForeArm", "Hand")); d = lambda p, q: unit(m.H0[q] - m.H0[p]); axis = unit(np.cross(d(a, b), [0, -1., 0])); C = R[m.i["Spine2"]] @ m.R0[m.i["Spine2"]].T
        u, l = unit(X[b] - X[a]), unit(X[c] - X[b]); plain = swung(C, d(a, b), u) @ axis if poles is None else unit(np.cross(poles[S], unit(X[c] - X[a]))); n = np.cross(u, l); w = float(ease(.10, .45, np.linalg.norm(n))); h = unit(plain * (1 - w) + (unit(n) * w if w else 0))
        for k, v, o in ((a, u, d(a, b)), (b, l, d(b, c))): R[k] = frame(v, h) @ frame(o, axis).T @ m.R0[k]


def calm(m, P, Rs, wide=3., arms=("Left", "Right")):
    """No elbow jerks: where each one points, and where each hand goes, evened out over a few frames. Changes Rs, returns the joints."""
    k = np.exp(-.5 * (np.arange(-12, 13) / wide) ** 2); k /= k.sum(); run = lambda a, k: np.array([np.convolve(np.pad(c, len(k) // 2, "edge"), k, "valid") for c in np.asarray(a).T]).T; q = np.exp(-.5 * (np.arange(-3, 4) / 1.2) ** 2); q /= q.sum(); P = np.array(P)
    for S in arms:      # the hand's own turn first
        c = m.i[S + "Hand"]; H = np.array([R[c] for R in Rs]); G = run(H.reshape(-1, 9), q).reshape(-1, 3, 3)
        for R, h, g in zip(Rs, H, G):
            by = ortho(g) @ h.T
            for j in m.kids[c]: R[j] = by @ R[j]
    for S in arms:
        a, b, c = (m.i[S + n] for n in ("Arm", "ForeArm", "Hand")); d = np.array([unit(p[b] - p[a] - unit(p[c] - p[a]) * ((p[b] - p[a]) @ unit(p[c] - p[a]))) for p in P]); d, to = run(d, k), P[:, a] + run(P[:, c] - P[:, a], q)
        for f, R in enumerate(Rs): m.limb(R, P[f], (S + "Arm", S + "ForeArm", S + "Hand"), to[f], pole=d[f]); P[f] = m.fk(R, P[f][m.i["Hips"]])
    for f, R in enumerate(Rs): elbows(m, R, P[f]); P[f] = m.fk(R, P[f][m.i["Hips"]])
    return P


def look(m, R, hip, at, on=1., most=55.):
    """He looks at what he does: neck and head turn the face to a place, half each, no further than a neck goes from the chest."""
    if on <= 0: return
    C = R[m.i["Spine2"]] @ m.R0[m.i["Spine2"]].T; h = m.i["Head"]; X = m.fk(R, hip); to = unit(at - X[h]); face = C @ np.array([0., -1., 0.]); far = np.degrees(np.arccos(np.clip(face @ to, -1, 1)))
    if far > most: to = about(np.cross(face, to), most) @ face
    want = swung(C, np.array([0., -1., 0.]), to); up = m.R0[h]; now = R[m.i["Neck"]] @ m.R0[m.i["Neck"]].T, R[h] @ up.T
    half = halfway(C, want, .5)
    for k, was, goal in (("Neck", now[0], half), ("Head", now[1], want)):
        by = halfway(was, goal, on) @ was.T
        for q in (m.kids[m.i[k]] if k == "Head" else [m.i[k]]): R[q] = by @ R[q]


def within(a, b, most):
    """b, but no further from a than this many degrees; eased in from two thirds of it, so that nothing stops dead."""
    q = a.T @ b; far = np.degrees(np.arccos(np.clip((np.trace(q) - 1) / 2, -1, 1))); soft = most * 2 / 3; return b if far <= soft else halfway(a, b, (soft + (most - soft) * (1 - np.exp(-(far - soft) / (most - soft)))) / far)


def untwisted(m):
    """A made clip with every bone's turn found again from where its joints are. Kimodo puts the joints of someone lying down where they belong, but
    turns single bones of the back and legs half round about themselves, which wrings the skin like a cloth. The hips and the chest are trusted;
    the back shares what lies between them; a knee and an elbow bend about the axis they have; the rest bends the shortest way."""
    d0 = lambda a, b: unit(m.H0[m.i[b]] - m.H0[m.i[a]]); Rs = []
    for R, P in zip(m.R, m.P):
        X = lambda b: P[m.i[b]]; D = {b: R[k] @ m.R0[k].T for b, k in m.i.items()}; new = dict(Hips=D["Hips"], Spine2=D["Spine2"]); way = lambda a, b: unit(X(b) - X(a))
        for b, c, u in (("Spine", "Spine1", .33), ("Spine1", "Spine2", .67)): new[b] = swung(halfway(D["Hips"], D["Spine2"], u), d0(b, c), way(b, c))
        new["Head"] = within(D["Spine2"], D["Head"], 80.); new["Neck"] = within(halfway(D["Spine2"], new["Head"], .5), swung(halfway(D["Spine2"], new["Head"], .5), d0("Neck", "Head"), way("Neck", "Head")), 25.)
        for S in ("Left", "Right"):
            new[S + "Shoulder"] = swung(D["Spine2"], d0(S + "Shoulder", S + "Arm"), way(S + "Shoulder", S + "Arm"))
            for a, b, c, from_, axis in ((S + "UpLeg", S + "Leg", S + "Foot", "Hips", np.array([1., 0, 0])), (S + "Arm", S + "ForeArm", S + "Hand", S + "Shoulder", np.cross(d0(S + "Arm", S + "ForeArm"), [0, -1., 0]))):
                u, l = way(a, b), way(b, c); plain = swung(new[from_], d0(a, b), u) @ axis; n = np.cross(u, l); w = float(ease(.17, .60, np.linalg.norm(n))) if n @ plain > 0 else float(ease(.35, .80, np.linalg.norm(n))); h = unit(plain * (1 - w) + (unit(n) * w if w else 0))
                for k, d, o in ((a, u, d0(a, b)), (b, l, d0(b, c))): new[k] = frame(d, h) @ frame(o, axis).T
            new[S + "Foot"] = within(new[S + "Leg"], swung(new[S + "Leg"], d0(S + "Foot", S + "ToeBase"), way(S + "Foot", S + "ToeBase")), 55.); new[S + "ToeBase"] = new[S + "Foot"]
            hand = within(new[S + "ForeArm"], D[S + "Hand"], 65.)
            for b in m.names:
                if b.startswith(S + "Hand"): new[b] = hand @ D[S + "Hand"].T @ D[b]
        Rs.append(np.array([new.get(b, np.eye(3)) @ m.R0[k] for b, k in m.i.items()]))
    m.R = np.array(Rs); m.P = np.array([m.fk(r, p[m.i["Hips"]]) for r, p in zip(m.R, m.P)]); return m


def planted(m, low=.07, slow=.45, least=4):
    """A made clip whose standing feet stay where they are put: each time a foot is down it keeps one place, between two of them it is carried over.
    The first and the last place are the clip's own, so that it still begins and ends where it did. Says the furthest a foot was moved."""
    X, n, most = m.P.copy(), len(m.P), 0.; hips = X[:, m.i["Hips"]]
    for S in ("Left", "Right"):
        a = X[:, m.i[S + "Foot"]]; v = np.linalg.norm(np.gradient(a[:, :2], axis=0), axis=1) * FPS; down = (a[:, 2] < low) & (v < slow); runs, f = [], 0
        while f < n:
            g = f
            while g < n and down[g]: g += 1
            if g - f >= least: runs.append((f, g - 1))
            f = max(g, f + 1)
        t, d = [], []
        for q, r in runs:
            spot = a[0, :2] if q == 0 else a[-1, :2] if r == n - 1 else a[q:r + 1, :2].mean(0)
            for k in range(q, r + 1): t.append(k); d.append(spot - a[k, :2])
        if not t: continue
        off = np.array([np.interp(np.arange(n), t, [x[k] for x in d]) for k in (0, 1)]).T; k = np.exp(-.5 * (np.arange(-4, 5) / 1.3) ** 2); k /= k.sum(); off = np.array([np.convolve(np.pad(c, 4, "edge"), k, "valid") for c in off.T]).T; most = max(most, np.linalg.norm(off, axis=1).max())
        for f in range(n): m.limb(m.R[f], m.fk(m.R[f], hips[f]), (S + "UpLeg", S + "Leg", S + "Foot"), a[f] + [*off[f], 0.])
    m.P = np.array([m.fk(r, h) for r, h in zip(m.R, hips)]); return most


def keep(m, P, R, name):
    """Saves a made clip, its wrists eased by the one rule for all (a raw try of Kimodo stays as it is)."""
    if not name.startswith(("Try_", "DriveKeys")): from wrists import eased; P, R = eased(m, P, R)
    np.savez(f"{WORK}/clips/{name}.npz", names=m.names, P=P.astype("f4"), R=R.astype("f4"), R0=m.R0, H0=m.H0)


def knees(m, P):
    L = [np.degrees(np.arccos(np.clip([unit(p[m.i[S + "UpLeg"]] - p[m.i[S + "Leg"]]) @ unit(p[m.i[S + "Foot"]] - p[m.i[S + "Leg"]]) for p in P], -1, 1))) for S in ("Left", "Right")]; return "left knee %.0f to %.0f degrees, right %.0f to %.0f" % (L[0].min(), L[0].max(), L[1].min(), L[1].max())


def hardest(m, P): w = np.linalg.norm(np.diff(P, 2, axis=0) * FPS ** 2, axis=2); k = np.unravel_index(w.argmax(), w.shape); return "hardest start or stop %.0f m/s2, %s at %.2f s" % (w.max(), m.names[k[1]], k[0] / FPS)


def write(P, m, clip, name, hit, source, down=False):
    """The clip's row for the game: how the sim carries the body along with the recording (metres of a 1.80 m man: ahead, right).
    `down`: it is played by someone on the ground."""
    f = REPO + "/data/defs/MotionClips/MotionClips.json"; h = (P[:, m.i["Hips"]] - P[0, m.i["Hips"]]) * 1.1633; root = [[round(float(-q[1]), 4), round(float(-q[0]), 4), 0] for q in h]
    rows = open(f).read().rstrip().split("\n"); at = next((i for i, r in enumerate(rows) if r.startswith('  {"defName": "%s"' % clip)), None)
    if at is not None: del rows[at:at + 2]
    rows = rows[:-1]; rows[-1] = rows[-1].rstrip(",") + ","
    rows += ['  {"defName": "%s", "kind": "%s", "anim": "Mocap/A_%s", "from": 0.0, "seconds": %.3f, "hitSeconds": %.3f, %s"source": "%s",' % (clip, "Clip" if down else "Attack", name, (len(P) - 1) / FPS, hit, '"keepWhenDown": true, ' if down else '', source), '     "root": %s}' % json.dumps(root), "]"]
    open(f, "w").write("\n".join(rows) + "\n"); json.load(open(f))
