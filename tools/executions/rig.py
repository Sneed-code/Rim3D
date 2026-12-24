"""The clips' own skeleton: captured takes mixed on it, limbs reached to places, written back as a take. Everything is the
turn of a bone from its rest (world), as in tools/mocap/pair/pose.py; z up, metres, a body at rest faces -y."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../mocap/pair"))
from paths import WORK

FPS = 30
_z = np.load(WORK + "/clips/FieldButcher.npz")
_all = [str(n) for n in _z["names"]]
_use = [i for i, n in enumerate(_all) if not n.startswith(("SIM.", "DEF.")) and not n.endswith("_end")]
NAMES = [_all[i] for i in _use]
R0, H0 = _z["R0"][_use].astype(float), _z["H0"][_use].astype(float)
J = {n: i for i, n in enumerate(NAMES)}


def _parent(n):
    if n == "Hips": return None
    chain = {"Spine": "Hips", "Spine1": "Spine", "Spine2": "Spine1", "Neck": "Spine2", "Head": "Neck", "HeadTop_End": "Head",
             "LeftEye": "Head", "RightEye": "Head"}
    if n in chain: return chain[n]
    s = "Left" if n.startswith("Left") else "Right"; b = n[len(s):]
    limb = {"Shoulder": "Spine2", "Arm": s + "Shoulder", "ForeArm": s + "Arm", "Hand": s + "ForeArm", "UpLeg": "Hips", "Leg": s + "UpLeg",
            "Foot": s + "Leg", "ToeBase": s + "Foot", "Toe_End": s + "ToeBase"}
    if b in limb: return limb[b]
    return s + "Hand" if b[-1] == "1" else s + b[:-1] + str(int(b[-1]) - 1)


PAR = [J[_parent(n)] if _parent(n) else -1 for n in NAMES]
ORDER = sorted(range(len(NAMES)), key=lambda i: (lambda f, i: f(f, i))(lambda f, i: 0 if PAR[i] < 0 else 1 + f(f, PAR[i]), i))
KIDS = {i: [k for k in range(len(NAMES)) if PAR[k] == i] for i in range(len(NAMES))}
N = len(NAMES)
Z = np.array([0., 0, 1])


def unit(v): return v / max(1e-9, np.linalg.norm(v))


def between(a, b):
    a, b = unit(a), unit(b); v = np.cross(a, b); c = a @ b
    if c < -.9999: v = unit(np.cross(a, [1, 0, 0] if abs(a[0]) < .9 else [0, 1, 0])); return 2 * np.outer(v, v) - np.eye(3)
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]); return np.eye(3) + K + K @ K / (1 + c)


def turn(axis, deg):
    a = unit(np.asarray(axis, float)); t = np.radians(deg); K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + np.sin(t) * K + (1 - np.cos(t)) * K @ K


def quats(m):
    m = np.asarray(m); K = np.zeros(m.shape[:-2] + (4, 4)); t = m[..., 0, 0] + m[..., 1, 1] + m[..., 2, 2]; K[..., 0, 0] = t
    for a, (i, j) in enumerate(((2, 1), (0, 2), (1, 0))):
        K[..., 0, a + 1] = K[..., a + 1, 0] = m[..., i, j] - m[..., j, i]
        for b in range(3): K[..., a + 1, b + 1] = m[..., a, b] + m[..., b, a] - (t if a == b else 0)
    return np.linalg.eigh(K)[1][..., :, -1]


def mats(q):
    q = q / np.linalg.norm(q, axis=-1, keepdims=True); w, x, y, z = np.moveaxis(q, -1, 0)
    return np.stack([np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)], -1), np.stack([2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)], -1),
                     np.stack([2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)], -1)], -2)


def mix(a, b, w):
    s = np.sign((a * b).sum(-1, keepdims=True)); s[s == 0] = 1; q = a * (1 - w) + b * s * w
    return q / np.linalg.norm(q, axis=-1, keepdims=True)


def mixm(A, B, w): return mats(mix(quats(A), quats(B), w))


def smooth(u): u = np.clip(u, 0, 1); return u * u * u * (u * (6 * u - 15) + 10)


class Take:
    """A captured take: local turns and the hips' height, its first heading taken out."""
    _all = {}

    def __new__(cls, n):
        if n not in cls._all:
            s = super().__new__(cls); z = np.load(f"{WORK}/clips/{n}.npz"); names = {str(x): i for i, x in enumerate(z["names"])}
            D = np.stack([z["R"][:, names[k]].astype(float) @ z["R0"][names[k]].T if k in names else np.repeat(np.eye(3)[None], len(z["R"]), 0) for k in NAMES], 1)
            L = D.copy()
            for i in range(N):
                if PAR[i] >= 0: L[:, i] = np.swapaxes(D[:, PAR[i]], 1, 2) @ D[:, i]
            s.q = quats(L); s.D = D; s.hip = z["P"][:, names["Hips"]].astype(float); cls._all[n] = s
        return cls._all[n]

    def heading(s, f, lying):
        """How far the body is turned about the upright: which way it faces, or (lying) which way its head points."""
        D = s.D[int(f), 0]; v = D @ ([0, 0, 1.] if lying else [0, -1., 0]); return np.arctan2(v[1], v[0]) + np.pi / 2

    def at(s, t):
        f = np.clip(t * FPS, 0, len(s.q) - 1); i = int(f); j = min(i + 1, len(s.q) - 1); u = f - i
        return mix(s.q[i], s.q[j], u), s.hip[i] * (1 - u) + s.hip[j] * u


