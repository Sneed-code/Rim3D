"""Weight in everything that was made up by hand (docs/design/monster-making.md "Weight"). An act (acts*.py) is a row of poses, and a body that goes from one to
the next and stops dead at each looks like a machine. Here every part is led to those poses by a spring instead: it rounds the corners, comes in a little late
the further out it sits, swings past and settles. And on its way the body is borne by whatever feet are on the ground just then: it sinks between
steps, tips towards the side that has no foot under it and leans over the ones that carry.

  "weight": {"hz": 5, "damp": 0.5, "late": 0.02, "roll": 5, "pitch": 4, "sink": 0.05, "of": {"Belly": {"hz": 2.6, "damp": 0.3, "late": 0.05}}}      in rigs.json

hz, damp: the springs (a big body's are slower). late: seconds each joint comes after the one it hangs on. of: other numbers for bones named so.
roll, pitch: degrees it tips with nothing under one side or one end. sink: share of its height it drops when no foot carries.
calm: how much less of all three at a run (0.6).
The strike still lands when it did: a spring's own delay is taken off beforehand. Nothing here is drawn by the game: it is in the clips."""
import numpy as np
from scipy.spatial import cKDTree

from rig import Act

TAU = 2 * np.pi


def led(x, h, hz, damp, late=0.0, round_=False):
    """Each column of x, as a spring led by it goes."""
    x = np.asarray(x, float)
    n, pad = len(x), 0
    if not round_:
        pad = round(1.0 / h)
        s = 0.5 - 0.5 * np.cos(np.pi * (np.arange(pad) + 0.5) / pad)[:, None]
        half = pad // 2                                                    # it holds its last pose for a while before the way back
        x = np.concatenate([x, np.repeat(x[-1:], half, 0), x[-1] * (1 - s) + x[0] * s, np.repeat(x[:1], half, 0)])
    w, w0 = np.fft.rfftfreq(len(x), h)[:, None] * TAU, np.asarray(hz, float) * TAU
    H = w0 ** 2 / (w0 ** 2 - w ** 2 + 2j * damp * w0 * w) * np.exp(1j * w * (2 * np.asarray(damp) / w0 - late))
    return np.fft.irfft(np.fft.rfft(x, axis=0) * H, len(x), axis=0)[:n]


def quats(R):
    """(n, bones, 3, 3) to (n, bones, 4), without a jump from one moment to the next."""
    m = R
    q = np.stack([1 + m[..., 0, 0] + m[..., 1, 1] + m[..., 2, 2], 1 + m[..., 0, 0] - m[..., 1, 1] - m[..., 2, 2], 1 - m[..., 0, 0] + m[..., 1, 1] - m[..., 2, 2], 1 - m[..., 0, 0] - m[..., 1, 1] + m[..., 2, 2]], -1)
    big = q.argmax(-1)
    a, b, c = m[..., 2, 1], m[..., 0, 2], m[..., 1, 0]
    d, e, f = m[..., 1, 2], m[..., 2, 0], m[..., 0, 1]
    rows = np.stack([np.stack([q[..., 0], a - d, b - e, c - f], -1), np.stack([a - d, q[..., 1], c + f, b + e], -1), np.stack([b - e, c + f, q[..., 2], a + d], -1), np.stack([c - f, b + e, a + d, q[..., 3]], -1)], -2)
    out = np.take_along_axis(rows, big[..., None, None], -2)[..., 0, :]
    out /= np.linalg.norm(out, axis=-1, keepdims=True)
    turn = np.cumprod(np.concatenate([np.ones_like(out[:1, ..., 0]), np.where((out[1:] * out[:-1]).sum(-1) < 0, -1.0, 1.0)]), axis=0)
    return out * turn[..., None]


def turns(q):
    w, x, y, z = np.moveaxis(q / np.linalg.norm(q, axis=-1, keepdims=True), -1, 0)
    return np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1).reshape(*w.shape, 3, 3)


def rules(rig):
    """hz, damp and lateness of every bone, and last of the whole body."""
    own = rig.rules["weight"]
    slow = max(0.6, float(rig.P[:, 2].max())) ** -0.5
    out = []
    for i, n in enumerate(rig.names):
        k = max((k for k in own.get("of", {}) if n.startswith(k)), key=len, default=None)
        o = {**own, **(own["of"][k] if k else {})}
        deep, j = 0, i
        while rig.parent[j] >= 0:
            deep, j = deep + 1, rig.parent[j]
        out.append((o.get("hz", 5.0) * slow * 1.25, o.get("damp", 0.5), o.get("late", 0.02) * min(deep, 8)))
    out.append((own.get("hz", 5.0) * slow, own.get("damp", 0.5), 0.0))
    return np.array(out).T


