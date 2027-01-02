"""A melee duel recorded from the sim (Tools/duel) as the game draws it: which clip each body shows, how clips blend into
one another (PawnActor.cpp UpdateMotionClip), the feet rule (FootPlant.h). Bodies: tools/mocap/pair (setup.sh, extract.py)."""
import ctypes, json, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../mocap/pair"))
from paths import REPO, WORK
import cast
from body import BONES, PAR
from pose import MAP, CHILD, between, frame, I
import shoulders

FPS = 60
N = len(BONES)
# PawnActor.cpp PawnMotion*: seconds.
IN, FOLLOW, CARRY_ON, FLOW, OUT, SETTLE, REACT = .15, .16, .08, .24, .25, .6, .5
TURN, YAW, LAG = np.radians(720), 20., np.radians(30)  # PawnTurnRate, PawnDrawnYawRate, PawnDrawnYawMaxLag
UPPER = [b for b in range(N) if any(k in BONES[b] for k in ("spine", "neck", "head", "clavicle", "arm", "hand", "thumb", "index", "middle", "ring", "pinky"))]
LEGS = [b for b in range(N) if any(k in BONES[b] for k in ("thigh", "calf", "foot", "ball"))]
# The legs that walk under an upper-body clip, as the game's gait does: one stride of a recorded walk (its frames, m/s).
WALK, STRIDE, PACE = "PairHoldHandsWalk", (4, 61), .5
RIG = np.load(WORK + "/clips/Rig.npz")
RN = {str(n): i for i, n in enumerate(RIG["names"])}


def mats_to_quats(m):
    m = np.asarray(m); q = np.empty(m.shape[:-2] + (4,)); t = m[..., 0, 0] + m[..., 1, 1] + m[..., 2, 2]
    K = np.zeros(m.shape[:-2] + (4, 4))
    K[..., 0, 0] = t
    for a, (i, j) in enumerate(((2, 1), (0, 2), (1, 0))):
        K[..., 0, a + 1] = K[..., a + 1, 0] = m[..., i, j] - m[..., j, i]
        for b in range(3):
            K[..., a + 1, b + 1] = m[..., a, b] + m[..., b, a] - (t if a == b else 0)
    w, v = np.linalg.eigh(K)
    return v[..., :, -1]


def quat_mats(q):
    q = q / np.linalg.norm(q, axis=-1, keepdims=True); w, x, y, z = np.moveaxis(q, -1, 0)
    return np.stack([np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)], -1),
                     np.stack([2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)], -1),
                     np.stack([2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)], -1)], -2)


def mix(a, b, w):
    s = np.sign((a * b).sum(-1, keepdims=True)); s[s == 0] = 1
    q = a * (1 - w) + b * s * w
    return q / np.linalg.norm(q, axis=-1, keepdims=True)