def fk(L, hip):
    D = np.empty((N, 3, 3)); X = np.empty((N, 3))
    for i in ORDER:
        p = PAR[i]
        if p < 0: D[i], X[i] = L[i], hip
        else: D[i] = D[p] @ L[i]; X[i] = X[p] + D[p] @ (H0[i] - H0[p])
    return D, X


def locals_of(D): return np.stack([D[i] if PAR[i] < 0 else D[PAR[i]].T @ D[i] for i in range(N)])


def branch(i):
    out = [i]
    for k in KIDS[i]: out += branch(k)
    return out


BRANCH = {i: branch(i) for i in range(N)}


def swing(D, X, i, M):
    """Turns bone i and all that hangs on it by M about its joint."""
    b = BRANCH[i]; D[b] = M @ D[b]; X[b] = (X[b] - X[i]) @ M.T + X[i]


def reach(D, X, a, b, c, to, pole, most=.998):
    """Two bones a, b end their joint c at `to`, the middle joint towards `pole` (a way)."""
    l1, l2 = np.linalg.norm(H0[b] - H0[a]), np.linalg.norm(H0[c] - H0[b]); v = to - X[a]; d = np.clip(np.linalg.norm(v), abs(l1 - l2) + .01, (l1 + l2) * most); u = unit(v)
    n = pole - u * (pole @ u); n = unit(n) if np.linalg.norm(n) > 1e-4 else unit(np.cross(u, [0, 1, .1])); k = np.clip((l1 * l1 + d * d - l2 * l2) / (2 * l1 * d), -1, 1)
    mid = X[a] + u * l1 * k + n * l1 * np.sqrt(1 - k * k); end = X[a] + u * d; keep = D[BRANCH[c]].copy(); kx = X[BRANCH[c]] - X[c]
    swing(D, X, a, between(X[b] - X[a], mid - X[a])); swing(D, X, b, between(X[c] - X[b], end - X[b]))
    D[BRANCH[c]] = keep; X[BRANCH[c]] = X[c] + kx
    return np.linalg.norm(to - X[c])


def keyed(keys, t):
    """Values at times, eased through (monotone cubic: no overshoot between equal keys)."""
    T = np.array([k[0] for k in keys], float); V = np.array([np.atleast_1d(np.asarray(k[1], float)) for k in keys])
    if t <= T[0] or len(T) == 1: return V[0]
    if t >= T[-1]: return V[-1]
    h = np.diff(T)[:, None]; s = np.diff(V, axis=0) / h; m = np.zeros_like(V)
    for i in range(1, len(T) - 1):
        a, b = s[i - 1], s[i]; w1, w2 = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]; ok = a * b > 0
        m[i] = np.where(ok, (w1 + w2) / (w1 / np.where(ok, a, 1) + w2 / np.where(ok, b, 1)), 0)
    i = np.searchsorted(T, t) - 1; u = (t - T[i]) / h[i, 0]
    return V[i] * (1 + 2 * u) * (1 - u) ** 2 + m[i] * h[i] * u * (1 - u) ** 2 + V[i + 1] * u * u * (3 - 2 * u) + m[i + 1] * h[i] * u * u * (u - 1)


def write(path, Ds, Xs):
    """A take (tools/mocap/pair/extract.py's form), so every tool that reads clips reads it."""
    np.savez(path, names=NAMES, P=np.array(Xs, "f4"), R=np.array([D @ R0 for D in Ds], "f4"), R0=R0, H0=H0)
