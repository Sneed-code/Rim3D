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
    if "Spear" in kind and np.linalg.norm(X[I["hand_l"]] - p) > .2: line = unit((X[I["hand_l"]] + X[I["middle_01_l"]]) / 2 - p); way = line * (1 if line @ way > 0 else -1)  # (the point is where the main thumb is, whichever hand is ahead)
    return p, way


def shape(kind): return next(s[1:] for s in SHAPE if s[0] in kind)


def arm_to(D, X, d, move, fwd, side, mix, shaft=None, last=None):
    """The hand where `move` puts it, with the elbow and wrist people have."""
    u, f, h = (I[f"{b}_{d}"] for b in ("upperarm", "lowerarm", "hand")); l1, l2 = np.linalg.norm(X[f] - X[u]), np.linalg.norm(X[h] - X[f]); R, to, frm = move
    want = to + R @ (X[h] - frm); F, P = hand(X, d); out = (ctypes.c_double * 15)()
    best = None; none = ctypes.c_double(0)
    for by in (0, -20, 20, -40, 40) if shaft is not None else (0,):  # a second hand may turn about the shaft it holds
        S = rot(shaft, by) if by else np.eye(3)
        L.arm_step(arr([X[u], want, S @ R @ F, S @ R @ P, UP, fwd, side, X[f]]), ctypes.c_double(l1), ctypes.c_double(l2), int(d == "r"), ctypes.c_double(mix), out, None, none)
        if best is None or out[14] + .1 * abs(by) < best: best = out[14] + .1 * abs(by); o = np.array(out); T = S
    if last is not None:  # the elbow swings round, it never jumps
        L.arm_step(arr([X[u], want, T @ R @ F, T @ R @ P, UP, fwd, side, X[f]]), ctypes.c_double(l1), ctypes.c_double(l2), int(d == "r"), ctypes.c_double(mix), out, last, ctypes.c_double(600 / FPS)); o = np.array(out)
    elbow, wrist, F2, P2 = o[:12].reshape(4, 3)
    a = lambda f, p: np.stack([f, unit(p - f * (p @ f)), np.cross(f, unit(p - f * (p @ f)))], 1)
    Rh = a(F2, P2) @ a(F, P).T
    about(D, X, u, between(X[f] - X[u], elbow - X[u]), X[u].copy()); about(D, X, f, between(X[h] - X[f], wrist - X[f]), X[f].copy())
    Rh = Rh @ np.eye(3); cur = hand(X, d); Rn = a(F2, P2) @ a(*cur).T; about(D, X, h, Rn, X[h].copy()); return o[12:]


def frame(f, w): return np.stack([w, unit(f - w * (f @ w)), np.cross(w, unit(f - w * (f @ w)))], 1)


def part(R, k):
    """A share of a turn."""
    a = np.degrees(np.arccos(np.clip((np.trace(R) - 1) / 2, -1, 1))); ax = np.array([R[2, 1] - R[1, 2], R[0, 2] - R[2, 0], R[1, 0] - R[0, 1]])
    return rot(unit(ax), a * k) if a > .01 and np.linalg.norm(ax) > 1e-6 else np.eye(3)


# A stagger that cuts a swing off (WeaponDrawSubsystem's ride): per second onto the ride; how long the weapon stays where the blow left it, and its way back to the guard.
ON, STAY, HOME = 8., .12, .6