class Body:
    """A dressed body and every clip put on it."""

    def __init__(s, name):
        s.b = cast.who(name); s.clips = {}; H = s.b["head"]; H0 = RIG["H0"]
        s.src = [RN.get(MAP.get(b, ""), -1) for b in BONES]; s.A = []
        for i, b in enumerate(BONES):
            A = np.eye(3); base, _, sd = b.rpartition("_")
            if s.src[i] >= 0:
                if base in CHILD and base != "foot":
                    c = f"{CHILD[base]}_{sd}"; A = between(H[I[c]] - H[i], H0[RN[MAP[c]]] - H0[s.src[i]])
                elif base == "hand" or base[:-3] in ("index", "middle", "ring", "pinky", "thumb"):
                    g = lambda P, q: (P[q("middle_01_")] - P[q("hand_")], P[q("index_01_")] - P[q("pinky_01_")])
                    t = g(H, lambda x: I[x + sd]); o = g(H0, lambda x: RN[MAP[x + sd]]); A = frame(*o, 0) @ frame(*t, 0).T
                    if base[:-3] in ("index", "middle", "ring", "pinky"):
                        nx = f"{base[:-1]}{int(base[-1]) + 1}_{sd}"
                        A = between(A @ (H[I[nx]] - H[i]), H0[RN[MAP[nx]]] - H0[s.src[i]]) @ A if nx in I else s.A[I[f"{base[:-1]}2_{sd}"]]
            s.A.append(A)
        s.flat = [H[I[f"{b}_{d}"]][2] for b in ("foot", "ball") for d in "lr"]
        s.k = H[I["pelvis"]][2] / H0[RN["Hips"]][2]
        s.leg = [np.linalg.norm(H[I[f"thigh_{d}"]] - H[I[f"calf_{d}"]]) + np.linalg.norm(H[I[f"calf_{d}"]] - H[I[f"foot_{d}"]]) for d in "lr"]

    def has(s, n): return n in s.clips or any(os.path.exists(f"{WORK}/clips/{m}.npz") for m in (n, n.replace("InPlace", "")))

    def clip(s, n):
        """Turns relative to the parent, frames x bones, and the hips' path (metres on this body)."""
        if n not in s.clips:
            f = f"{WORK}/clips/{n}.npz"; z = np.load(f if os.path.exists(f) else f.replace("InPlace", "")); names = {str(x): i for i, x in enumerate(z["names"])}; R = z["R"].astype("f8"); D = np.empty((len(R), N, 3, 3))
            for i in range(N):
                D[:, i] = R[:, names[str(RIG["names"][s.src[i]])]] @ RIG["R0"][s.src[i]].T @ s.A[i] if s.src[i] >= 0 else (np.eye(3) if PAR[i] < 0 else D[:, PAR[i]])
            hips = z["P"][:, names["Hips"]].astype("f8") * s.k
            for f in range(len(D)): D[f] = shoulders.ease(s.b["head"], D[f], s.stand(D[f], hips[f]))[0]
            L = D.copy()
            for i in range(N):
                if PAR[i] >= 0: L[:, i] = np.swapaxes(D[:, PAR[i]], 1, 2) @ D[:, i]
            s.clips[n] = (mats_to_quats(L), hips)
        return s.clips[n]

    def at(s, n, t, loop=False):
        q, h = s.clip(n); f = t * 30; last = len(q) - 1
        f = f % last if loop else max(0, min(last, f)); i = int(f); j = min(i + 1, last); u = f - i
        return mix(q[i], q[j], u), h[i] * (1 - u) + h[j] * u

    def stand(s, D, hip):
        """The joints of a body whose bones are turned so in the world."""
        X = np.empty((N, 3)); H = s.b["head"]; ip = I["pelvis"]
        for n in range(N): p = PAR[n]; X[n] = hip if n == ip else (hip * [1, 1, 0] if p < 0 else X[p] + D[p] @ (H[n] - H[p]))
        return X

    def fk(s, q, hip):
        L = quat_mats(q); D = np.empty((N, 3, 3)); X = np.empty((N, 3)); H = s.b["head"]; ip = I["pelvis"]
        for n in range(N):
            p = PAR[n]
            D[n] = L[n] if p < 0 else D[p] @ L[n]
            X[n] = hip if n == ip else (hip * [1, 1, 0] if p < 0 else X[p] + D[p] @ (H[n] - H[p]))
        return D, X

    def leg_to(s, D, X, side, ankle, knee_way):
        """Two-bone reach, the knee the way given, that keeps the foot's own turn."""
        a, k, f = (I[f"{b}_{'lr'[side]}"] for b in ("thigh", "calf", "foot")); ball = I[f"ball_{'lr'[side]}"]
        l1, l2 = np.linalg.norm(X[k] - X[a]), np.linalg.norm(X[f] - X[k]); v = ankle - X[a]; d = min(np.linalg.norm(v), (l1 + l2) * .9995); u = v / np.linalg.norm(v)
        bend = knee_way - u * (knee_way @ u)
        bend /= np.linalg.norm(bend); c = (l1 * l1 + d * d - l2 * l2) / (2 * l1 * d); c = max(-1, min(1, c))
        knee = X[a] + u * (l1 * c) + bend * (l1 * np.sqrt(1 - c * c)); foot = X[a] + u * d
        D[a] = between(X[k] - X[a], knee - X[a]) @ D[a]; D[k] = between(X[f] - X[k], foot - knee) @ D[k]
        X[ball] += foot - X[f]; X[k] = knee; X[f] = foot


