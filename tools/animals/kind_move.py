"""Movements by rule for kind.py: birds and lizards that walk on planted feet, look about, eat, rest and fall. Four-legged mammals
carry another animal's clips instead (kind_rig.carried)."""
import numpy as np

from kind_kit import ease
from kind_rig import Clip, between, reach, skin, step, turn

V3 = np.array
X, Y, Z = V3([1.0, 0, 0]), V3([0, 1.0, 0]), V3([0, 0, 1.0])  # Turning about +X by a plus dips what lies ahead; +Z swings it to its left.
SIDES = ((".L", 1), (".R", -1))


def keys(t, *kv):
    """Smooth course through (time, value) pairs."""
    k = V3([a for a, _ in kv], float)
    v = V3([b for _, b in kv], float)
    i = np.clip(np.searchsorted(k, t, side="right") - 1, 0, len(k) - 2)
    u = np.clip((t - k[i]) / (k[i + 1] - k[i]), 0, 1)
    return v[i] + (v[i + 1] - v[i]) * u * u * (3 - 2 * u)


def settle(c, V, W, only=None, floor=0.0, give=0.0):
    """Lets the body down, or lifts it, so that its lowest place lies on the ground, in the frames of `only` (0..1 weight)."""
    P = c.places()
    low = np.array([skin(c, V, W, f, P)[:, 2].min() for f in range(c.n)])
    d = floor - give - low
    if only is None:
        d = np.maximum(d, 0)
    else:
        d = d * only + np.maximum(d, 0) * (1 - only)
    k = np.ones(3) / 3
    d = np.convolve(np.pad(d, 1, mode="edge"), k, "valid")
    c.T[:, 2] += d
    return c


# ---- Birds ---------------------------------------------------------------------------------------------------------------

def bird_feet(c, goals, pitch=None, curl=None, splay=None):
    """goals: side -> (frames,3) of the toe base; pitch: side -> how far the foot tips toes-down."""
    sk = c.sk
    for s, _ in SIDES:
        reach(c, ("shin" + s, "foot" + s, "paw" + s), goals[s], pole=(0, 1, 0.15))
        i = [sk.at[b + s] for b in ("paw", "toeA", "toeAtip", "toeB", "toeC")]
        M = np.tile(np.eye(3), (c.n, 1, 1)) if pitch is None else turn(X, pitch[s])
        for k in i:
            c.R[:, k] = M
        if curl is not None:
            for k in i[1:]:
                c.R[:, k] = turn(X, curl[s]) @ c.R[:, k]
            c.R[:, i[2]] = turn(X, curl[s] * 0.8) @ c.R[:, i[2]]


def stood(sk, c):
    return {s: np.tile(sk.J[sk.at["paw" + s]], (c.n, 1)) for s, _ in SIDES}


def bird_gait(sk, seconds, stride, duty, lift, bob, sway=0.01, roll=3.0, lean=0.0, neck=0.0, thrust=0.0, narrow=0.6, wings=0.0, fps=30):
    """A walk or run on the spot: the ground goes by at stride / (duty x seconds)."""
    n = int(round(seconds * fps)) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    toe = np.linalg.norm(sk.J[sk.at["toeA.L"]] - sk.J[sk.at["paw.L"]]) + 1.9 * np.linalg.norm(sk.J[sk.at["toeAtip.L"]] - sk.J[sk.at["toeA.L"]])
    goals, pitch, curl = {}, {}, {}
    for s, m in SIDES:
        a, up, k = step(t + (0 if m > 0 else 0.5), duty, stride, lift)
        tip = keys(k, (0, 0), (0.22, 62), (0.62, 20), (0.86, -16), (1.0, 0))
        g = np.tile(sk.J[sk.at["paw" + s]], (n, 1))
        g[:, 0] *= narrow
        g[:, 1] -= a
        g[:, 2] += up + np.maximum(toe * np.sin(np.radians(np.maximum(tip, 0))) * 0.92, 0)
        goals[s], pitch[s] = g, tip
        curl[s] = keys(k, (0, 0), (0.25, 10), (0.55, 34), (0.85, 0), (1.0, 0))
    w = 2 * np.pi * t
    # The body is lowest as both feet are down, and leans over the foot that carries it.
    mid = duty / 2
    c.T[:, 2] = -bob * np.cos(2 * (w - 2 * np.pi * mid) + np.pi) - bob * 0.6
    c.T[:, 0] = sway * np.cos(w - 2 * np.pi * mid)
    c.add("cog", turn(Y, -roll * np.cos(w - 2 * np.pi * mid)) @ turn(X, lean + 1.2 * np.sin(2 * w)) @ turn(Z, 2.5 * np.sin(w - 2 * np.pi * mid)))
    c.add("tail", turn(X, 2.5 * np.sin(2 * w)) @ turn(Z, -4 * np.sin(w)))
    # The head keeps still while the body rolls and nods under it.
    c.add("neck01", turn(Y, roll * 0.8 * np.cos(w - 2 * np.pi * mid)) @ turn(X, -lean * 0.4 + neck * np.sin(2 * w)))
    c.add("neck03", turn(X, -lean * 0.4 - 1.3 * neck * np.sin(2 * w)))
    c.add("head", turn(X, -lean * 0.2 + 0.3 * neck * np.sin(2 * w)))
    if thrust:
        P = c.places()
        h = sk.at["head"]
        q = np.mod(2 * t + 0.1, 1.0)
        go = np.where(q < 0.62, 0.5 - q / 0.62, -0.5 + ease(0, 1, (q - 0.62) / 0.38)) * thrust
        goal = np.tile(P[:, h].mean(0), (n, 1))
        goal[:, 1] -= go
        reach(c, ("neck01", "neck03", "head"), goal)
        c.R[:, sk.at["neck02"]] = c.R[:, sk.at["neck01"]]
        c.R[:, sk.at["neck04"]] = c.R[:, sk.at["neck03"]]
        for b in ("head", "jaw"):
            c.R[:, sk.at[b]] = turn(X, 3 * np.sin(2 * w))
    if wings:
        for s, m in SIDES:
            c.add("wing" + s, turn(Y, -m * wings * (0.6 + 0.4 * np.sin(2 * w))))
    # The hidden thigh swings a little with the leg.
    for s, m in SIDES:
        c.add("thigh" + s, turn(X, (goals[s][:, 1] - sk.J[sk.at["paw" + s]][1]) / max(stride, 1e-6) * 26))
    bird_feet(c, goals, pitch, curl)
    c.speed = stride / (duty * seconds)
    return c