class Ride:
    """Both hands stay on a two-handed weapon while its owner reels: it goes with the neck from where the swing was cut off,
    back to the guard. What WeaponDrawSubsystem does in the game."""

    def __init__(s, kind): s.k = kind; s.two = any(t in kind for t in TWO); s.ready = s.at = s.start = s.off = None; s.a = 0.; s.t = 0.; s.e = {}; s.shut = {}

    def __call__(s, f, dt):
        o = f.out[-1]; X, D = o["X"], o["D"]; n = I["neck_01"]
        if s.k == "none": return
        # The fingers stay shut on what they hold (the arm solver's curl), whatever the clip does with them.
        for d in "lr" if s.two else "r":
            h = I[f"hand_{d}"]; F = [i for i in KIDS[h] if i != h]
            if d not in s.shut: s.shut[d] = [(D[h].T @ (X[i] - X[h]), D[h].T @ D[i]) for i in F]
            for i, (x, R) in zip(F, s.shut[d]): X[i] = X[h] + D[h] @ x; D[i] = D[h] @ R
        if not s.two: return
        hit = lambda n: "Stagger" in n or "Flinch" in n; reel = hit(o["name"]) or (not o["name"] and any(hit(m.c["defName"]) for m in f.m)); g, way = held(X, s.k); A = frame(hand(X, "r")[0], way); here = (D[n].T @ (g - X[n]), D[n].T @ A)
        if s.off is None: s.ready = here; s.off = [A.T @ (X[I["hand_l"]] - g)] + [A.T @ x for x in hand(X, "l")]
        if not reel and s.a <= 0:
            if not o["name"]: s.ready = here
            s.at = here; return
        if reel and s.start is None: s.start = s.at or here; s.t = 0.; s.a = 1.; s.e = {}
        s.t += dt; s.a = min(1, s.a + ON * dt) if reel else max(0, s.a - ON * dt)
        if s.a <= 0: s.start = None; return
        k = np.clip((s.t - STAY) / HOME, 0, 1); k = k * k * (3 - 2 * k); a = s.a * s.a * (3 - 2 * s.a)
        P = X[n] + D[n] @ (s.start[0] * (1 - k) + s.ready[0] * k); W = D[n] @ part(s.ready[1] @ s.start[1].T, k) @ s.start[1]
        P = g * (1 - a) + P * a; W = part(W @ A.T, a) @ A; fwd = unit(np.array([o["w"][0], -o["w"][1], 0])); side = np.cross(fwd, UP)
        el = lambda d: s.e.setdefault(d, arr(unit(X[I[f"lowerarm_{d}"]] - (X[I[f"upperarm_{d}"]] + X[I[f"hand_{d}"]]) / 2)))
        pose = lambda f, p: np.stack([f, unit(p - f * (p @ f)), np.cross(f, unit(p - f * (p @ f)))], 1)
        r = arm_to(D, X, "r", (W @ A.T, P, g), fwd, side, a, None, el("r")); g2, _ = held(X, s.k); h = X[I["hand_l"]].copy(); w2 = W[:, 0]
        l = arm_to(D, X, "l", (part(pose(W @ s.off[1], W @ s.off[2]) @ pose(*hand(X, "l")).T, a), h + a * (P + W @ s.off[0] - h), h), fwd, side, a, w2, el("l"))
        o["ride"] = (round(a, 2), *(round(float(100 * v[1]), 1) for v in (r, l)), round(r[2]), round(l[2]))
        if "Spear" in s.k: o["way"] = w2