def stuck(rig, acts):
    """What is stuck fast in a skin moves and turns with the skin round it, and with nothing else ("stuck": "Bit" in rigs.json: the skull in the tar's face).
    An act's `loose` (0 to 1) lets go of it, as when all of it melts."""
    begins = rig.rules.get("stuck")
    if not begins:
        return acts
    skin = np.unique(rig.d["F"][rig.d["slot"] == 0])
    tree, net = cKDTree(rig.P[skin]), np.array([n.startswith("Net") for n in rig.names])
    for i in (i for i, n in enumerate(rig.names) if n.startswith(begins)):
        own = rig.P[(rig.I[:, 0] == i) & (rig.W[:, 0] > 0.5)]
        own = own[:: max(1, len(own) // 80)]
        near = skin[tree.query(own)[1]]
        w = rig.W[near] * net[rig.I[near]]
        ok = w.sum(1) > 0.2
        own, near, w = own[ok], rig.I[near][ok], w[ok] / w[ok].sum(1, keepdims=True)
        mid = own.mean(0)
        for a in acts:
            went = own + (w[..., None] * a.T[near]).sum(1)
            u, _, v = np.linalg.svd((own - mid).T @ (went - went.mean(0)))
            R = v.T @ np.diag((1, 1, np.sign(np.linalg.det(v.T @ u.T)))) @ u.T
            T = went.mean(0) + R @ (rig.head[i] - mid) - rig.head[i]
            k = getattr(a, "loose", 0.0)
            if k > 0:
                q = quats(np.stack([R, a.R[i]])[:, None])[:, 0]
                R, T = turns(q[0] * (1 - k) + q[1] * k), T * (1 - k) + a.T[i] * k
            a.R[i], a.T[i] = R, T
    return acts


def heavy(rig, acts, h, round_=False):
    """The same acts, one every h seconds, by a body with weight."""
    if "weight" not in rig.rules or len(acts) < 8:
        return acts
    hz, damp, late = rules(rig)
    n, m = len(acts), len(rig.names)
    Q = quats(np.stack([np.concatenate([a.R, a.extra[0][None]]) for a in acts]))
    T = np.stack([np.concatenate([a.T, a.extra[1][None]]) for a in acts])
    wide = lambda v, k: np.repeat(v, k)
    q = led(Q.reshape(n, -1), h, wide(hz, 4), wide(damp, 4), wide(late, 4), round_).reshape(Q.shape)
    p = led(T.reshape(n, -1), h, wide(hz, 3), wide(damp, 3), wide(late, 3), round_).reshape(T.shape)
    if not round_:                                                         # it begins and ends just as it did
        t = np.arange(n) * h
        s = np.clip(np.minimum(t / 0.08, (t[-1] - t) / 0.16), 0, 1)
        s = (s * s * (3 - 2 * s))[:, None, None]
        q, p = Q * (1 - s) + q * s, T * (1 - s) + p * s
    if not rig.legs:                                                       # what lies on the ground isn't squeezed into it
        p = np.maximum(p, np.where(np.arange(3) == 2, T.min(0), -np.inf))
    R = turns(q)
    out = []
    for i, a in enumerate(acts):
        b = Act(rig)
        b.__dict__.update(a.__dict__)
        b.R, b.T, b.extra = R[i, :m], p[i, :m], (R[i, m], p[i, m])
        out.append(b)
    for leg in {k for a in acts for k in a.own}:                             # where a limb of its own goes: no corners, but it doesn't swing past what it hits
        has = np.array([i for i, a in enumerate(acts) if leg in a.own])
        near = has[np.abs(np.arange(n)[:, None] - has[None]).argmin(1)]
        own = [acts[i].own[leg] for i in near]
        much = np.array([acts[i].own[leg][0] if leg in acts[i].own else 0.0 for i in range(n)], float)[:, None]
        put = led(np.array([o[1] for o in own], float), h, 9 * hz[-1] / 5, 0.9, 0.0, round_)
        much = np.clip(led(much, h, 11 * hz[-1] / 5, 1.0, 0.0, round_), 0, 1)
        lie = turns(led(quats(np.array([o[2] for o in own], float)[:, None]).reshape(n, 4), h, 9 * hz[-1] / 5, 0.9, 0.0, round_).reshape(n, 1, 4))[:, 0] if own[0][2] is not None and np.shape(own[0][2]) == (3, 3) else None
        for i in range(n):
            if leg in acts[i].own:
                o = acts[i].own[leg]
                out[i].own = {**out[i].own, leg: (float(much[i, 0]), put[i], o[2] if lie is None else lie[i], *o[3:])}
    return stuck(rig, out)


def borne(rig, stands, feet, h, fast=0.0):
    """How the feet that are down carry it, one round of steps: [(ahead, left, up, pitch, roll)]. stands: (n, legs), feet: (n, legs, 3) in its own space."""
    own = rig.rules["weight"]
    on = led(np.asarray(stands, float), h, 9.0, 0.9, 0.0, True)
    on = np.clip(on, 0, 1)
    c = rig.rules.get("middle", [0, 0, 0])
    x, y = feet[..., 0] - c[0], feet[..., 1] - feet[..., 1].mean()
    all_ = on.sum(1) + 0.5
    left, ahead = (on * x).sum(1) / all_ / np.abs(x).mean(), -(on * y).sum(1) / all_ / np.abs(y).mean()
    left, ahead = left - left.mean(), ahead - ahead.mean()
    gone = on.mean(1).max() - on.mean(1)
    tall = float(rig.P[:, 2].max())
    v = np.stack([0.03 * tall * ahead, 0.04 * tall * left, -own.get("sink", 0.05) * tall * (gone - gone.mean()), own.get("pitch", 4.0) * ahead, -own.get("roll", 5.0) * left], 1)
    v *= 1 - own.get("calm", 0.6) * fast                                                    # at a run nothing has the time to tip far
    return led(v, h, own.get("hz", 5.0) * max(0.6, tall) ** -0.5 * 0.9, 0.5, 0.0, True)