class Vec(ctypes.Structure): _fields_ = [("x", ctypes.c_float), ("y", ctypes.c_float), ("z", ctypes.c_float)]


def planter():
    so = WORK + "/fp.so"; src = REPO + "/game/Plugins/ColonySim/Source/ColonySim"
    files = [src + "/Private/FootPlant.cpp", HERE + "/api.cpp", src + "/Public/ColonySim/FootPlant.h"]
    if not os.path.exists(so) or os.path.getmtime(so) < max(map(os.path.getmtime, files)):
        assert os.system(f"g++ -std=c++20 -O2 -shared -fPIC -I{src}/Public {files[0]} {files[1]} -o {so}") == 0
    L = ctypes.CDLL(so); L.plant_new.restype = ctypes.c_void_p; return L


class Feet:
    lib = None

    def __init__(s):
        Feet.lib = Feet.lib or planter(); s.p = ctypes.c_void_p(Feet.lib.plant_new())

    def __call__(s, points, leg, flat, size, dt, on, begin=None):
        buf = (ctypes.c_float * 24)(*np.asarray(points, "f4").ravel()); lg = (ctypes.c_float * 2)(*leg); fl = (ctypes.c_float * 4)(*flat); out = (ctypes.c_float * 16)()
        bg = (ctypes.c_float * 6)(*np.asarray(begin, "f4").ravel()) if begin is not None else None
        Feet.lib.plant_step(s.p, buf, lg, fl, ctypes.c_float(size), ctypes.c_float(dt), int(on), bg, out)
        o = np.array(out); return o[:6].reshape(2, 3), o[6], bool(o[7]), int(o[8]), int(o[9]), o[10:].reshape(2, 3)


IDLE = {"one": "ProSwordAndShieldSwordAndShieldIdle", "two": "GreatSwordGreatSwordIdle", "axe": "ProMeleeAxeStandingIdle", "fist": "BoxingGuard"}
TWO = ("Zeushammer", "Longsword", "BreachAxe", "Monosword", "Spear")


def stance(weapon): return IDLE["fist" if weapon == "none" else "two" if any(t in weapon for t in TWO) else "one"]


def clips(path=None):
    d = json.load(open(path or REPO + "/data/defs/MotionClips/MotionClips.json")); return {c["defName"]: c for c in d}


def take(c):
    n = c["anim"].split("/")[-1]; return n[2:] if n.startswith("A_") else n


class Shown:
    __slots__ = ("c", "t", "w", "to", "rate", "play", "upper")