def bird_stand(sk, seconds, fps=30, look=True, seed=1, tall=1.0):
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    w = 2 * np.pi * t
    k = max(1, round(seconds / 3))
    c.T[:, 2] = 0.004 * tall * np.sin(k * w)
    c.add("spine", turn(X, 0.5 * np.sin(k * w)))
    c.add("tail", turn(X, 1.5 * np.sin(k * w + 1)) @ turn(Z, 2 * np.sin(w)))
    if look:
        # Birds look in quick turns with long stops.
        yaw = keys(t, (0, 0), (0.10, 0), (0.13, 28), (0.30, 26), (0.335, -8), (0.47, -8), (0.50, -36), (0.68, -34), (0.72, 10), (0.88, 10), (0.92, 0), (1, 0))
        rol = keys(t, (0, 0), (0.13, 0), (0.17, 9), (0.29, 9), (0.33, 0), (0.52, 0), (0.56, -11), (0.67, -11), (0.72, 0), (1, 0))
        nod = keys(t, (0, 0), (0.47, 0), (0.5, 8), (0.68, 8), (0.72, -5), (0.88, -5), (0.93, 0), (1, 0))
        c.add("neck02", turn(Z, yaw * 0.25))
        c.add("neck04", turn(Z, yaw * 0.25))
        c.add("head", turn(Z, yaw * 0.5) @ turn(Y, rol) @ turn(X, nod))
    bird_feet(c, stood(sk, c))
    return c


def bird_eat(sk, seconds, down, fps=30, pecks=3, drink=False, bow=33):
    """The head goes to the ground in front of the feet and pecks. `down`: where the bill's root comes, (y, z)."""
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    a = keys(t, (0, 0), (0.16, 1), (0.80, 1), (0.97, 0), (1, 0))
    h = sk.at["head"]
    dip = np.zeros(n)
    for i in range(pecks):
        m = 0.22 + 0.55 * i / max(1, pecks - 1)
        dip += np.exp(-((t - m) / 0.022) ** 2)
    c.add("cog", turn(X, a * bow))
    c.T[:, 2] -= a * 0.03
    head0 = sk.J[h]
    goal = head0 * (1 - a[:, None]) + V3([0, down[0], down[1]]) * a[:, None]
    up = (1 - dip) * a * (0.16 if not drink else 0.05) * head0[2] * 0.5
    goal[:, 2] += up
    goal[:, 1] += 0.4 * up
    goal[:, 0] += a * 0.02 * head0[2] * np.sin(9 * t)
    if drink:
        r = keys(t, (0, 0), (0.42, 0), (0.50, 1), (0.60, 1), (0.68, 0), (1, 0))
        goal = goal * (1 - r[:, None]) + (head0 + V3([0, -0.02, 0.0])) * r[:, None]
    else:
        r = 0 * t
    reach(c, ("neck01", "neck03", "head"), goal)
    c.R[:, sk.at["neck02"]] = c.R[:, sk.at["neck01"]]
    c.R[:, sk.at["neck04"]] = c.R[:, sk.at["neck03"]]
    face = turn(X, a * (1 - r) * (52 + 14 * dip) - 28 * r)
    c.R[:, h] = face
    c.R[:, sk.at["jaw"]] = turn(X, (6 + 9 * np.abs(np.sin(26 * t))) * a * dip) @ face
    bird_feet(c, stood(sk, c))
    return c


def bird_sit(sk, seconds, drop, a, fps=30, sleep=False, back=0.0):
    """Sits on its shanks. a: function of 0..1 time, how far down it is."""
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    a = a(t) if callable(a) else np.full(n, float(a))
    c.T[:, 2] = -drop * a + 0.003 * np.sin(2 * np.pi * t * max(1, round(seconds / 3.5))) * (a > 0.98)
    c.T[:, 1] = back * a
    c.add("cog", turn(X, 9 * np.sin(np.pi * np.clip(a, 0, 1))))
    if sleep:
        c.add("neck01", turn(X, -18 * a))
        c.add("neck03", turn(X, 26 * a))
        c.add("head", turn(X, 14 * a) @ turn(Z, 6 * a))
    bird_feet(c, stood(sk, c), {s: 0 * t for s, _ in SIDES}, {s: 0 * t for s, _ in SIDES})
    return c


