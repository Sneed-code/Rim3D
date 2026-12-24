"""One body of an execution put together from captured takes: which take plays when, where it stands and steps, where its
hands and head go. See moves.py for the moves and docs/design/executions.md for the rules."""
from rig import *

SIDE = {"L": "Left", "R": "Right"}
RADIUS = {"Hips": .1, "Spine": .1, "Spine1": .1, "Spine2": .11, "Neck": .06, "Head": .085, "Arm": .06, "ForeArm": .04, "Hand": .028, "Leg": .055, "Foot": .055, "ToeBase": .025, "UpLeg": .08}
RAD = np.array([next((r for k, r in (("ToeBase", .025), ("UpLeg", .08), ("ForeArm", .04), ("HandMiddle1", .02), ("Hand", 0.03 if len(n) < 10 else 0.), ("Shoulder", .06), ("Arm", .06), ("Leg", .055), ("Foot", .055), ("Head", .085), ("Neck", .06), ("Hips", .1), ("Spine", .1)) if k in n), 0.) for n in NAMES])
SOLID = [i for i in range(N) if RAD[i] > 0]
LIMBS = {q for S in ("Left", "Right") for k in ("Arm", "UpLeg") for q in BRANCH[J[S + k]]}


def up_off(D, X, i, j, least):
    """Turns a bone up about its near joint until the far one is off the ground."""
    v = X[j] - X[i]; up = least - X[j][2]
    if up > 0: long = np.linalg.norm(v); z = min(v[2] + up, long * .97); flat = np.array([v[0], v[1], 0]); n = max(1e-3, np.linalg.norm(flat)); swing(D, X, i, between(v, flat / n * np.sqrt(long * long - z * z) + [0, 0, z]))
FLIP = [J[("Right" + n[4:]) if n.startswith("Left") else ("Left" + n[5:]) if n.startswith("Right") else n] for n in NAMES]
MX = np.diag([-1., 1, 1])


def mirrored(q): return quats(MX @ mats(q)[FLIP] @ MX)


def rotz(deg): c, s = np.cos(np.radians(deg)), np.sin(np.radians(deg)); return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def noise(t, seed, rate): return sum(np.sin(2 * np.pi * rate * f * t + p) * a for f, p, a in ((1., seed * 1.7, .5), (1.73, seed * 2.9 + 1, .3), (2.61, seed * 4.1 + 2, .2)))


