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


def keep(m, P, R, name): np.savez(f"{WORK}/clips/{name}.npz", names=m.names, P=P.astype("f4"), R=R.astype("f4"), R0=m.R0, H0=m.H0)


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