def bird_attack(sk, kick, fps=30, seconds=0.95):
    """kick > 0: jumps and strikes with both feet, claws first (cassowary); else a hard peck."""
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    if kick:
        up = keys(t, (0, 0), (0.18, -0.35), (0.42, 1), (0.52, 1), (0.74, -0.25), (1, 0))
        c.T[:, 2] = kick * up
        c.T[:, 1] = -0.5 * kick * keys(t, (0, 0), (0.45, 1), (0.8, 0.3), (1, 0))
        c.add("cog", turn(X, keys(t, (0, 0), (0.18, 10), (0.45, -24), (0.75, 6), (1, 0))))
        c.add("neck01", turn(X, keys(t, (0, 0), (0.18, -8), (0.45, 16), (0.75, -4), (1, 0))))
        g, p, q = {}, {}, {}
        for s, m in SIDES:
            d = 0.05 if m < 0 else 0
            a = keys(t, (0, 0), (0.22 + d, 0), (0.44 + d, 1), (0.70, 0), (1, 0))
            g[s] = np.tile(sk.J[sk.at["paw" + s]], (n, 1))
            g[s][:, 2] += a * kick * 2.3
            g[s][:, 1] -= a * kick * 2.0
            p[s] = -72 * keys(t, (0, 0), (0.22 + d, 0), (0.42 + d, 1), (0.52, 1), (0.68, 0), (1, 0))
            q[s] = 0 * t
        bird_feet(c, g, p, q)
    else:
        a = keys(t, (0, 0), (0.22, -0.35), (0.40, 1), (0.52, 0.9), (0.85, 0), (1, 0))
        c.add("cog", turn(X, 22 * a))
        c.T[:, 1] = -0.03 * a
        c.add("neck01", turn(X, 34 * a))
        c.add("neck03", turn(X, 18 * a))
        c.add("head", turn(X, -42 * a))
        c.add("jaw", turn(X, 16 * keys(t, (0, 0), (0.28, 1), (0.40, 0), (1, 0))))
        for s, m in SIDES:
            c.add("wing" + s, turn(Y, -m * 32 * np.maximum(a, 0)))
        bird_feet(c, stood(sk, c))
    return c


def bird_hit(sk, fps=30, seconds=0.6):
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    a = keys(t, (0, 0), (0.18, 1), (1, 0))
    c.add("cog", turn(X, -7 * a) @ turn(Y, 6 * a))
    c.T[:, 2] = -0.05 * a * sk.J[sk.at["cog"]][2]
    c.add("neck01", turn(X, -14 * a) @ turn(Z, 12 * a))
    c.add("head", turn(X, 12 * a))
    c.add("jaw", turn(X, 14 * a))
    for s, m in SIDES:
        c.add("wing" + s, turn(Y, -m * 25 * a))
    bird_feet(c, stood(sk, c))
    return c


def bird_die(sk, V, W, fps=30, seconds=1.5):
    """Its legs give, it goes over on its side, the neck follows and lies on the ground, the feet draw up."""
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    over = keys(t, (0, 0), (0.12, 4), (0.55, 84), (0.63, 80), (0.72, 84), (1, 84))
    h = sk.J[sk.at["cog"]][2]
    c.add("cog", turn(Y, over) @ turn(X, keys(t, (0, 0), (0.2, 8), (0.6, 0), (1, 0))))
    c.T[:, 2] = -keys(t, (0, 0), (0.2, 0.30), (0.55, 0.72), (1, 0.72)) * h
    lay = keys(t, (0, 0), (0.45, -0.35), (0.72, 1), (0.8, 0.93), (1, 1))
    c.add("neck01", turn(Y, 7 * lay) @ turn(Z, -14 * lay))
    c.add("neck03", turn(Y, 7 * lay) @ turn(Z, 30 * lay))
    c.add("head", turn(Y, 4 * lay))
    c.add("jaw", turn(Z, 9 * keys(t, (0, 0), (0.4, 1), (1, 0.7))))
    for s, m in SIDES:
        f = keys(t, (0, 0), (0.35, 0.7), (0.7, 0.75 if m > 0 else 0.35), (1, 0.85 if m > 0 else 0.55))
        a = turn(Y, 84)[...]
        ax = a @ X
        c.add("thigh" + s, turn(ax, 8 * f))
        c.add("shin" + s, turn(ax, -30 * f))
        c.add("foot" + s, turn(ax, 48 * f))
        c.add("paw" + s, turn(ax, 34 * f))
        c.add("toeA" + s, turn(ax, 30 * f))
        c.add("wing" + s, turn(a @ Y, -m * 7 * f))
    return settle(c, V, W, only=ease(0.25, 0.6, t), give=0.006 * h)


