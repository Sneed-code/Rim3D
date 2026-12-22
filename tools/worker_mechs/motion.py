"""How the worker machines move: a small kinematic solver and the clips every machine has. Plain Python and numpy.

A clip is a function of time giving a dict of controls (all offsets from the built pose, metres and degrees, in the machine's
frame: x forward, y left, z up):
  hx hy hz hr hp hw      the hips: shift, roll, pitch (nose down +), yaw
  tr tp tw               the torso on the hips
  np nw                  the head: pitch, yaw
  f<leg>x/y/z/p          a foot: shift, pitch (heel up +, rolling over its toe; toe up -, over its heel)
  a<arm>x/y/z/r/p/w      a hand: shift in the torso's frame, roll, pitch (tip down +), yaw
  z:<part>               a part slid along its own up axis
  s:<part>               a part's own turn about its spin axis (brushes, drums), degrees
Missing keys are 0. solve() turns that into each part's place: legs and arms by two-bone reach, rams aimed at each other,
aerials on springs. Feet stay where the clip puts them whatever the body does, so planted feet never slide.
"""
import math
import numpy as np

FPS = 30


def rot(ax, deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    m = np.eye(4)
    i, j = {"x": (1, 2), "y": (2, 0), "z": (0, 1)}[ax]
    m[i, i] = m[j, j] = c
    m[i, j], m[j, i] = -s, s
    return m


def tr(v):
    m = np.eye(4)
    m[:3, 3] = v
    return m


def about(p, m):
    return tr(p) @ m @ tr(-np.asarray(p, float))


def rpy(r, p, w):
    return rot("z", w) @ rot("y", p) @ rot("x", r)


def ap(m, p):
    return m[:3, :3] @ np.asarray(p, float) + m[:3, 3]


def unit(v):
    return v / (np.linalg.norm(v) + 1e-12)


def frame(d, n):
    """Axes along d, with n as near the second axis as it goes."""
    d = unit(d)
    n = unit(n - d * np.dot(n, d))
    return np.stack([d, n, np.cross(d, n)], 1)


def carry(a0, b0, n0, a1, b1, n1):
    """The rigid move taking bone a0-b0 (side n0) to a1-b1 (side n1)."""
    q = frame(b1 - a1, n1) @ frame(b0 - a0, n0).T
    m = np.eye(4)
    m[:3, :3] = q
    m[:3, 3] = a1 - q @ a0
    return m


def aim_turn(v0, v1):
    """The least rotation taking direction v0 to v1."""
    a, b = unit(v0), unit(v1)
    v, c = np.cross(a, b), float(np.dot(a, b))
    if c < -0.9999:
        return np.eye(3)
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / (1 + c)


class Machine:
    """legs: {name: dict(bones=(upper, lower[, meta], foot), toe=, heel=)}; arms: {name: (upper, fore, hand)}; spins: {part: axis}."""

    def __init__(self, M):
        self.M = M
        self.piv = {n: np.array(p.pivot, float) for n, p in M.parts.items()}
        self.par = {n: p.parent for n, p in M.parts.items()}
        self.legs, self.arms, self.spins = M.legs, M.arms, getattr(M, "spins", {})
        self.info = {n: p.info for n, p in M.parts.items()}
        self.over = 0.0  # the worst reach past a limb's length, metres
        self.order = []
        left = dict(self.par)
        while left:
            for n in [n for n, q in left.items() if q is None or q in self.order]:
                self.order.append(n)
                left.pop(n)

    def reach(self, D, up, lo, root_m, end, side_m):
        """Two-bone reach: upper from its pivot under root_m, lower ending at `end`. Bend side as built, carried by side_m."""
        a0, b0 = self.piv[up], self.piv[lo]
        c0 = self._end
        a1 = ap(root_m, a0)
        l1, l2 = np.linalg.norm(b0 - a0), np.linalg.norm(c0 - b0)
        d = end - a1
        L = np.linalg.norm(d)
        lim = (l1 + l2) * 0.9985
        if L > lim:
            self.over = max(self.over, L - lim)
            end = a1 + d / L * lim
            L = lim
        L = max(L, abs(l1 - l2) * 1.02)
        n0 = unit(np.cross(b0 - a0, c0 - b0))
        n1 = unit(side_m[:3, :3] @ n0)
        d = unit(end - a1)
        n1 = unit(n1 - d * np.dot(n1, d))
        x = (l1 * l1 - l2 * l2 + L * L) / (2 * L)
        h = math.sqrt(max(l1 * l1 - x * x, 0))
        b1 = a1 + d * x + np.cross(d, n1) * h * np.sign(np.dot(np.cross(unit(c0 - a0), n0), b0 - a0))
        D[up] = carry(a0, b0, n0, a1, b1, n1)
        D[lo] = carry(b0, c0, n0, b1, end, n1)
        return end

    def solve(self, c):
        g = lambda k: c.get(k, 0.0)
        D = {}
        hips, torso = "Hips", "Torso"
        D[hips] = tr((g("hx"), g("hy"), g("hz"))) @ about(self.piv[hips], rpy(g("hr"), g("hp"), g("hw")))
        if torso in self.piv:
            D[torso] = D[hips] @ about(self.piv[torso], rpy(g("tr"), g("tp"), g("tw")))
        for n, leg in self.legs.items():
            b = leg["bones"]
            foot = b[-1]
            q, rest = g(f"f{n}p"), self.piv[foot]
            pin = np.array(leg["toe"] if q > 0 else leg["heel"], float)
            F = tr((g(f"f{n}x"), g(f"f{n}y"), g(f"f{n}z"))) @ about(pin, rot("z", g(f"f{n}w")) @ rot("y", q))
            D[foot] = F
            end = ap(F, rest)
            root = D[self.par[b[0]]]
            if len(b) == 4:  # a wading bird's leg: the long foot bone leans with the stride
                m = g(f"f{n}m") + q * 0.35 - 62 * (g(f"f{n}x") - g("hx"))
                D[b[2]] = tr(end) @ rot("y", m) @ tr(-rest)
                end = ap(D[b[2]], self.piv[b[2]])
                self._end = self.piv[b[2]]
            else:
                self._end = rest
            got = self.reach(D, b[0], b[1], root, end, root)
            if np.linalg.norm(got - end) > 1e-9:  # out of reach: the foot comes with the leg, never apart
                s = got - end
                for k in b[2:]:
                    D[k] = tr(s) @ D[k]
        for n, (u, f, h) in self.arms.items():
            base = D[self.par[u]] if self.par[u] in D else D[torso]
            rest = self.piv[h]
            end = ap(base, rest + np.array([g(f"a{n}x"), g(f"a{n}y"), g(f"a{n}z")]))
            self._end = rest
            end = self.reach(D, u, f, base, end, base)
            H = base @ about(rest, rpy(g(f"a{n}r"), g(f"a{n}p"), g(f"a{n}w")))
            H[:3, 3] += end - ap(H, rest)
            D[h] = H
        for n in self.order:
            if n in D:
                continue
            p = self.par[n]
            m = D[p] if p else np.eye(4)
            if n == "Head":
                m = m @ about(self.piv[n], rpy(0, g("np"), g("nw")))
            if n in self.spins:
                m = m @ about(self.piv[n], self.axis_turn(self.spins[n], g("s:" + n)))
            if "z:" + n in c:
                m = m @ tr((0, 0, c["z:" + n]))
            if "ride" in self.info[n]:  # rides on the floor: keeps a third of the body's tilt and never goes under
                x, y, z = m[:3, :3] @ np.array((1.0, 0, 0))
                level = rot("z", math.degrees(math.atan2(y, x)))
                tilt = level[:3, :3].T @ m[:3, :3]
                pitch, roll = math.degrees(math.atan2(-tilt[2, 0], tilt[0, 0])), math.degrees(math.atan2(tilt[2, 1], tilt[2, 2]))
                at = ap(m, self.piv[n])
                m = tr(at) @ level @ rpy(roll * .35, pitch * .35, 0) @ tr(-self.piv[n])
                m = tr((0, 0, max(0.0, -min(ap(m, np.array(q, float))[2] for q in self.info[n]["ride"])))) @ m
            D[n] = m
        for n in self.order:  # rams: each half on its own pin, pointing at the other's
            r = self.info[n].get("ram")
            if r:
                a, b = np.array(r[0]), np.array(r[1])
                other = self.par[n[:-4] + ("_Rod" if n.endswith("_Cyl") else "_Cyl")]
                P = D[self.par[n]]
                a1, b1 = ap(P, a), ap(D[other], b)
                m = np.eye(4)
                m[:3, :3] = aim_turn(P[:3, :3] @ (b - a), b1 - a1) @ P[:3, :3]
                m[:3, 3] = a1 - m[:3, :3] @ a
                D[n] = m
        return D

    @staticmethod
    def axis_turn(ax, deg):
        if isinstance(ax, str):
            return rot(ax, deg)
        x, y, z = unit(np.array(ax, float))
        c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
        k = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
        m = np.eye(4)
        m[:3, :3] = np.eye(3) + s * k + (1 - c) * k @ k
        return m

    def bake(self, fn, seconds, loop):
        """Every part's place each frame, the aerials whipping on their springs."""
        n = int(round(seconds * FPS))
        F = [self.solve(fn(i / FPS)) for i in range(n + 1)]
        for p in [q for q in self.order if self.info[q].get("spring")]:
            stiff, damp, arm = 260.0, 5.0, 0.30
            tip = [ap(D[self.par[p]], self.piv[p] + [0, 0, arm]) for D in F]
            a = np.zeros(3)
            v = np.zeros(3)
            for lap in range(3 if loop else 1):
                out = []
                for i in range(n + 1):
                    k = (lambda j: tip[j % n]) if loop else (lambda j: tip[min(max(j, 0), n)])
                    acc = (k(i + 1) - 2 * k(i) + k(i - 1)) * FPS * FPS
                    for _ in range(4):
                        v += (-stiff * a - damp * v - np.clip(acc, -25, 25) * 2.2) / FPS / 4
                        a += v / FPS / 4
                    out.append(a.copy())
                if loop:
                    out[n] = out[0] if lap == 2 else out[n]
            if loop:  # close the last trace of a gap
                gap = out[n - 1] + (out[n - 1] - out[n - 2]) - out[0]
                for i in range(n):
                    out[i] = out[i] - gap * (i / n)
                out[n] = out[0]
            for D, s in zip(F, out):
                m = np.eye(4)
                m[:3, :3] = aim_turn(np.array([0, 0, 1.0]), np.array([s[0], s[1], 1.0]))
                D[p] = about(ap(D[self.par[p]], self.piv[p]), m) @ D[self.par[p]]
        return F


# ---- shaping helpers ----
def ease(t):
    t = min(max(t, 0.0), 1.0)
    return t * t * (3 - 2 * t)


def add(*ds):
    out = {}
    for d in ds:
        for k, v in d.items():
            out[k] = out.get(k, 0.0) + v
    return out


def scale(d, k):
    return {a: b * k for a, b in d.items()}


def lerp(a, b, t):
    return {k: a.get(k, 0.0) * (1 - t) + b.get(k, 0.0) * t for k in set(a) | set(b)}


def track(keys, loop=0.0):
    """Key poses [(t, controls), ...] to a smooth motion (monotone cubic, so it settles at each pose and never overshoots
    by itself). loop: the clip's length when it comes round."""
    names = {k for _, d in keys for k in d}
    T = [t for t, _ in keys]
    V = {k: [d.get(k, 0.0) for _, d in keys] for k in names}
    if loop:
        T = [T[-1] - loop] + T + [T[0] + loop]
        V = {k: [v[-1]] + v + [v[0]] for k, v in V.items()}

    def slope(v, i):
        if i == 0 or i == len(T) - 1:
            return 0.0
        a, b = (v[i] - v[i - 1]) / (T[i] - T[i - 1]), (v[i + 1] - v[i]) / (T[i + 1] - T[i])
        return 0.0 if a * b <= 0 else 2 * a * b / (a + b)

    def f(t):
        if loop:
            t = (t - T[1]) % loop + T[1]
        i = max(0, min(len(T) - 2, int(np.searchsorted(T, t, "right")) - 1))
        h = T[i + 1] - T[i]
        u = min(max((t - T[i]) / h, 0.0), 1.0)
        a, b, c, d = 2 * u ** 3 - 3 * u * u + 1, u ** 3 - 2 * u * u + u, -2 * u ** 3 + 3 * u * u, u ** 3 - u * u
        return {k: a * v[i] + b * h * slope(v, i) + c * v[i + 1] + d * h * slope(v, i + 1) for k, v in V.items()}
    return f


def ring(t, hz, damp):
    """A knock dying away."""
    return math.sin(2 * math.pi * hz * t) * math.exp(-damp * t) if t > 0 else 0.0


def wave(t, T, k=1, ph=0.0):
    return math.sin(2 * math.pi * (k * t / T + ph))


def biped(S):
    """The clips every two-legged worker has. S: its style, see hauler.py. Returns {name: (fn, seconds, loop, info)}."""
    calm, alert = S.get("calm", {}), S["alert"]
    L, R_ = "L", "R"

    def idle(t):
        T = 6.0
        look = track([(0, {}), (1.0, {}), (1.35, dict(nw=22, np=2)), (2.3, dict(nw=24, np=3)), (2.75, dict(nw=-18, np=-4)), (3.7, dict(nw=-20, np=-3)), (4.05, {}), (6, {})])(t)
        return add(calm, look, dict(hz=-.006 + .006 * wave(t, T, 2), hy=.010 * wave(t, T), hr=.8 * wave(t, T), tr=-.5 * wave(t, T), tp=.8 * wave(t, T, 2, .1), aLz=.005 * wave(t, T, 2, .2), aRz=.005 * wave(t, T, 2, .3)))

    def idle_alert(t):
        T = 2.4
        return add(alert, dict(hz=.007 * wave(t, T, 2), hy=.008 * wave(t, T), tw=3 * wave(t, T), nw=-7 * wave(t, T, 1, .1), aLz=.006 * wave(t, T, 2, .2), aRz=.006 * wave(t, T, 2, .35)))
    al0 = idle_alert(0)

    def gait(G, extra=None):
        P, v, duty, lift = round(G["period"] * FPS) / FPS, G["speed"], G["duty"], G["lift"]
        step = v * P * duty

        def foot(ph):
            ph %= 1.0
            if ph < duty:  # on the ground, going back at exactly the walking speed
                u = ph / duty
                roll = max(0, (u - .72) / .28) ** 2 * G.get("heel", 22) - max(0, (.12 - u) / .12) * G.get("strike", 7)
                return step * (.5 - u), 0.0, roll
            u = (ph - duty) / (1 - duty)
            # swing: leaves and lands at the ground's own speed, so there is no slip or snap
            k = -v * P * (1 - duty)
            a, b, c, d = 2 * u ** 3 - 3 * u * u + 1, u ** 3 - 2 * u * u + u, -2 * u ** 3 + 3 * u * u, u ** 3 - u * u
            x = a * (-step / 2) + b * k + c * (step / 2) + d * k
            return x, lift * math.sin(math.pi * u ** .85) ** 1.3, G.get("heel", 22) * (1 - ease(u / .45)) - G.get("strike", 7) * ease((u - .6) / .4)

        def f(t):
            ph = t / P
            c = dict(calm)
            c.update(G.get("pose", {}))
            for n, o in ((L, 0.0), (R_, .5)):
                x, z, p = foot(ph + o)
                c[f"f{n}x"] = x + G.get("fx", 0)
                c[f"f{n}z"] = z
                c[f"f{n}p"] = p
                c[f"f{n}y"] = -G.get("narrow", .03) * (1 if n == L else -1)
            w = lambda k, p: math.sin(2 * math.pi * (k * ph + p))
            body = dict(hz=G["drop"] + G["bob"] * w(2, G.get("bobph", -.10)), hy=G["sway"] * w(1, -.02), hr=-G.get("roll", 2.5) * w(1, .02), hw=G.get("twist", 5) * w(1, .27), tw=-G.get("twist", 5) * 1.5 * w(1, .25),
                        hp=G["lean"] * .4, tp=G["lean"] * .6 + G.get("nod", 1.5) * w(2, .05), np=-G["lean"] * .6 - G.get("nod", 1.5) * .7 * w(2, .1),
                        aLx=-G.get("arm", .03) * w(1, .25), aRx=G.get("arm", .03) * w(1, .25), aLz=.4 * G["bob"] * w(2, .1), aRz=.4 * G["bob"] * w(2, .16))
            return add(c, body, extra(t, P) if extra else {})
        info = dict(speedCmS=round(v * 100), steps=[("L", 0.0), ("R", P / 2)])
        return f, P, True, info

    def shot(keys, seconds, **info):
        """A one-shot that starts and ends in the alert stance."""
        f = track([(0, {})] + keys + [(seconds, {})])
        return (lambda t: add(al0, f(t))), seconds, False, info

    push = S.get("push", 1.0)
    C = {"Idle": (idle, 6.0, True, {}), "Idle_Alert": (idle_alert, 2.4, True, {}), "Walk": gait(S["walk"]), "Run": gait(S["run"])}
    if "carry" in S:
        C["Walk_Carry"] = gait(dict(S["walk"], pose=S["carry"], arm=0, twist=2.5, lean=S["walk"]["lean"] - 5, sway=S["walk"]["sway"] * 1.2, drop=S["walk"]["drop"] - .012))
        C["Run_Carry"] = gait(dict(S["run"], pose=S["carry"], arm=0, twist=2.5, lean=S["run"]["lean"] - 8, sway=S["run"]["sway"] * 1.2, drop=S["run"]["drop"] - .012))
        C["Idle_Carry"] = ((lambda t: add(S["carry"], dict(hz=-.014 + .005 * wave(t, 3.0), hy=.007 * wave(t, 3.0, 1, .2), tp=-2, nw=10 * wave(t, 3.0, 1, .4)))), 3.0, True, {})
    for n, (dx, dy, p, r, w) in {"Hit_Front": (-1, 0, -7, 0, 4), "Hit_Back": (1, 0, 8, 0, -4), "Hit_Left": (0, -1, 0, 8, -6), "Hit_Right": (0, 1, 0, -8, 6)}.items():
        C[n] = shot([(.07, dict(hx=.030 * dx * push, hy=.030 * dy * push, tp=p, tr=r, tw=w, np=-p * .6, hz=-.012, nw=-w)), (.20, dict(hx=-.008 * dx, hy=-.008 * dy, tp=-p * .25, tr=-r * .25, tw=-w * .2)), (.32, dict(tp=p * .08, tr=r * .08))], .48)
    C["Hit"] = C["Hit_Front"]
    # a heavy knock: thrown off balance, one step to catch it, sinks, straightens
    for n, s in (("Stagger_Front", -1), ("Stagger_Back", 1)):
        st = .20 * S.get("legscale", 1)
        C[n] = shot([(.10, dict(hx=.05 * s, tp=16 * s, hp=5 * s, hz=.0, np=-9 * s, aLz=.05, aRz=.06)),
                     (.26, dict(hx=.13 * s * S.get("legscale", 1), tp=20 * s, hp=7 * s, hz=-.04, hr=3, fRx=st * .6 * s, fRz=.05, fRp=8, aLz=.07, aRz=.03)),
                     (.40, dict(hx=.16 * s * S.get("legscale", 1), tp=12 * s, hp=4 * s, hz=-.075, hr=4, fRx=st * s, fRz=0, aLz=-.02, aRz=-.03, np=6 * s)),
                     (.75, dict(hx=.11 * s * S.get("legscale", 1), tp=5 * s, hz=-.055, hr=1, fRx=st * s)),
                     (.98, dict(hx=.04 * s, tp=2 * s, hz=-.022, fRx=st * .5 * s, fRz=.045, fRp=6)), (1.18, dict(hz=-.014, tp=-1.5 * s))], 1.5, steps=[("R", .40), ("R", 1.18)])
    sag = dict(hz=-.065, hp=4, tp=14, np=16, tw=5, aLz=-.05, aRz=-.07, aLp=14, aRp=18)

    def stunned(t):
        T = 2.0
        tw = 0.0
        for a, k in ((.15, 1), (.62, -.7), (.70, 1), (1.36, .8), (1.42, -1)):
            tw += k * math.exp(-((t - a) / .022) ** 2)
        return add(al0, sag, dict(tw=4 * tw, tr=3 * tw, nw=9 * tw, aLz=.018 * tw, aRz=-.022 * tw, hz=.004 * wave(t, T)))
    C["Stunned"] = (stunned, 2.0, True, {})
    C["Stunned_Recover"] = ((lambda t: add(al0, lerp(track([(0, sag), (.25, add(sag, dict(tr=3, nw=6))), (.55, dict(hz=-.03, tp=5, np=-10, aLz=-.02)), (.85, dict(hz=.012, tp=-4, np=-3, nw=12)), (1.05, dict(nw=-10)), (1.3, {})])(t), {}, 0))), 1.3, False, {})
    C["Aggro"] = shot([(.18, dict(hz=-.045, tp=8, np=8)), (.42, dict(hz=.018, tp=-11, np=2, aLz=.06, aRz=.06, aLx=.03, aRx=.03)), (.62, dict(hz=.012, tp=-9, nw=14, tw=5, aLz=.05, aRz=.06)), (.85, dict(hz=.012, tp=-9, nw=-14, tw=-5, aLz=.06, aRz=.05)),
                       (1.10, dict(hz=-.02, tp=4))], 1.4)

    def fall(way):
        dz = S["death_drop"] * (1 if way > 0 else .85)
        # the legs give out one after the other, it drops on its belly (or its back), rocks and lies still
        k = track([(0, {}), (.14, dict(hx=-.03 * way, tp=-8 * way, np=-10, hz=.0, aLz=.05, aRz=.04)), (.36, dict(hx=.02 * way, hz=dz * .30, hr=7, tp=6 * way, tw=6, np=10, aLz=-.02)),
                   (.62, dict(hx=.07 * way, hz=dz * .72, hr=12, hp=10 * way, tp=10 * way, tw=10, np=16, aLz=.02, aRz=.03)), (.80, dict(hx=.09 * way, hz=dz, hr=S.get("death_roll", 14), hp=16 * way, tp=S.get("death_pitch", 12) * way, tw=12, np=20, aLz=.05, aRz=.10, aLp=-12, aRp=-20)),
                   (.93, dict(hx=.09 * way, hz=dz * .965, hr=S.get("death_roll", 14) * .8, hp=14 * way, tp=S.get("death_pitch", 12) * .8 * way, tw=12, np=15, aLz=.05, aRz=.10, aLp=-12, aRp=-20)),
                   (1.10, dict(hx=.09 * way, hz=dz, hr=S.get("death_roll", 14), hp=16 * way, tp=S.get("death_pitch", 12) * way, tw=12, np=24, aLz=.05, aRz=.10, aLp=-12, aRp=-20)),
                   (1.6, dict(hx=.09 * way, hz=dz, hr=S.get("death_roll", 14), hp=16 * way, tp=S.get("death_pitch", 12) * way, tw=12, np=26, aLz=.05, aRz=.10, aLp=-12, aRp=-20))])
        sp = S.get("splay", {})
        return (lambda t: add(scale(al0, 1 - ease(t / .5)), k(t), scale(sp, ease((t - .28) / .5)))), 1.6, False, dict(impacts=[.80])
    C["Death"], C["Death_Back"] = fall(1), fall(-1)
    return C, al0, shot, gait


def crawler(S):
    """The clips of a low machine on six legs (legs named 1L 1R 2L 2R 3L 3R, front to back), walking on two tripods."""
    names = [f"{i}{s}" for i in (1, 2, 3) for s in "LR"]
    phase = {"1L": 0, "2R": 0, "3L": 0, "1R": .5, "2L": .5, "3R": .5}
    alert = S["alert"]

    def spin(t, k=0.0):
        return {"s:" + n: v * t * k for n, v in S["spin"].items()}

    def idle(t):
        look = track([(0, {}), (.8, {}), (1.0, dict(nw=48)), (1.7, dict(nw=52, hp=-3)), (2.0, dict(nw=-40)), (2.7, dict(nw=-46, hp=-2)), (2.95, {}), (3.7, {}), (3.8, dict(hz=.012)), (3.95, dict(hz=-.008)), (4.1, {}), (5, {})])(t)
        return add(look, dict(hz=.003 * wave(t, 5, 3), hr=.6 * wave(t, 5)))

    def idle_alert(t):
        return add(alert, dict(hz=.004 * wave(t, 1.6, 2), nw=14 * wave(t, 1.6), hw=2 * wave(t, 1.6, 1, .2)))
    al0 = idle_alert(0)

    def gait(P, v, duty, lift, drop, bob, lean):
        P = round(P * FPS) / FPS
        st = v * P * duty

        def f(t):
            c = {}
            for n in names:
                ph = (t / P + phase[n]) % 1.0
                if ph < duty:
                    x, z = st * (.5 - ph / duty), 0.0
                else:
                    u = (ph - duty) / (1 - duty)
                    k = -v * P * (1 - duty)
                    x = (2 * u ** 3 - 3 * u * u + 1) * (-st / 2) + (u ** 3 - 2 * u * u + u) * k + (-2 * u ** 3 + 3 * u * u) * (st / 2) + (u ** 3 - u * u) * k
                    z = lift * math.sin(math.pi * u) ** 1.2
                c[f"f{n}x"], c[f"f{n}z"] = x, z
            return add(c, dict(hz=drop + bob * wave(t, P, 2), hr=1.6 * wave(t, P), hp=lean + 1.0 * wave(t, P, 2, .2), hw=1.8 * wave(t, P, 1, .25), nw=-1.8 * wave(t, P, 1, .25)))
        return f, P, True, dict(speedCmS=round(v * 100), steps=[("1L", 0.0), ("1R", P / 2)])

    def shot(keys, seconds, **info):
        f = track([(0, {})] + keys + [(seconds, {})])
        return (lambda t: add(al0, f(t))), seconds, False, info

    C = {"Idle": (idle, 5.0, True, {}), "Idle_Alert": (idle_alert, 1.6, True, {}), "Walk": gait(.40, 1.2, .55, .045, 0, .004, 1), "Run": gait(.30, 2.4, .46, .06, -.008, .007, 4)}

    def work(t):
        T = 3.0
        return add(spin(t, 1.0), dict(hz=-.012 + .003 * wave(t, T, 6), hw=13 * wave(t, T), hy=.045 * wave(t, T, 1, -.08), hx=.035 * wave(t, T, 2), hp=3 + 1.2 * wave(t, T, 2, .2), hr=-2 * wave(t, T, 1, -.1), nw=-10 * wave(t, T, 1, .1)))
    C["Work"] = (work, 3.0, True, {})
    for n, (dx, dy, p, r) in {"Hit_Front": (-1, 0, -9, 0), "Hit_Back": (1, 0, 9, 0), "Hit_Left": (0, -1, 0, 12), "Hit_Right": (0, 1, 0, -12)}.items():
        C[n] = shot([(.06, dict(hx=.03 * dx, hy=.03 * dy, hp=p, hr=r, hz=-.02)), (.17, dict(hx=-.008 * dx, hy=-.008 * dy, hp=-p * .3, hr=-r * .3, hz=.008)), (.27, dict(hp=p * .1, hr=r * .1))], .4)
    C["Hit"] = C["Hit_Front"]
    for n, s in (("Stagger_Front", -1), ("Stagger_Back", 1)):
        C[n] = shot([(.08, dict(hx=.07 * s, hp=16 * s, hz=.02, hr=5)), (.24, dict(hx=.09 * s, hp=-8 * s, hz=-.05, hr=-6, hw=9)), (.45, dict(hx=.08 * s, hp=3 * s, hz=-.055, hr=3, hw=11)), (.85, dict(hx=.06 * s, hz=-.04, hw=8)), (1.05, dict(hx=.01 * s, hz=.012, hw=-2))], 1.3, steps=[("1R", .24), ("1L", 1.05)])
    sag = dict(hz=-.045, hr=5, hp=4, hw=4)

    def stunned(t):
        tw = sum(k * math.exp(-((t - a) / .022) ** 2) for a, k in ((.15, 1), (.62, -.7), (.70, 1), (1.36, .8), (1.42, -1)))
        return add(al0, sag, dict(hr=5 * tw, hw=5 * tw, nw=20 * tw, hz=.002 * wave(t, 2)), {k: v * .02 * tw for k, v in spin(1).items()})
    C["Stunned"] = (stunned, 2.0, True, {})
    C["Stunned_Recover"] = ((lambda t: add(al0, track([(0, sag), (.25, add(sag, dict(hr=-3))), (.5, dict(hz=.02, nw=40)), (.7, dict(hz=-.008, nw=-40)), (.9, {}), (1.1, {})])(t))), 1.1, False, {})
    C["Aggro"] = shot([(.12, dict(hz=-.03, hp=6)), (.28, dict(hz=.035, hp=-13)), (.42, dict(hz=.03, hp=-12, hw=9)), (.56, dict(hz=.03, hp=-12, hw=-9)), (.70, dict(hz=.03, hp=-12, hw=7)), (.86, dict(hz=-.015, hp=4))], 1.1)
    C["Attack"] = shot([(.22, dict(hx=-.07, hz=-.03, hp=6)), (.33, dict(hx=.12, hz=.0, hp=-7)), (.40, dict(hx=.10, hz=.012, hp=-12)), (.62, dict(hx=.02, hz=-.012, hp=2))], .85, strike=.33)
    for n, w in (("Death", 1), ("Death_Back", -1)):
        out = {f"f{q}{a}": v * (1 if q[1] == "L" or a == "x" else -1) for q, v, a in [(q, .05, "y") for q in names] + [(q, o, "x") for q, o in zip(names, (.05, .02, .0, .03, -.04, -.06))]}
        k = track([(0, {}), (.10, dict(hz=.02, hp=-8 * w)), (.30, add(scale(out, .6), dict(hz=-.05, hr=9 * w, hp=5 * w))), (.44, add(out, dict(hz=S["belly"], hr=6 * w, hp=6 * w, nw=30))), (.54, add(out, dict(hz=S["belly"] + .016, hr=2 * w, hp=1, nw=38))), (.68, add(out, dict(hz=S["belly"], hr=7 * w, hp=4 * w, nw=44))), (1.1, add(out, dict(hz=S["belly"], hr=7 * w, hp=4 * w, nw=46)))])
        C[n] = ((lambda t, k=k: add(scale(al0, 1 - ease(t / .4)), k(t))), 1.1, False, dict(impacts=[.44]))
    return C, al0, shot
