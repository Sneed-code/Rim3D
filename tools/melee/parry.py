"""The drawn parry on two bodies of stage.py, through the game's own rule (ColonySim/ParryArm.h). run(duel.json) = stage.run
with it. python3 parry.py duel.json: per parry, what a person would see wrong (short arms, bent wrists, weapons apart)."""
import ctypes, sys
from stage import *
import stage

SO = WORK + "/parry.so"
# How far a weapon runs from the grip's middle to its tip and to its other end, its half thickness (film.py's shapes, metres).
SHAPE = (("Spear", 1.1, .9, .015), ("ammer", .86, .55, .02), ("Mace", .64, .08, .02), ("Club", .64, .08, .02), ("Longsword", 1.1, .21, .008), ("Mono", 1.1, .21, .008), ("", .72, .13, .008))
UP = np.array([0., 0, 1]); KIDS = {i: [n for n in range(N) if i in (lambda p: p)([a for a in iter(lambda q=[n]: q.__setitem__(0, PAR[q[0]]) or q[0], -1)] + [n])] for i in range(N)}


def lib():
    src = REPO + "/game/Plugins/ColonySim/Source/ColonySim"; files = [src + "/Private/ParryArm.cpp", src + "/Private/ArmPose.cpp", HERE + "/parry_api.cpp"]
    if not os.path.exists(SO) or os.path.getmtime(SO) < max(map(os.path.getmtime, files + [src + "/Public/ColonySim/ParryArm.h"])):
        assert os.system(f"g++ -std=c++20 -O2 -shared -fPIC -I{src}/Public {' '.join(files)} -o {SO}") == 0
    L = ctypes.CDLL(SO); L.parry_new.restype = ctypes.c_void_p; return L


L = None
arr = lambda v: (ctypes.c_double * np.size(v))(*np.asarray(v, "f8").ravel())
unit = lambda v: v / max(1e-9, np.linalg.norm(v))


def rot(axis, deg):
    a = np.radians(deg); k = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]]); return np.eye(3) + np.sin(a) * k + (1 - np.cos(a)) * k @ k


def hand(X, d):
    g = lambda n: X[I[f"{n}_{d}"]]; f = unit(g("middle_01") - g("hand")); p = np.cross(f, g("index_01") - g("pinky_01")); p = unit(p) * (1 if d == "l" else -1)
    curl = g("middle_03") - g("middle_01"); return f, p if p @ curl > 0 else -p


def about(D, X, bone, R, at):
    for n in KIDS[bone]: X[n] = at + R @ (X[n] - at); D[n] = R @ D[n]


def held(X, kind):
    p, way = grip(X)
    if "Spear" in kind and np.linalg.norm(X[I["hand_l"]] - p) > .3: way = unit((X[I["hand_l"]] + X[I["middle_01_l"]]) / 2 - p)
    return p, way


def shape(kind): return next(s[1:] for s in SHAPE if s[0] in kind)


def arm_to(D, X, d, move, fwd, side, mix):
    """The hand where `move` puts it, with the elbow and wrist people have."""
    u, f, h = (I[f"{b}_{d}"] for b in ("upperarm", "lowerarm", "hand")); l1, l2 = np.linalg.norm(X[f] - X[u]), np.linalg.norm(X[h] - X[f]); R, to, frm = move
    want = to + R @ (X[h] - frm); F, P = hand(X, d); out = (ctypes.c_double * 15)()
    L.arm_step(arr([X[u], want, R @ F, R @ P, UP, fwd, side, X[f]]), ctypes.c_double(l1), ctypes.c_double(l2), int(d == "r"), ctypes.c_double(mix), out); o = np.array(out)
    elbow, wrist, F2, P2 = o[:12].reshape(4, 3)
    a = lambda f, p: np.stack([f, unit(p - f * (p @ f)), np.cross(f, unit(p - f * (p @ f)))], 1)
    Rh = a(F2, P2) @ a(F, P).T
    about(D, X, u, between(X[f] - X[u], elbow - X[u]), X[u].copy()); about(D, X, f, between(X[h] - X[f], wrist - X[f]), X[f].copy())
    Rh = Rh @ np.eye(3); cur = hand(X, d); Rn = a(F2, P2) @ a(*cur).T; about(D, X, h, Rn, X[h].copy()); return o[12:]