def bird_clips(sk, V, W, walk, run, down, sit, kick=0.0, tall=1.0, sit_back=0.0, bow=33):
    lie = lambda t: keys(t, (0, 0), (0.55, 0.75), (0.85, 1), (1, 1))
    rise = lambda t: 1 - keys(t, (0, 0), (0.2, 0.12), (0.8, 1), (1, 1))
    c = {"Idle": bird_stand(sk, 8.0, tall=tall), "Walk": bird_gait(sk, **walk), "Gallop": bird_gait(sk, **run),
         "Eating": bird_eat(sk, 4.2, down, bow=bow), "Drink": bird_eat(sk, 4.0, down, pecks=2, drink=True, bow=bow), "Attack": bird_attack(sk, kick),
         "Hit": bird_hit(sk), "Death": bird_die(sk, V, W), "Rest": bird_sit(sk, 5.0, sit, 1.0, back=sit_back), "Sleep": bird_sit(sk, 7.0, sit, 1.0, sleep=True, back=sit_back),
         "LieDown": bird_sit(sk, 1.6, sit, lie, back=sit_back), "WakeUp": bird_sit(sk, 1.3, sit, rise, back=sit_back)}
    return c


# ---- Lizards -------------------------------------------------------------------------------------------------------------

LIMBS = (("upperarm", "forearm", "hand", 0.5), ("thigh", "shin", "foot", 0.0))


def lizard_feet(c, goals, pitch=None, yaw=None):
    sk = c.sk
    for up, lo, end, _ in LIMBS:
        for s, m in SIDES:
            reach(c, (up + s, lo + s, end + s), goals[end + s])
            M = np.tile(np.eye(3), (c.n, 1, 1))
            if yaw is not None:
                M = turn(Z, yaw[end + s]) @ M
            if pitch is not None:
                M = M @ turn(X, pitch[end + s])
            c.R[:, sk.at[end + s]] = M


def lizard_stood(c):
    return {e + s: np.tile(c.sk.J[c.sk.at[e + s]], (c.n, 1)) for _, _, e, _ in LIMBS for s, _ in SIDES}


def _tail(c, w, size, wave=0.9, lift=0.0):
    sk = c.sk
    T = [n for n in sk.names if n.startswith("tail")]
    for i, n in enumerate(T):
        for b in T[i:]:
            c.R[:, sk.at[b]] = turn(Z, size * np.sin(w - wave * (i + 1))) @ c.R[:, sk.at[b]]
    if lift:
        c.add("tail01", turn(X, lift))


def lizard_gait(sk, seconds, stride, duty, lift, bend, high=0.0, roll=2.0, fps=30, tail=7.0, toes=(0.048, 0.098)):
    """The sprawling walk: a front foot with the other side's hind foot, the back bending from side to side to lengthen the step."""
    n = int(round(seconds * fps)) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    w = 2 * np.pi * t
    m0 = 2 * np.pi * duty / 2
    # Left hind steps out as the body bends open on the left.
    s_ = np.cos(w)
    c.T[:, 2] = high + 0.004 * np.cos(2 * (w - m0))
    c.add("cog", turn(Y, roll * np.sin(w)))
    c.add("pelvis", turn(Z, -bend * s_))
    c.add("spine01", turn(Z, -bend * 0.5 * s_))
    c.add("spine02", turn(Z, bend * 0.7 * s_))
    c.add("spine03", turn(Z, bend * 0.8 * s_))
    c.add("neck", turn(Z, -bend * 0.6 * s_))
    c.add("head", turn(Z, -bend * 0.4 * s_) @ turn(X, 1.5 * np.sin(2 * w)))
    c.add("tail01", turn(Z, bend * 0.9 * s_))
    _tail(c, w + 0.6, tail)
    goals, pitch, yaw = {}, {}, {}
    for up, lo, e, ph in LIMBS:
        for s, m in SIDES:
            a, u, k = step(t + (0 if m > 0 else 0.5) + ph, duty, stride, lift)
            tip = keys(k, (0, 0), (0.25, 48), (0.7, 8), (0.9, -10), (1, 0))
            g = np.tile(sk.J[sk.at[e + s]], (n, 1))
            g[:, 1] -= a
            g[:, 0] -= m * 0.18 * (np.abs(a) ** 2) / stride
            g[:, 2] += u + toes[0 if e == "hand" else 1] * np.sin(np.radians(np.maximum(tip, 0)))
            goals[e + s], pitch[e + s] = g, tip
            yaw[e + s] = m * keys(k, (0, 0), (0.4, -14), (1, 0))
    lizard_feet(c, goals, pitch, yaw)
    c.speed = stride / (duty * seconds)
    return c


def lizard_still(sk, seconds, down=0.0, fps=30, look=True, sleep=False, basking=0.0):
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    w = 2 * np.pi * t
    b = max(1, round(seconds / 2.8))
    c.T[:, 2] = -down + 0.0018 * np.sin(b * w)
    c.add("spine03", turn(X, -basking + 0.4 * np.sin(b * w)))
    if down:
        # The throat's flap stays off the ground: the neck is held up.
        c.add("neck", turn(X, -(16 if not sleep else 12)))
        c.add("head", turn(X, 14 if not sleep else 16))
    if look:
        yaw = keys(t, (0, 0), (0.12, 0), (0.17, 22), (0.40, 20), (0.46, -6), (0.60, -6), (0.65, -26), (0.85, -24), (0.93, 0), (1, 0))
        # A few quick nods, as they do to one another.
        nod = keys(t, (0, 0), (0.46, 0), (0.60, 1), (0.61, 1), (0.70, 0), (1, 0)) * np.sin(b * 2 * w) * 7
        c.add("neck", turn(Z, yaw * 0.4) @ turn(X, nod * 0.5))
        c.add("head", turn(Z, yaw * 0.6) @ turn(X, nod))
        c.add("jaw", turn(X, 1.5 * np.maximum(np.sin(b * w), 0)))
    _tail(c, w, 2.0)
    lizard_feet(c, lizard_stood(c))
    return c