class Actor:
    """segs: (from, take, second in it, pace, blend seconds[, {mirror, lying, face: the second its heading is read at, spin: rolled about its length, turn}]). root: (t, (x, y, turn)): turn 0 faces (or, lying, has its
    head to) -y. The rest are keys over time; see pose()."""

    def __init__(s, segs, root, lying=False):
        s.segs, s.root, s.lying = segs, root, lying
        s.hip = [(0, (0, 0, 0))]            # moves the hips: forward, to its left, up
        s.spine = [(0, (0, 0, 0))]          # bends the back: forward, turned to its left, leaning to its left (degrees)
        s.feet = {}                         # side -> steps (begins, lands, (x, y, turn), ankle height, toes down degrees)
        s.legs = [(0, 1)]                   # how much the steps own the legs
        s.hand = {}                         # side -> (keys of (x, y, z, weight), the way the fingers point or None)
        s.elbow = {}                        # side -> way the elbow points
        s.grip = {"L": [(0, 0)], "R": [(0, 0)]}  # how far each fist is closed
        s.look = None; s.head = None        # keys (x, y, z, weight): what it looks at; where its head is pulled to
        s.jolts = []                        # (t, degrees, seconds): the back arches, limbs kick
        s.fear = [(0, 0)]; s.ground = True; s.blade = None; s.two = [(0, 0)]; s.off = [(0, -.13)]; s.roll = [(0, 0)]; s.miss2 = 0; s.wmix = [(0, 1)]
        s.seed = 1; s.settles = [(0, 1)]

    def seg(s, k, t):
        f, take, src, pace, blend, *m = s.segs[k]; m = m[0] if m else {}; T = Take(take); q, h = T.at(src + max(0, t - f) * pace); L = mats(q)
        a = T.heading(min(m.get("face", src) * FPS, len(T.q) - 1), m.get("lying", s.lying)); L[0] = turn([0, -1, 0], m.get("spin", 0)) @ rotz(m.get("turn", 0) - np.degrees(a)) @ L[0]; q = quats(L)
        return (mirrored(q) if m.get("mirror") else q), h[2] + m.get("up", 0)

    def pose(s, t):
        k = max(i for i, g in enumerate(s.segs) if g[0] <= t + 1e-6); q, z = s.seg(0, t); 
        for i in range(1, k + 1):
            u = smooth((t - s.segs[i][0]) / max(1e-3, s.segs[i][4]))
            a, b = s.seg(i, t); q = mix(q, a, u) if u < 1 else a; z = z * (1 - u) + b * u
        L = mats(q); x, y, yaw = keyed(s.root, t); R = rotz(yaw) @ turn([0, -1, 0], keyed(s.roll, t)[0]); f, l, up = keyed(s.hip, t); at = np.array([x, y, z + up]) + rotz(yaw) @ np.array([l, -f, 0])
        # The back's extra bend, shared by its three bones.
        fw, tw, side = keyed(s.spine, t)
        for t0, deg, long in s.jolts:
            if t > t0: a = (t - t0) / long; fw -= deg * np.exp(-3.2 * a) * np.sin(2 * np.pi * min(a, 3) * .9 + .25)
        shake = keyed(s.fear, t)[0]
        for i, n in enumerate(("Spine", "Spine1", "Spine2")):
            L[J[n]] = turn([1, 0, 0], fw / 3 + shake * 1.2 * noise(t, s.seed + i, 2.1)) @ turn([0, 0, 1], tw / 3) @ turn([0, -1, 0], -side / 3 + shake * noise(t, s.seed + 5 + i, 1.7)) @ L[J[n]]
        L[J["Head"]] = turn([0, 0, 1], shake * 5 * noise(t, s.seed + 9, 1.1)) @ turn([1, 0, 0], shake * 3 * noise(t, s.seed + 11, 1.9)) @ L[J["Head"]]
        for t0, deg, long in s.jolts:
            if t > t0:
                a = (t - t0) / long; e = deg * np.exp(-3.4 * a) * np.sin(2 * np.pi * min(a, 3) * 1.1)
                for n, g in (("LeftLeg", .9), ("RightLeg", .7), ("LeftUpLeg", -.3), ("RightUpLeg", -.4), ("LeftForeArm", .4), ("RightForeArm", .5)): L[J[n]] = turn([1, 0, 0], e * g) @ L[J[n]]
        for sd in "LR":
            c = keyed(s.grip[sd], t)[0]
            if c > 0: s.close(L, sd, c)
        L[0] = R @ L[0]; D, X = fk(L, at); return D, X

    def close(s, L, sd, c):
        S = SIDE[sd]; palm = H0[J[S + "HandIndex1"]] - H0[J[S + "HandPinky1"]]
        for f in ("Index", "Middle", "Ring", "Pinky"):
            for j, deg in ((1, 62), (2, 82), (3, 50)):
                n = J[f"{S}Hand{f}{j}"]; b = H0[J[f"{S}Hand{f}2"]] - H0[J[f"{S}Hand{f}1"]]; ax = unit(palm)
                L[n] = mixm(L[n], turn(ax, (-1 if sd == "L" else 1) * -deg), c) if c < 1 else turn(ax, (1 if sd == "L" else -1) * deg)
        n = J[S + "HandThumb1"]; L[n] = turn(unit(palm), (1 if sd == "L" else -1) * 25 * c) @ L[n]

    def step(s, sd, t):
        """Where a foot is: planted between its steps, over the ground in an arc during one."""
        p = None
        for a, b, spot, z, toe in s.feet[sd]:
            now = np.array([*spot, z, toe], float)
            if p is None or t >= b: p = now
            elif t > a:
                u = smooth((t - a) / (b - a)); q = p + (now - p) * u; far = np.hypot(*(now - p)[:2]); q[3] += min(.16, .05 + .22 * far) * np.sin(np.pi * u) ; q[4] += 25 * np.sin(np.pi * u) * (u < .5); p = q; break
            else: break
        return p

    def plant(s, D, X, t):
        w = keyed(s.legs, t)[0]
        for sd in "LR":
            if sd not in s.feet or w <= 0: continue
            S = SIDE[sd]; x, y, yaw, z, toe = s.step(sd, t); a, b, c = J[S + "UpLeg"], J[S + "Leg"], J[S + "Foot"]; R = rotz(yaw); fwd = R @ [0, -1, 0]
            to = np.array([x, y, z]); knee = unit(X[b] - (X[a] + X[c]) / 2) * .6 + fwd * .8 + np.array([0, 0, -.9 if toe > 40 else 0.])
            to = X[c] * (1 - w) + to * w; reach(D, X, a, b, c, to, knee)
            F = R @ turn([1, 0, 0], toe); swing(D, X, c, mixm(D[c], F, w) @ D[c].T)
            if toe > 5: swing(D, X, J[S + "ToeBase"], mixm(np.eye(3), D[J[S + "ToeBase"]] @ (R @ turn([1, 0, 0], toe * .15)).T, w).T)

    def pull_head(s, D, X, to, w):
        """The head taken to a place: the upper back and neck give, each within what they can."""
        if w <= 0: return
        tip = lambda: X[J["Head"]] + D[J["Head"]] @ [0, 0, .09]
        most = {"Spine": 14, "Spine1": 20, "Spine2": 22, "Neck": 38, "Head": 26}; used = dict.fromkeys(most, 0.)
        goal = tip() * (1 - w) + to * w
        for _ in range(10):
            for n in ("Head", "Neck", "Spine2", "Spine1", "Spine"):
                M = between(tip() - X[J[n]], goal - X[J[n]]); a = np.degrees(np.arccos(np.clip((np.trace(M) - 1) / 2, -1, 1))); g = min(a * .5, max(0, most[n] - used[n]))
                if a < .05 or g <= 0: continue
                used[n] += g; swing(D, X, J[n], mixm(np.eye(3), M, g / a))

    def turn_head(s, D, X, at, w):
        for n, share, most in (("Neck", .4, 25), ("Head", .8, 45)):
            i = J[n]; v = at - X[J["Head"]]; M = between(D[J["Head"]] @ [0, -1, 0], v); a = np.degrees(np.arccos(np.clip((np.trace(M) - 1) / 2, -1, 1)))
            if a > .1: swing(D, X, i, mixm(np.eye(3), M, w * share * min(1, most / a)))

    def palm(s, D, X, sd):
        """The middle of the fist and the way a shaft runs out of it at the thumb."""
        S = SIDE[sd]; a, b, h = X[J[S + "HandIndex1"]], X[J[S + "HandPinky1"]], X[J[S + "Hand"]]; return (a + b) / 2 * .8 + h * .2 + D[J[S + "Hand"]] @ s.inner(sd), unit(a - b)

    @staticmethod
    def inner(sd):
        S = SIDE[sd]; a = H0[J[S + "HandIndex1"]] - H0[J[S + "HandPinky1"]]; f = H0[J[S + "HandMiddle1"]] - H0[J[S + "Hand"]]; n = unit(np.cross(a, f)) * (1 if sd == "L" else -1); return n * .02

    def settle(s, D, X, w):
        """A lying body has weight: the hips go down to the ground, then the back, the thighs, the shins and the arms, each bone turned
        about its own joint until the next one rests; a little of what the captured pose lifts it by is kept, so that it still stirs.
        w: how much (0 while it is hauled up or dragged by its legs)."""
        if w <= 0: return
        up = np.clip((D[0] @ [0, -1, 0])[2], -1, 1); back = smooth(up * .5 + .5); front = 1 - back; thick = lambda f, b: f * front + b * back
        X[:, 2] -= (X[0][2] - thick(.130, .108)) * w * abs(up)

        def down(i, j, rest, keep):
            v = X[j] - X[i]; long = np.linalg.norm(v); z = X[j][2] - rest; to = rest + (z * keep if z > 0 else 0) - X[i][2]; to = v[2] + (to - v[2]) * w * abs(up); to = np.clip(to, -long * .97, long * .97); flat = np.array([v[0], v[1], 0]); n = np.linalg.norm(flat)
            if n > 1e-3: swing(D, X, i, between(v, flat / n * np.sqrt(long * long - to * to) + [0, 0, to]))
        down(J["Spine"], J["Spine2"], thick(.168, .088), .35); down(J["Neck"], J["Head"], thick(.115, .10), .5)
        for S in ("Left", "Right"):
            if up < .3: down(J[S + "UpLeg"], J[S + "Leg"], .098, .2); down(J[S + "Leg"], J[S + "Foot"], .100, .2); down(J[S + "Foot"], J[S + "ToeBase"], .062, .1)
            else:  # on its back: the soles or heels stay on the ground, the knees up as they were
                a, b, c = J[S + "UpLeg"], J[S + "Leg"], J[S + "Foot"]; z = X[c][2]; reach(D, X, a, b, c, np.array([X[c][0], X[c][1], z + (max(.085, min(z, .10)) - z) * w * up]), np.array([0, 0, 1.]))
            down(J[S + "Arm"], J[S + "ForeArm"], .050, .25); down(J[S + "ForeArm"], J[S + "Hand"], .032, .25)

    def hand_to(s, D, X, sd, at, along=None, w=1., wrist=None):
        """The fist to a place; `along`: the way a shaft in it runs (out at the thumb)."""
        S = SIDE[sd]; a, b, c = (J[S + n] for n in ("Arm", "ForeArm", "Hand")); D0, X0 = D.copy(), X.copy()
        pole = s.elbow.get(sd); base = unit(X[b] - (X[a] + X[c]) / 2) * .5 + (np.asarray(pole, float) if pole is not None else 0)
        for _ in range(4):
            if along is not None:
                p, g = s.palm(D, X, sd); swing(D, X, c, between(g, along))
                # Turned about the shaft until the knuckles go on from the forearm: a wrist bends little sideways.
                arm = unit(X[c] - X[b]); f = D[c] @ unit(H0[J[S + "HandMiddle1"]] - H0[c]); u = unit(along); x, y = arm - u * (arm @ u), f - u * (f @ u)
                if np.linalg.norm(x) > .15 and np.linalg.norm(y) > .05: swing(D, X, c, mixm(np.eye(3), between(y, x), .9))
            off = s.palm(D, X, sd)[0] - X[c]; d = np.linalg.norm(at - off - X[a]); far = np.linalg.norm(H0[b] - H0[a]) + np.linalg.norm(H0[c] - H0[b])
            if d > far * .97: M = between(X[a] - X[J[S + "Shoulder"]], unit(at - off - X[J[S + "Shoulder"]])); ang = np.degrees(np.arccos(np.clip((np.trace(M) - 1) / 2, -1, 1))); swing(D, X, J[S + "Shoulder"], mixm(np.eye(3), M, min(1, 8 / max(ang, 1e-3))))
            reach(D, X, a, b, c, at - off, base)
        gap = at - s.palm(D, X, sd)[0]; miss = np.linalg.norm(gap)
        if w > .5 and miss > np.linalg.norm(s.far): s.far = gap
        if w < 1:
            L = locals_of(D); L0 = locals_of(D0); L2 = mats(mix(quats(L0), quats(L), w)); d, x = fk(L2, X[0]); D[:], X[:] = d, x
        return miss

    def run(s, seconds):
        """Every frame's turns and joints; self.miss: how far short a hand fell of its place. A hand that can't get there takes the
        body along: the hips go that way (down first of all), eased over a third of a second."""
        n = int(round(seconds * FPS)) + 1; s.lean = np.zeros((n, 3)); w = np.exp(-.5 * (np.arange(-24, 25) / 5.) ** 2); w /= w.sum()
        for _ in range(4 if s.blade else 1):
            s.once(n); need = np.array(s.short)
            if not s.blade or np.abs(need).max() < .01: break
            wide = np.array([[need[max(0, i - 4):i + 5, a][np.abs(need[max(0, i - 4):i + 5, a]).argmax()] for a in range(3)] for i in range(n)])
            s.lean += np.stack([np.convolve(np.pad(wide[:, a] * (.9, .9, 1.)[a], 24, "edge"), w, "valid") for a in range(3)], 1); s.lean[:, 2] = np.clip(s.lean[:, 2], -.34, .03); s.lean[:, :2] = np.clip(s.lean[:, :2], -.16, .16)
        return s

    def rests(s, X):
        """How far the pose is under the ground. Someone who lies, or is rolled over, rests on the trunk: not up on an arm or a knee."""
        deep = max(RAD[i] - X[i][2] for i in SOLID)
        if not s.lying: return deep
        flat = smooth((.9 - abs(unit(X[J["Neck"]] - X[0])[2])) / .3); return deep * (1 - flat) + flat * max(RAD[i] - X[i][2] for i in SOLID if i not in LIMBS)

    @staticmethod
    def on_knees(D, X):
        """Someone hauled up kneels on the knees, not up on the toes: both go down to the ground, the insteps with them."""
        KN = [J["LeftLeg"], J["RightLeg"]]; w = smooth((unit(X[J["Neck"]] - X[0])[2] - .35) / .3) * smooth((.19 - max(X[KN[0]][2], X[KN[1]][2])) / .05)
        if w <= 0: return
        X[:, 2] -= w * (min(X[KN[0]][2], X[KN[1]][2]) - .055)
        for S in ("Left", "Right"):
            a, b, c = J[S + "UpLeg"], J[S + "Leg"], J[S + "Foot"]; v = X[b] - X[a]; long = np.linalg.norm(v); z = max(-long * .97, v[2] - w * max(0, X[b][2] - .055)); f = np.array([v[0], v[1], 0]); m = np.linalg.norm(f)
            if m > 1e-3: swing(D, X, a, between(v, f / m * np.sqrt(long * long - z * z) + [0, 0, z]))
            up_off(D, X, b, c, .05 * w); up_off(D, X, c, J[S + "ToeBase"], .022 * w)

    def once(s, n):
        s.D, s.X, s.miss, s.W, s.short = [], [], [], [], []
        raw = [s.pose(i / FPS) for i in range(n)]
        if s.ground:
            lift = np.array([s.rests(X) for _, X in raw]); w = np.exp(-.5 * (np.arange(-9, 10) / 2.) ** 2); lift = np.convolve(np.pad(lift, 9, "edge"), w / w.sum(), "valid")
        for i, (D, X) in enumerate(raw):
            t = i / FPS; miss = 0.; X += s.lean[i]; s.far = np.zeros(3)
            if s.ground: X[:, 2] += lift[i]
            if s.lying and s.settles is not False: s.settle(D, X, keyed(s.settles, t)[0])
            if s.lying: s.on_knees(D, X)
            if s.head: v = keyed(s.head, t); s.pull_head(D, X, v[:3], v[3])
            s.plant(D, X, t)
            if s.look: v = keyed(s.look, t); s.turn_head(D, X, v[:3], v[3]) if v[3] > 0 else None
            for sd in s.hand:
                v = keyed(s.hand[sd], t)
                if v[3] > 0: m = s.hand_to(D, X, sd, v[:3], w=v[3]); miss = max(miss, m * (v[3] > .95))
            if s.blade: miss = max(miss, s.hold(D, X, t))
            for sd in "LR":  # hands never sink into the ground
                if s.lying: up_off(D, X, J[SIDE[sd] + "Arm"], J[SIDE[sd] + "ForeArm"], .05); up_off(D, X, J[SIDE[sd] + "UpLeg"], J[SIDE[sd] + "Leg"], .05); up_off(D, X, J[SIDE[sd] + "Leg"], J[SIDE[sd] + "Foot"], .05)
                h = J[SIDE[sd] + "Hand"]; low = min(X[k][2] for k in BRANCH[h])
                if low < .03: reach(D, X, J[SIDE[sd] + "Arm"], J[SIDE[sd] + "ForeArm"], h, X[h] + [0, 0, .03 - low], np.array([0, 0, 1.]))
            s.D.append(D); s.X.append(X); s.miss.append(miss); s.short.append(s.far)
        s.D, s.X = np.array(s.D), np.array(s.X)

    def hold(s, D, X, t):
        """blade: keys (t, (grip x, y, z, way x, y, z[, the thumbs' way])). wmix: how much of that against the hand's own motion."""
        w = keyed(s.wmix, t)[0]; v = keyed([(a, (*b, *b[3:6]) if len(b) == 6 else b) for a, b in s.blade], t); p, d, h = v[:3], unit(v[3:6]), unit(v[6:]); m = 0.
        if w > 0: m = s.hand_to(D, X, "R", p, h, w) * (w > .95)
        q, g = s.palm(D, X, "R"); M = between(h, d) if h @ d < .9999 else np.eye(3); way = unit(g * (1 - w) + (M @ g if h @ d > -.9 else d) * w); s.W.append((q, way)); k = keyed(s.two, t)[0]
        if k > 0: m = max(m, s.hand_to(D, X, "L", q + way * keyed(s.off, t)[0], unit(g * (1 - w) + h * w), k) * (k > .95))
        return m