class Parry:
    def __init__(s, kinds): s.k = kinds; s.p = [None, None]; s.log = []

    def __call__(s, F, rows, before, u, dt, back=12):
        for q in (0, 1):
            r, b = rows[q], before[q]; to, since = r[12], r[13]
            if to >= 0: to = to + 1 - u
            if since >= 0: since = since - 1 + u if since > 0 else 0
            if s.k[q] == "none" or (to < 0 and since < 0 and s.p[q] is None): continue
            if s.p[q] is None: s.p[q] = ctypes.c_void_p(L.parry_new())
            me, foe = F[q].out[-1], F[1 - q].out[-1]; X, D = me["X"], me["D"]; Y, E = foe["X"], foe["D"]; fwd = unit((Y[I["pelvis"]] - X[I["pelvis"]]) * [1, 1, 0]); side = np.cross(fwd, UP)
            g, way = held(X, s.k[q]); ab, be, ra = shape(s.k[q]); F1, P1 = hand(X, "r"); two = any(t in s.k[q] for t in TWO)
            if s.k[1 - q] == "none":
                d = max("lr", key=lambda d: -np.linalg.norm(Y[I[f"hand_{d}"]] - X[I["spine_03"]])); fa, fb, fr = Y[I[f"lowerarm_{d}"]], Y[I[f"middle_01_{d}"]] + .04 * unit(Y[I[f"middle_01_{d}"]] - Y[I[f"lowerarm_{d}"]]), .045
            else: d = "r"; c, w = held(Y, s.k[1 - q]); fa, fb, fr = c, c + w * shape(s.k[1 - q])[0], shape(s.k[1 - q])[2]
            l1, l2 = np.linalg.norm(X[I["lowerarm_r"]] - X[I["upperarm_r"]]), np.linalg.norm(X[I["hand_r"]] - X[I["lowerarm_r"]]); out = (ctypes.c_double * 24)()
            off = (X[I["hand_l"]] + X[I["middle_01_l"]]) / 2
            L.parry_step(s.p[q], arr([g, way, F1, P1, off, X[I["upperarm_l"]], X[I["upperarm_r"]], X[I["spine_01"]], X[I["spine_03"]], X[I["head"]], UP, fwd, side, fa, fb, Y[I[f"upperarm_{d}"]]]),
                         arr([ab, be, ra, 1, two, l1, l2, fr]), *map(ctypes.c_double, (dt, to, since, back)), out); o = np.array(out); v = o[:18].reshape(6, 3); w, wd, fd, twist, bow, sink = o[18:]
            if w <= 0: s.p[q] = None if to < 0 and since < 0 else s.p[q]; continue
            # The attacker's arm, both on a two-hander.
            R = rot(v[4], fd); Rg = lambda p: v[3] + R @ (p - v[3])
            if fd > .01:
                about(E, Y, I[f"upperarm_{d}"], R, v[3])
                if any(t in s.k[1 - q] for t in TWO): yf = -fwd; arm_to(E, Y, "l", (R, v[3], v[3]), yf, np.cross(yf, UP), 0.)
            # The body goes into it, then the arms.
            feet = X[[I["foot_l"], I["foot_r"]]].copy(); knees = X[[I["calf_l"], I["calf_r"]]].copy()
            X[1:] -= UP * sink; dirs = [unit(np.cross(X[I[f"calf_{e}"]] - X[I[f"thigh_{e}"]], X[I[f"foot_{e}"]] - X[I[f"calf_{e}"]])) for e in "lr"]
            for e in (0, 1): t = I[f"thigh_{'lr'[e]}"]; F[q].b.leg_to(D, X, e, feet[e], knees[e] - (X[t] + feet[e]) / 2)
            F[q].fix(D, X); g0, _ = held(X, s.k[q])
            for n in ("spine_01", "spine_02", "spine_03"): about(D, X, I[n], rot(np.cross(fwd, side), twist / 3) @ rot(np.cross(UP, fwd), bow / 3), X[I[n]].copy())
            # The hands were carried by the body: the move is from where they are now to where the rule wants them.
            RB = np.eye(3); g1, w1 = held(X, s.k[q]); Rw = rot(v[2], wd); want = v[1] + Rw @ (g - v[0]); wv = Rw @ way; f1, p1 = hand(X, "r"); fr2 = lambda f, w: np.stack([w, unit(f - w * (f @ w)), np.cross(w, unit(f - w * (f @ w)))], 1)
            M = fr2(Rw @ F1, wv) @ fr2(f1, w1).T; rep = arm_to(D, X, "r", (M, want, g1), fwd, side, w); left = [0, 0, 0]
            g2, w2 = held(X, s.k[q])
            if two: M2 = fr2(hand(X, "r")[0], w2) @ fr2(f1, w1).T; left = arm_to(D, X, "l", (M2, g2, g1), fwd, side, w)
            c, wy = held(Y, s.k[1 - q]) if s.k[1 - q] != "none" else (Rg(fa), unit(Rg(fb) - Rg(fa))); ln = np.linalg.norm(fb - fa)
            gap = min(np.linalg.norm(g2 + w2 * a - (c + wy * b)) for a in np.linspace(0, ab, 40) for b in np.linspace(0, ln, 40)) - ra - fr
            s.log.append(dict(q=q, f=len(F[q].out) - 1, to=round(to, 1), since=round(since, 1), w=round(w, 2), gap=round(100 * gap, 1), short=round(100 * max(rep[1], left[1]), 1), wrist=round(max(rep[2], left[2])), off=round(np.degrees(np.arccos(np.clip(w2 @ wv, -1, 1)))), tip=(g2 + w2 * ab - X[I["spine_03"]]).round(2).tolist(), foe=round(fd)))
            me["touch"] = v[5]


def run(path, who=("man", "tallman"), feet=True, table=None, back=12):
    global L
    L = L or lib(); j = json.load(open(path)); rows = j["steps"]; table = table or clips(); F = [Fighter(Body2(n), w, table, feet) for n, w in zip(who, j["weapons"])]; P = Parry(j["weapons"]); per = FPS // 30
    for i in range(1, len(rows)):
        for a in range(per):
            for k, f in enumerate(F): f.frame(rows[i][k], rows[i - 1][k], (a + 1) / per, 1 / FPS)
            P(F, rows[i], rows[i - 1], (a + 1) / per, 1 / FPS, back)
    return j, F, P


if __name__ == "__main__":
    for l in run(sys.argv[1])[2].log: print(l)