def lizard_eat(sk, seconds, dip, fps=30, bites=3):
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    a = keys(t, (0, 0), (0.18, 1), (0.82, 1), (1, 0))
    b = sum(np.exp(-((t - 0.26 - 0.5 * i / max(1, bites - 1)) / 0.03) ** 2) for i in range(bites))
    chew = np.clip(np.sin(2 * np.pi * t * seconds * 2.2), 0, 1) * a
    c.T[:, 2] = 0.10 * dip * a
    c.T[:, 1] = -0.2 * dip * a
    c.add("spine03", turn(X, 4 * a))
    c.add("neck", turn(X, a * (2 + 5 * b)))
    c.add("head", turn(X, a * (26 + 9 * b)) @ turn(Z, 9 * a * np.sin(11 * t)))
    c.add("jaw", turn(X, 16 * np.clip(b, 0, 1) * a + 7 * chew * (1 - np.clip(b, 0, 1))))
    _tail(c, 2 * np.pi * t, 2.0)
    lizard_feet(c, lizard_stood(c))
    return c


def lizard_attack(sk, fps=30, seconds=0.8):
    """A lunge with open jaws and a whip of the tail."""
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    a = keys(t, (0, 0), (0.25, -0.5), (0.45, 1), (0.6, 0.9), (1, 0))
    c.T[:, 1] = -0.07 * a
    c.T[:, 2] = 0.02 * np.abs(a)
    c.add("spine03", turn(X, -8 * a))
    c.add("neck", turn(X, -10 * a))
    c.add("head", turn(X, 8 * a))
    c.add("jaw", turn(X, keys(t, (0, 0), (0.25, 14), (0.42, 30), (0.5, 0), (1, 0))))
    k = keys(t, (0, 0), (0.3, -1), (0.55, 1), (1, 0))
    for i, b in enumerate([q for q in sk.names if q.startswith("tail")][:5]):
        c.add(b, turn(Z, 13 * np.roll(k, i)))
    lizard_feet(c, lizard_stood(c))
    return c


def lizard_hit(sk, fps=30, seconds=0.5):
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    a = keys(t, (0, 0), (0.2, 1), (1, 0))
    c.T[:, 2] = -0.004 * a
    c.add("spine01", turn(Z, 7 * a))
    c.add("spine03", turn(Z, 10 * a))
    c.add("neck", turn(Z, 12 * a))
    c.add("jaw", turn(X, 18 * a))
    c.add("tail01", turn(Z, -18 * a))
    lizard_feet(c, lizard_stood(c))
    return c


def lizard_die(sk, V, W, fps=30, seconds=1.6):
    """Rolls over on its back and goes limp."""
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    over = keys(t, (0, 0), (0.15, -12), (0.62, 158), (0.72, 150), (1, 152))
    wr = keys(t, (0, 0), (0.25, 1), (0.45, -0.8), (0.65, 0.5), (0.85, 0), (1, 0))
    c.add("cog", turn(Y, over))
    c.add("spine02", turn(Z, 14 * wr))
    c.add("neck", turn(Z, 16 * wr) @ turn(Y, -20 * ease(0.5, 0.9, t)))
    c.add("tail02", turn(Z, -20 * wr))
    c.add("tail04", turn(Z, 22 * wr + 16 * ease(0.4, 1, t)))
    f = ease(0.45, 1.0, t)
    for up, lo, e, _ in LIMBS:
        for s, m in SIDES:
            ax = turn(Y, 152) @ Y
            c.add(up + s, turn(ax, m * (30 * f + 12 * wr)))
            c.add(lo + s, turn(ax, m * 34 * f))
            c.add(e + s, turn(ax, m * 30 * f))
    return settle(c, V, W, only=np.ones(n), give=0.002)


def lizard_clips(sk, V, W, walk, run, belly):
    c = {"Idle": lizard_still(sk, 8.0), "Walk": lizard_gait(sk, **walk), "Gallop": lizard_gait(sk, **run), "Eating": lizard_eat(sk, 4.0, belly),
         "Attack": lizard_attack(sk), "Hit": lizard_hit(sk), "Death": lizard_die(sk, V, W), "Rest": lizard_still(sk, 7.0, belly, basking=4.0), "Sleep": lizard_still(sk, 6.0, belly, look=False, sleep=True)}
    return c


# ---- Small climbers and runners (squirrels) ------------------------------------------------------------------------------

PAWS = (("upperarm", "forearm", "hand", "frontpaw"), ("thigh", "shin", "foot", "hindpaw"))


def small_feet(c, goals, pitch=None):
    sk = c.sk
    for up, lo, end, paw in PAWS:
        for s, _ in SIDES:
            reach(c, (up + s, lo + s, end + s), goals[end + s])
            M = np.tile(np.eye(3), (c.n, 1, 1)) if pitch is None or end + s not in pitch else turn(X, pitch[end + s])
            c.R[:, sk.at[end + s]] = M
            c.R[:, sk.at[paw + s]] = M