class Fighter:
    """What PawnActor and the anim instance do with one body, frame by frame."""

    def __init__(s, body, weapon, table, feet=True):
        s.b = body; s.idle = stance(weapon); s.table = table; s.on = feet; s.feet = Feet() if feet else None; s.m = []; s.cur = None; s.time = 0.; s.T = 0.; s.last = None; s.active = False; s.left = 0.; s.out = []; s.yaw = None; s.step = 0.; s.gait = 0.

    def frame(s, row, before, u, dt):
        name, t, rate, upper = row[4], row[5], row[6], row[7]
        if before and before[4] == name and before[5] <= t: t = before[5] + (t - before[5]) * u
        c = s.table.get(name); top = s.m[-1] if s.m else None
        if c is not None and not s.b.has(take(c)): c = None  # a clip that only Unreal has (the ragdoll get-ups)
        if c is None:
            if s.cur is not None and top:
                attack = s.cur["kind"] == "Attack"; top.to = 0; hurt = any(k in s.cur["defName"] for k in ("Flinch", "Stagger")); top.rate = 1 / (SETTLE if attack else REACT if hurt else OUT); top.play = 0 if attack else top.play
            s.cur = None
        else:
            new = s.cur is not c or (t < s.time - .02 and not c.get("loop")) or top.upper != bool(upper)
            if new:
                blend = IN
                live = [m for m in s.m if m.w > 0]
                if live:
                    blend = FOLLOW; b = s.cur
                    if c["kind"] == "Attack" and b and b["kind"] == "Attack": blend = CARRY_ON if b["anim"] == c["anim"] and abs(b["from"] + b["seconds"] - c["from"]) < .05 else FLOW
                for m in s.m: m.to = 0; m.rate = 1 / blend
                top = Shown(); top.c = c; top.w = 0.; top.to = 1; top.rate = 1 / blend; top.play = rate; top.upper = bool(upper); s.m.append(top); s.cur = c
            top.t = c["from"] + t; top.play = rate
        for m in s.m:
            m.w = m.w + np.clip(m.to - m.w, -dt * m.rate, dt * m.rate)
            if m is not top or c is None: m.t += dt * m.play
        s.m = [m for m in s.m if m.w > 0 or m.to > 0]; s.time = t; s.T += dt
        # The slots' pose: full-body montages over the stance, then the upper body's.
        q, h = s.b.at(s.idle, .07 - .07 * np.cos(2.2 * s.T) if s.idle == IDLE["fist"] else s.T, True)  # (the fists' clip is a block that ends leaning far back: only its first, upright moment is a stance)
        h0 = s.b.clip(s.idle)[1][0]; h = h - h0 * [1, 1, 0]
        legs = 0.
        for up in (False, True):
            L = [m for m in s.m if m.upper == up]; W = sum(m.w for m in L)
            if W <= 0: continue
            acc = q * max(0, 1 - W); hh = h * max(0, 1 - W)
            for m in L:
                a, g = s.b.at(take(m.c), m.t); g = g * [0, 0, 1]; sg = np.sign((a * q).sum(-1, keepdims=True)); sg[sg == 0] = 1; acc = acc + a * sg * m.w; hh = hh + g * m.w
            acc /= np.linalg.norm(acc, axis=-1, keepdims=True); hh = hh / max(1, W)
            if up: q = q.copy(); q[UPPER] = acc[UPPER]
            else: q, h = acc, hh; legs = min(1, W)
        if before is not None: q = s.walk(q, np.subtract(row[:2], before[:2]) * 30, row[2:4], 1 - legs, dt)
        D, X = s.b.fk(q, h)
        at = np.array(row[:2]) if before is None else np.array(before[:2]) * (1 - u) + np.array(row[:2]) * u
        w = np.array(row[2:4]) if before is None else np.array(before[2:4]) * (1 - u) + np.array(row[2:4]) * u
        # The sim's x east, y south; here y north. A clip faces -y.
        yaw = s.turned(np.arctan2(-w[1], w[0]) + np.pi / 2, dt)
        if len(row) > 13 and row[13] is not None:  # a whirl: as far round as the sim has it (UMartialSubsystem::GetWhirlYaw)
            a = row[13] if before is None or before[13] is None else before[13] * (1 - u) + row[13] * u; yaw = s.yaw = s.drawn = -a + np.pi / 2
        up = 0. if len(row) < 13 else row[12] if before is None else before[12] * (1 - u) + row[12] * u  # through the air
        ca, sa = np.cos(yaw), np.sin(yaw); R = np.array([[ca, -sa, 0], [sa, ca, 0], [0, 0, 1]])
        D = R @ D; X = X @ R.T + [at[0], -at[1], up]
        info = dict(name=name, t=t, raw=X[[I["foot_l"], I["foot_r"]]].copy(), low=[X[I[f"foot_{d}"]][2] for d in "lr"], ball=[X[I[f"ball_{d}"]][2] for d in "lr"], phase=row[9])
        if s.on:
            kind = s.cur["defName"] if s.cur else ""
            want = legs > 0 and not any(k in kind for k in ("Roll", "Knock", "GetUp")) if s.cur else (s.left > 0)
            s.left = .6 if s.cur and legs > 0 else max(0, s.left - dt)
            want = want and up < .02 and not (len(row) > 13 and row[13] is not None)
            if want or s.active:
                p = [X[I[f"{b}_{d}"]] for b in ("foot", "ball", "thigh", "calf") for d in "lr"]
                A, drop, s.active, held, steps, K = s.feet(p, s.b.leg, s.b.flat, sum(s.b.leg) / 2, dt, want, s.last if not s.active else None)
                X[1:] -= [0, 0, drop]
                for d in (0, 1): s.b.leg_to(D, X, d, A[d], K[d])
                s.fix(D, X); info["held"] = held; info["steps"] = steps; info["drop"] = drop
        s.last = X[[I["foot_l"], I["foot_r"]]].copy()
        info.update(X=X, D=D, at=at, w=w); s.out.append(info)

    def walk(s, q, v, way, free, dt):
        """Legs no clip holds walk with the body's own speed, forward or back."""
        pace = np.hypot(*v); s.gait += np.clip((free if pace > .15 else 0) - s.gait, -dt / .15, dt / .15)
        if s.gait <= 0 or not os.path.exists(f"{WORK}/clips/{WALK}.npz"): return q
        a, b = STRIDE; s.step = (s.step + np.copysign(pace, np.dot(v, way)) / PACE * dt * 30) % (b - a)
        w = s.b.at(WALK, (a + s.step) / 30)[0]; q = q.copy(); q[LEGS] = mix(q[LEGS], w[LEGS], min(free, s.gait)); return q

    def turned(s, want, dt):
        """PawnActor's facing: turned at PawnTurnRate and drawn as a damped spring after it (PawnDrawnYawRate)."""
        d = lambda a: (a + np.pi) % (2 * np.pi) - np.pi
        if s.yaw is None: s.yaw = s.drawn = want; s.spin = 0.
        s.yaw += np.clip(d(want - s.yaw), -TURN * dt, TURN * dt)
        for _ in range(4): s.spin += (YAW * YAW * d(s.yaw - s.drawn) - 2 * YAW * s.spin) * dt / 4; s.drawn += s.spin * dt / 4
        s.drawn = s.yaw + np.clip(d(s.drawn - s.yaw), -LAG, LAG); return s.drawn

    def fix(s, D, X):
        H = s.b.b["head"]
        for d in "lr":
            f, b = I[f"foot_{d}"], I[f"ball_{d}"]; X[b] = X[f] + D[f] @ (H[b] - H[f])


def run(path, who=("man", "tallman", "giant", "bigman", "man", "tallman"), feet=True, table=None):
    j = json.load(open(path)); rows = j["steps"]; table = table or clips(); F = [Fighter(Body2(n), w, table, feet) for n, w in zip(who, j["weapons"])]
    per = FPS // 30
    for i in range(1, len(rows)):
        for a in range(per):
            for k, f in enumerate(F):
                if len(rows[i - 1][k]) > 23 and rows[i - 1][k][23] and f.out: f.out.append(f.out[-1])  # stands still for a blow (docs/design/hitstop.md)
                else: f.frame(rows[i][k], rows[i - 1][k], (a + 1) / per, 1 / FPS)
    return j, F


_b = {}


def Body2(n):
    if n not in _b: _b[n] = Body(n)
    return _b[n]


def grip(X, D=None):
    """The right palm and the way a blade runs out of it."""
    g = lambda n: X[I[n + "_r"]]
    a, b, h = g("index_01"), g("pinky_01"), g("hand"); way = a - b; palm = (a + b) / 2 * .75 + h * .25
    return palm, way / np.linalg.norm(way)