class Parry:
    def __init__(s, kinds): s.k = kinds; s.p = [None, None]; s.o = [None, None]; s.log = []; s.e = {}; s.met = [False, False]

    def __call__(s, F, rows, before, u, dt, back=7):
        for q in (0, 1):
            r, b = rows[q], before[q]; to, since = r[12], r[13]
            if to >= 0: to = to + 1 - u
            if since >= 0: since = since - 1 + u if since > 0 else 0
            if s.k[q] == "none" or (to < 0 and since < 0 and s.p[q] is None): continue
            if s.p[q] is None: s.p[q] = ctypes.c_void_p(L.parry_new()); s.e = {}; s.met[q] = False
            s.met[q] |= since >= 0
            el = lambda who, d, Z: s.e.setdefault((who, d), arr(unit(Z[I[f"lowerarm_{d}"]] - (Z[I[f"upperarm_{d}"]] + Z[I[f"hand_{d}"]]) / 2)))
            me, foe = F[q].out[-1], F[1 - q].out[-1]; X, D = me["X"], me["D"]; Y, E = foe["X"], foe["D"]; fwd = unit((Y[I["pelvis"]] - X[I["pelvis"]]) * [1, 1, 0]); side = np.cross(fwd, UP)
            g, way = held(X, s.k[q]); ab, be, ra = shape(s.k[q]); F1, P1 = hand(X, "r"); two = any(t in s.k[q] for t in TWO)
            # The other hand's place on the weapon stays what it was as the parry began: the game holds it there (PinHands); a clip lets go.
            A = frame(F1, way)
            if two and s.o[q] is None:
                s.o[q] = [A.T @ (X[I["hand_l"]] - g)] + [A.T @ x for x in hand(X, "l")]
                # A spear's hold in the game: the other hand half a metre further to the point (MeleeWeapons.json "hold"), whatever the clip does.
                if "Spear" in s.k[q]: s.o[q][0][0] += .5 - ((X[I["hand_l"]] + X[I["middle_01_l"]]) / 2 - g) @ way
            O = [g + A @ s.o[q][0], A @ s.o[q][1], A @ s.o[q][2]] if two else [X[I["hand_l"]], *hand(X, "l")]
            if s.k[1 - q] == "none":
                d = max("lr", key=lambda d: -np.linalg.norm(Y[I[f"hand_{d}"]] - X[I["spine_03"]])); fa, fb, fr = Y[I[f"lowerarm_{d}"]], Y[I[f"middle_01_{d}"]] + .04 * unit(Y[I[f"middle_01_{d}"]] - Y[I[f"lowerarm_{d}"]]), .045
            else: d = "r"; c, w = held(Y, s.k[1 - q]); fa, fb, fr = c, c + w * shape(s.k[1 - q])[0], shape(s.k[1 - q])[2]
            l1, l2 = np.linalg.norm(X[I["lowerarm_r"]] - X[I["upperarm_r"]]), np.linalg.norm(X[I["hand_r"]] - X[I["lowerarm_r"]]); out = (ctypes.c_double * 38)()
            L.parry_step(s.p[q], arr([g, way, X[I["hand_r"]], F1, P1, *O, X[I["upperarm_l"]], X[I["upperarm_r"]], X[I["spine_01"]], X[I["spine_03"]], X[I["head"]], UP, fwd, side, fa, fb, Y[I[f"upperarm_{d}"]], Y[I[f"hand_{d}"]], *hand(Y, d), *[Y[I["hand_l"]], *hand(Y, "l")], Y[I["upperarm_l"]], Y[I["upperarm_r"]], Y[I["spine_01"]], Y[I["spine_03"]], Y[I["head"]]]),
                         arr([ab, be, ra, 1, two, l1, l2, fr, d == "r", any(t in s.k[1 - q] for t in TWO), np.linalg.norm(Y[I[f"lowerarm_{d}"]] - Y[I[f"upperarm_{d}"]]), np.linalg.norm(Y[I[f"hand_{d}"]] - Y[I[f"lowerarm_{d}"]])]), *map(ctypes.c_double, (dt, to, since, back)), out); o = np.array(out); v = o[:21].reshape(7, 3); w, wd, fd, twist, bow, sink = o[21:27]; G = o[29:].reshape(3, 3)
            if w <= 0: s.p[q], s.o[q] = (None, None) if to < 0 and since < 0 else (s.p[q], s.o[q]); continue
            # The attacker's arm, both on a two-hander.
            R = rot(v[5], fd); Rg = lambda p: v[4] + R @ (p - v[3]); yf = -fwd; k = 0; hh = Y[I[f"hand_{d}"]].copy(); oh = Y[I["hand_l"]].copy()
            if fd > .01 or np.linalg.norm(v[4] - v[3]) > .001:
                k = min(1, np.linalg.norm(v[4] - v[3]) * 5 + fd / 30)
                arm_to(E, Y, d, (R, v[4], v[3]), yf, np.cross(yf, UP), k, None, el(1, d, Y))
                if any(t in s.k[1 - q] for t in TWO): arm_to(E, Y, "l", (R, v[4], v[3]), yf, np.cross(yf, UP), k, None, el(1, "l", Y))
            # The body goes into it, then the arms.
            feet = X[[I["foot_l"], I["foot_r"]]].copy(); knees = X[[I["calf_l"], I["calf_r"]]].copy()
            X[1:] -= UP * sink; dirs = [unit(np.cross(X[I[f"calf_{e}"]] - X[I[f"thigh_{e}"]], X[I[f"foot_{e}"]] - X[I[f"calf_{e}"]])) for e in "lr"]
            for e in (0, 1): t = I[f"thigh_{'lr'[e]}"]; F[q].b.leg_to(D, X, e, feet[e], knees[e] - (X[t] + feet[e]) / 2)
            F[q].fix(D, X); g0, _ = held(X, s.k[q])
            for n in ("spine_01", "spine_02", "spine_03"): about(D, X, I[n], rot(np.cross(fwd, side), twist / 3) @ rot(np.cross(UP, fwd), bow / 3), X[I[n]].copy())
            # The hands were carried by the body: the move is from where they are now to where the rule wants them.
            RB = np.eye(3); g1, w1 = held(X, s.k[q]); Rw = rot(v[2], wd); want = v[1] + Rw @ (g - v[0]); wv = Rw @ way; f1, p1 = hand(X, "r"); fr2 = lambda f, w: np.stack([w, unit(f - w * (f @ w)), np.cross(w, unit(f - w * (f @ w)))], 1)
            M = fr2(Rw @ F1, wv) @ fr2(f1, w1).T; rep = arm_to(D, X, "r", (M, want, g1), fwd, side, w, None, el(0, "r", X)); left = [0, 0, 0]
            g2, w2 = held(X, s.k[q])
            if o[27]: h = X[I["hand_l"]].copy(); Fg, Pg = hand(X, "l"); Rg2 = rot(G[2], o[28]); a = lambda f, p: np.stack([f, unit(p - f * (p @ f)), np.cross(f, unit(p - f * (p @ f)))], 1); left = arm_to(D, X, "l", (a(Rg2 @ O[1], Rg2 @ O[2]) @ a(Fg, Pg).T, G[1], h), fwd, side, w, None, el(0, "l", X))
            if two: 
                wl = float(w) if "Spear" in s.k[q] and not s.met[q] else min(1, 5 * w); A = frame(Rw @ F1, wv); a = lambda f, p: np.stack([f, unit(p - f * (p @ f)), np.cross(f, unit(p - f * (p @ f)))], 1); h = X[I["hand_l"]].copy()
                left = arm_to(D, X, "l", (part(a(A @ s.o[q][1], A @ s.o[q][2]) @ a(*hand(X, "l")).T, wl), h + wl * (want + A @ s.o[q][0] - h), h), fwd, side, w, w2, el(0, "l", X))
            # Both hands are on a shaft: read off two hands that close together its way wobbles, so it is told.
            if "Spear" in s.k[q]: w2 = me["way"] = wv
            c, wy = held(Y, s.k[1 - q]) if s.k[1 - q] != "none" else (Rg(fa), unit(Rg(fb) - Rg(fa))); ln = np.linalg.norm(fb - fa)
            if "Spear" in s.k[1 - q] and k: wy = foe["way"] = unit(wy * (1 - k) + unit(Rg(fb) - Rg(fa)) * k)
            gap = min(np.linalg.norm(g2 + w2 * a - (c + wy * b)) for a in np.linspace(0, ab, 40) for b in np.linspace(0, ln, 40)) - ra - fr
            seg = lambda p, w, r, l, Z: max(0, max(rad + r - min(np.linalg.norm(p + w * t - (a + (b - a) * u)) for t in np.linspace(.12, l, 40) for u in np.linspace(0, 1, 6))
                      for a, b, rad in ((Z[I["spine_01"]], Z[I["spine_03"]], .13), (Z[I["spine_03"]], (Z[I["upperarm_l"]] + Z[I["upperarm_r"]]) / 2, .13), (Z[I["neck_01"]], Z[I["head"]] + .12 * UP, .09), (Z[I["upperarm_l"]], Z[I["upperarm_r"]], .07))))
            into = [round(100 * float(x), 1) for x in (seg(g2, w2, ra, ab, X), seg(g2, w2, ra, ab, Y), seg(c, wy, fr, ln, X), seg(c, wy, fr, ln, Y))] if w > .5 else [0] * 4
            s.log.append(dict(me_me=into[0], me_foe=into[1], foe_me=into[2], foe_foe=into[3], q=q, f=len(F[q].out) - 1, to=round(to, 1), since=round(since, 1), w=round(float(w), 2), gap=round(float(100 * gap), 1), short=round(float(100 * max(rep[1], left[1])), 1), wrist=round(rep[2]), left=round(left[2]), off=round(np.degrees(np.arccos(np.clip(w2 @ wv, -1, 1)))), tip=(g2 + w2 * ab - X[I["spine_03"]]).round(2).tolist(), foe=round(fd)))
            me["touch"] = v[6].copy(); me["clash"] = rows[q][13] >= 0 > before[q][13] and u < .6


def run(path, who=("man", "tallman"), feet=True, table=None, back=7):
    global L
    L = L or lib(); j = json.load(open(path)); rows = j["steps"]; table = table or clips(); F = [Fighter(Body2(n), w, table, feet) for n, w in zip(who, j["weapons"])]; P = Parry(j["weapons"]); R = [Ride(k) for k in j["weapons"]]; per = FPS // 30
    for i in range(1, len(rows)):
        for a in range(per):
            for k, f in enumerate(F): f.frame(rows[i][k], rows[i - 1][k], (a + 1) / per, 1 / FPS)
            for r, f in zip(R, F): r(f, 1 / FPS)
            P(F, rows[i], rows[i - 1], (a + 1) / per, 1 / FPS, back)
    return j, F, P


if __name__ == "__main__":
    for l in run(sys.argv[1])[2].log: print(*(f"{k} {v}" for k, v in l.items()))