def small_stood(c):
    return {e + s: np.tile(c.sk.J[c.sk.at[e + s]], (c.n, 1)) for _, _, e, _ in PAWS for s, _ in SIDES}


def tail_sway(c, w, size, wave=0.7, up=0.0, axis=Z):
    for i in range(1, 6):
        for k in range(i, 6):
            b = c.sk.at["tail%02d" % k]
            c.R[:, b] = turn(axis, size * np.sin(w - wave * i) + up) @ c.R[:, b]


def small_gait(sk, seconds, stride, duty, lift, phases, arch=0.0, hop=0.0, fps=30, pitch=0.0, level=0.0):
    """phases: when each foot lands, (front left, front right, hind left, hind right). arch: how far the back bends and stretches."""
    n = int(round(seconds * fps)) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    w = 2 * np.pi * t
    a = np.cos(w - 2 * np.pi * (phases[2] - 0.05))
    c.T[:, 2] = hop * (0.5 - 0.5 * np.cos(2 * np.pi * (t - (phases[0] + duty)))) if hop else 0.002 * np.cos(2 * w)
    c.add("cog", turn(X, pitch * np.sin(w - 2 * np.pi * phases[0])))
    c.add("pelvis", turn(X, -arch * a))
    c.add("spine02", turn(X, arch * 0.6 * a))
    c.add("spine03", turn(X, arch * 0.6 * a))
    c.add("neck01", turn(X, -arch * 0.7 * a + level))
    c.add("head", turn(X, -arch * 0.45 * a - level * 0.5))
    if not hop:
        c.add("spine03", turn(Z, 3 * np.sin(w)))
        c.add("pelvis", turn(Z, -3 * np.sin(w)))
    goals, pit = {}, {}
    for (up, lo, e, paw), k0 in zip(PAWS, (0, 2)):
        foot = np.linalg.norm(sk.J[sk.at[paw + ".L"]] - sk.J[sk.at[e + ".L"]]) * 1.6
        for s, m in SIDES:
            y, u, k = step(t - phases[k0 + (0 if m > 0 else 1)], duty, stride, lift)
            tip = keys(k, (0, 0), (0.22, 55), (0.65, 20), (0.92, -8), (1, 0))
            g = np.tile(sk.J[sk.at[e + s]], (n, 1))
            g[:, 1] -= y
            g[:, 2] += u + foot * np.sin(np.radians(np.maximum(tip, 0)))
            goals[e + s], pit[e + s] = g, tip
    small_feet(c, goals, pit)
    c.speed = stride / (duty * seconds)
    return c


def small_pose(sk, seconds, sit=0.0, fps=30, look=1.0, eat=False, crouch=0.0, sleep=False, into=None):
    """Standing on all fours (sit 0) to sitting up on its haunches (sit 1), hands to the mouth when it eats."""
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    w = 2 * np.pi * t
    a = np.full(n, float(sit)) if into is None else into(t) * sit
    b = max(1, round(seconds / 1.1))
    size = sk.J[sk.at["cog"]][2]
    c.T[:, 2] = 0.006 * size * np.sin(b * w) - crouch * size - 0.10 * size * a
    c.T[:, 1] = 0.28 * size * a
    c.add("cog", turn(X, -44 * a))
    c.add("spine02", turn(X, -9 * a))
    c.add("spine03", turn(X, 14 * a + 0.8 * np.sin(b * w)))
    c.add("neck01", turn(X, 16 * a))
    c.add("neck02", turn(X, 10 * a))
    c.add("head", turn(X, 16 * a))
    c.add("tail01", turn(X, 40 * a))
    if sleep:
        c.add("neck01", turn(X, 26))
        c.add("head", turn(X, 14))
        tail_sway(c, 0 * w, 0, up=-9, axis=X)
    if look:
        yaw = look * keys(t, (0, 0), (0.08, 0), (0.105, 24), (0.27, 24), (0.295, -4), (0.44, -4), (0.465, -30), (0.62, -28), (0.645, 8), (0.86, 8), (0.90, 0), (1, 0))
        c.add("neck02", turn(Z, yaw * 0.35))
        c.add("head", turn(Z, yaw * 0.65) @ turn(X, look * 4 * np.sin(3 * w)))
        for s, m in SIDES:
            c.add("ear" + s, turn(Z, m * 12 * np.maximum(np.sin(2 * w + m), 0.7) - 8.4 * m))
    fl = np.exp(-((t - 0.3) / 0.02) ** 2) + np.exp(-((t - 0.36) / 0.02) ** 2) + np.exp(-((t - 0.75) / 0.02) ** 2)
    tail_sway(c, 2 * w, 1.5, up=0 if sleep else -7 * fl, axis=X)
    tail_sway(c, w, 2.0)
    goals = small_stood(c)
    P = c.places()
    nib = np.sin(2 * np.pi * t * seconds * 5.5)
    for s, m in SIDES:
        k = sk.at["hand" + s]
        mouth = P[:, sk.at["jaw"]] + np.einsum("fab,b->fa", c.R[:, sk.at["head"]], V3([m * 0.045, -0.24, -0.10]) * size)
        up = mouth if eat else P[:, sk.at["spine03"]] + np.einsum("fab,b->fa", c.R[:, sk.at["spine03"]], V3([m * 0.17, -0.42, -0.32]) * size)
        up = up + (nib * 0.012 * size)[:, None] * Z * (1 if eat else 0)
        g = goals["hand" + s] * (1 - a[:, None]) + up * a[:, None]
        g[:, 2] += 0.25 * size * np.sin(np.pi * np.clip(a, 0, 1))
        goals["hand" + s] = g
    small_feet(c, goals, {"hand" + s: 55 * a for s, _ in SIDES})
    if eat:
        for s, m in SIDES:
            M = turn(Z, -m * 38 * a)
            for b_ in ("hand", "frontpaw"):
                c.R[:, sk.at[b_ + s]] = M @ c.R[:, sk.at[b_ + s]]
        c.add("jaw", turn(X, (3 + 3 * nib) * a))
    return c


def small_die(sk, V, W, fps=30, seconds=1.2):
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    over = keys(t, (0, 0), (0.15, -4), (0.55, 86), (0.64, 81), (1, 84))
    c.add("cog", turn(Y, over))
    f = ease(0.3, 0.9, t)
    c.add("neck01", turn(Z, 10 * f))
    c.add("head", turn(Y, 5 * f) @ turn(Z, 6 * f))
    for k, a in (("tail01", 26), ("tail02", 20), ("tail03", 12)):
        c.add(k, turn(turn(Y, 84) @ X, a * f))
    ax = turn(Y, 84) @ X
    for s, m in SIDES:
        c.add("upperarm" + s, turn(ax, (18 if m > 0 else -10) * f))
        c.add("forearm" + s, turn(ax, -24 * f))
        c.add("thigh" + s, turn(ax, (10 if m > 0 else 22) * f))
        c.add("shin" + s, turn(ax, 18 * f))
    h = sk.J[sk.at["cog"]][2]
    k = W[:, [sk.at[b + s] for q in PAWS for b in q[1:] for s, _ in SIDES]].sum(1) < 0.2
    settle(c, V[k], W[k], only=ease(0.2, 0.55, t), give=0.01 * h)
    # The legs come to lie on the ground, not in it.
    for up, lo, e, paw in PAWS:
        for s, _ in SIDES:
            g = c.places()[:, sk.at[e + s]]
            g[:, 2] = np.maximum(g[:, 2], (0.05 + 0.05 * ease(0.2, 0.6, t)) * h)
            reach(c, (up + s, lo + s, e + s), g)
            lay_flat(c, e + s, paw + s, 0.05 * h)
    return c


def lay_flat(c, a, b, floor):
    """Turns bone a (and what hangs from it) up until b is no lower than `floor`."""
    sk = c.sk
    P = c.places()
    v = P[:, sk.at[b]] - P[:, sk.at[a]]
    l = np.linalg.norm(v, axis=1)
    want = np.maximum(v[:, 2], np.clip(floor - P[:, sk.at[a], 2], -l * 0.98, l * 0.98))
    flat = v * V3([1, 1, 0])
    flat = flat / np.maximum(np.linalg.norm(flat, axis=1), 1e-9)[:, None]
    to = flat * np.sqrt(np.maximum(l ** 2 - want ** 2, 0))[:, None] + want[:, None] * Z
    M = between(v, to)
    for n in (a, b):
        c.R[:, sk.at[n]] = M @ c.R[:, sk.at[n]]


def lay_tail(c, floor, a=None):
    """The tail hangs to the ground and lies along it. a: how much of that, 0..1 over the clip."""
    sk = c.sk
    for i in range(1, 5):
        k, n = sk.at["tail%02d" % i], sk.at["tail%02d" % (i + 1)]
        P = c.places()
        v = P[:, n] - P[:, k]
        l = np.linalg.norm(v, axis=1)
        want = np.clip(floor - P[:, k, 2], -0.80 * l, 0.6 * l)
        want = want if a is None else v[:, 2] * (1 - a) + want * a
        flat = v * V3([1, 1, 0])
        flat = flat / np.maximum(np.linalg.norm(flat, axis=1), 1e-9)[:, None]
        M = between(v, flat * np.sqrt(np.maximum(l ** 2 - want ** 2, 0))[:, None] + want[:, None] * Z)
        for j in range(i, 6):
            b = sk.at["tail%02d" % j]
            c.R[:, b] = M @ c.R[:, b]


def small_act(sk, kind, fps=30, far=0.45):
    seconds = {"Attack": 0.55, "Hit": 0.45}[kind]
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    h = sk.J[sk.at["cog"]][2]
    if kind == "Attack":
        a = keys(t, (0, 0), (0.25, -0.5), (0.48, 1), (0.6, 0.8), (1, 0))
        c.T[:, 1] = -far * h * a
        c.add("cog", turn(X, -6 * a))
        c.add("neck01", turn(X, 14 * a))
        c.add("head", turn(X, -12 * a))
        c.add("jaw", turn(X, keys(t, (0, 0), (0.3, 26), (0.5, 0), (1, 0))))
    else:
        a = keys(t, (0, 0), (0.22, 1), (1, 0))
        c.T[:, 2] = -0.12 * h * a
        c.add("spine03", turn(Z, 12 * a))
        c.add("head", turn(Z, 14 * a) @ turn(X, -8 * a))
        c.add("jaw", turn(X, 16 * a))
    tail_sway(c, 0 * t, 0, up=-5 * np.abs(a), axis=X)
    small_feet(c, small_stood(c))
    return c


def stream(c, much=1.0):
    """The brush streams out behind in a run, and a wave runs down it with every leap."""
    w = 2 * np.pi * np.linspace(0, 1, c.n)
    for i, (k, a) in enumerate((("tail01", -38), ("tail02", -14), ("tail03", -8), ("tail04", 0), ("tail05", 6))):
        c.add(k, turn(X, much * (a + 9 * np.sin(w - 0.9 * i))))


def small_clips(sk, V, W):
    return {"Idle": small_pose(sk, 7.0), "Eating": small_pose(sk, 5.0, 1.0, eat=True, look=0.25),
            "Sit": small_pose(sk, 6.0, 1.0), "Rest": small_pose(sk, 6.0, crouch=0.24, look=0.5), "Sleep": small_pose(sk, 6.0, crouch=0.26, look=0.0, sleep=True), "Attack": small_act(sk, "Attack"),
            "Hit": small_act(sk, "Hit"), "Death": small_die(sk, V, W)}


# ---- Cats ----------------------------------------------------------------------------------------------------------------

def cat_down(sk, V, W, seconds=5.0, how="rest", fps=30, into=None):
    """Lying like a sphinx (`rest`), the same with the chin down (`sleep`), or sitting (`sit`). into: 0..1 over the clip, to lie down or rise."""
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    w = 2 * np.pi * t
    a = np.ones(n) if into is None else into(t)
    J = lambda b: sk.J[sk.at[b]]
    h = J("cog")[2]
    b = max(1, round(seconds / 2.4))
    if how == "sit":
        c.T[:, 2], c.T[:, 1] = -0.55 * h * a, 0.14 * h * a
        c.add("cog", turn(X, -36 * a))
        c.add("spine03", turn(X, 6 * a + 0.8 * np.sin(b * w)))
        c.add("neck01", turn(X, 12 * a))
        c.add("head", turn(X, 18 * a))
        c.add("tail01", turn(X, 36 * a))
    else:
        c.T[:, 2] = -0.66 * h * a + 0.004 * h * np.sin(b * w)
        c.add("cog", turn(X, -6 * a))
        c.add("spine03", turn(X, -4 * a + 0.8 * np.sin(b * w)))
        c.add("neck01", turn(X, (26 if how == "sleep" else -10) * a))
        c.add("head", turn(X, (0 if how == "sleep" else 8) * a))
    if how != "sleep" and into is None:
        yaw = keys(t, (0, 0), (0.1, 0), (0.18, 22), (0.42, 22), (0.52, -18), (0.8, -18), (0.92, 0), (1, 0))
        c.add("neck02", turn(Z, yaw * 0.4))
        c.add("head", turn(Z, yaw * 0.6))
    k = W[:, [sk.at[b_ + s] for q in PAWS for b_ in q[1:] for s, _ in SIDES]].sum(1) < 0.2
    settle(c, V[k], W[k])
    lay_tail(c, 0.045 * h, a)
    for i, z in ((2, 14), (3, 24), (4, 28)):  # and curls round
        for q in range(i, 6):
            b_ = sk.at["tail%02d" % q]
            c.R[:, b_] = turn(Z, z * a) @ c.R[:, b_]
    for s, m in SIDES:
        for (up, lo, e, paw), hind in zip(PAWS, (False, True)):
            p0, w0 = J(e + s), J(paw + s)
            flat = 0.0 if how == "sit" and not hind else 82.0
            long_ = np.linalg.norm(w0 - p0)
            if hind:
                x, y = p0[0] * 1.25, (J("thigh" + s)[1] + 0.10 * h if how != "sit" else w0[1] + long_ * 0.95)
            else:
                x, y = p0[0], (J("upperarm" + s)[1] - 0.36 * h if how != "sit" else p0[1])
            down = V3([x, y, w0[2] * 1.05]) if flat else p0
            g = p0 * (1 - a[:, None]) + down * a[:, None]
            g[:, 2] += 0.06 * h * np.sin(np.pi * a) * (flat > 0)
            reach(c, (up + s, lo + s, e + s), g)
            c.R[:, sk.at[e + s]] = turn(X, -flat * a)
            c.R[:, sk.at[paw + s]] = np.eye(3)
    return c


def cat_eat(sk, seconds=4.0, fps=30, low=1.0):
    n = int(seconds * fps) + 1
    c = Clip(sk, n, fps)
    t = np.linspace(0, 1, n)
    h = sk.J[sk.at["cog"]][2]
    bite = np.sin(2 * np.pi * t * round(seconds * 1.6))
    c.T[:, 2] = -0.20 * h * low
    c.add("cog", turn(X, 9 * low))
    c.add("neck01", turn(X, 46 * low + 2 * bite))
    c.add("neck02", turn(X, 26 * low))
    c.add("head", turn(X, -14 * low - 3 * bite) @ turn(Z, 7 * np.sin(2 * np.pi * t * 2)))
    c.add("jaw", turn(X, 6 + 6 * bite))
    tail_sway(c, 2 * np.pi * t, 3)
    small_feet(c, small_stood(c))
    return c
