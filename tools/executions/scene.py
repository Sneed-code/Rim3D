"""The whole long spear execution as the game would run it, for blowfilm.py and the checks: the killer walks up, turns to the one on the ground,
turns them over with the foot if they aren't face down (shove.py, roll.py), steps round, and drives the spear in (drive.py, victim.py).
All in the frame of the last clip: it begins at 0 s, the killer at the origin facing +x."""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from blow import *
import stage, drive, shove, roll
import man
from man import Man, about, frame
from spear import LENGTH, palm, shaft, unit
from victim import FROM, NAME as PART

CLIP = "Motion_Exec_SpearHeld"
WALKS, NEAR, TURNING = 1.35, .85, 100.      # m/s walking up, m/s in the few steps round; how fast it turns (degrees a second at most)
LEAD = dict(back=.24, side=.30)         # the shove: how long before the touch the body starts to give
ROLLS, TURNS = dict(back="ExecRollBack", side="ExecRollSide"), dict(back="ExecTurnBack", side="ExecTurnSide")


def guard():
    """The stance, spear low: the first frame of the clip. The walk is a recorded one: the game's own isn't to be had in the cloud."""
    z = np.load(f"{stage.WORK}/clips/ExecSpearHeld.npz"); still = lambda x: np.repeat(x[:1], 40, 0); new = f"{stage.WORK}/clips/SpearGuard.{os.getpid()}.npz"; np.savez(new, names=z["names"], P=still(z["P"]), R=still(z["R"]), R0=z["R0"], H0=z["H0"]); os.replace(new, f"{stage.WORK}/clips/SpearGuard.npz")      # several checks at once
    pace = shove.walk(); stage.IDLE["two"] = "SpearGuard"; stage.WALK, stage.STRIDE, stage.PACE = "SpearWalk", (0, 31), pace; stage.LEGS[:] = range(N)


def path(points, pace, dt=1 / 30):
    """Along the points at a walk, gathering speed and slowing down: places, dt apart."""
    p = np.array(points, float); d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]; T = d[-1] / pace + .45; t = np.arange(0, T + dt, dt); v = np.clip(np.minimum(t, T - t) / .45, 0, 1); s = np.cumsum(v); s *= d[-1] / s[-1]
    return np.array([np.interp(s, d, p[:, i]) for i in (0, 1)]).T


class Turner(Fighter):
    def frame(s, row, before, u, dt):   # the push and the step round keep their own feet: the rule that holds a standing foot (FootPlant.cpp) is for blows struck on the spot
        s.on = row[4] not in TURNS.values() and s.feet is not None
        if not s.on: s.active = False
        super().frame(row, before, u, dt)

    def turned(s, want, dt):   # in the turn the clip's own heading leads the body, nothing trails behind it
        if s.cur is None or s.cur["defName"][7:] not in TURNS.values(): return super().turned(want, dt)
        s.yaw = s.drawn = want; s.spin = 0.; return want


KIDS = {}


def arm_to(D, X, d, go, bones=("upperarm_", "lowerarm_", "hand_"), pole=None):
    """A hand (or foot) moved by so much, its turn kept; the elbow stays on its side and bends about its own axis."""
    a, b, h = (I[n + d] for n in bones); K = KIDS.setdefault(bones[0] + d, {q: [j for j in range(N) if within(j, q)] for q in (a, b, h)}); l1, l2 = np.linalg.norm(X[b] - X[a]), np.linalg.norm(X[h] - X[b]); v = X[h] + go - X[a]; far = min(np.linalg.norm(v), (l1 + l2) * .995); u = unit(v)
    n0 = unit(np.cross(X[b] - X[a], X[h] - X[b])); n1 = unit(n0 - u * (n0 @ u)) if pole is None else unit(np.cross(pole, u)); w = np.cross(u, n1); c = np.clip((l1 * l1 + far * far - l2 * l2) / (2 * l1 * far), -1, 1); elbow = X[a] + (u * c + w * np.sqrt(1 - c * c)) * l1; end = X[a] + u * far
    T1, T2 = (frame(q, n1) @ frame(p, n0).T for p, q in ((unit(X[b] - X[a]), unit(elbow - X[a])), (unit(X[h] - X[b]), unit(end - elbow)))); Y, E = X.copy(), D.copy()
    for j in K[a]:
        if j in K[h]: Y[j] = X[j] + end - X[h]
        elif j in K[b]: Y[j] = elbow + T2 @ (X[j] - X[b]); E[j] = T2 @ D[j]
        else: Y[j] = X[a] + T1 @ (X[j] - X[a]); E[j] = T1 @ D[j]
    return E, Y


LEG = "thigh_", "calf_", "foot_"
TRUNK, HEAD_ = ("pelvis", "spine_01", "spine_02", "spine_03", "clavicle_l", "clavicle_r", "neck_01"), ("head",)


class Skin:
    """A share of the skin of a body, by the bones it hangs on: where a body really begins and ends. People are thicker than their bones."""
    def __init__(s, b, step=1):
        s.H = b["head"]; s.v = np.concatenate([p["v"][::step] for p in b["parts"]]).astype(float); s.W = np.concatenate([p["W"][::step] for p in b["parts"]]); s.on = s.W.argmax(1); ok = ~((s.on == I["pelvis"]) & (s.v[:, 2] < .6 * s.H[I["pelvis"]][2])); s.v, s.W, s.on = s.v[ok], s.W[ok], s.on[ok]     # a few points of the feet hang on the hips by mistake

    def at(s, D, X, bones, thick=False):
        q = np.isin(s.on, [I[n] for n in bones]); v, W = s.v[q], s.W[q]; return sum(W[:, [n]] * ((v - s.H[n]) @ D[n].T + X[n]) for n in np.nonzero(W.max(0) > 1e-3)[0])


def soft(x, reach=3, wide=2.5):
    """As much as is needed at every moment, softly in and out."""
    x = np.array([x[max(0, i - reach):i + reach + 1].max() for i in range(len(x))]); g = np.exp(-.5 * (np.arange(-6, 7) / wide) ** 2); return np.convolve(np.pad(x, 6, "edge"), g / g.sum(), "valid")


def swung_leg(D, X, d, by, at="thigh_"):
    """A whole leg let down from the hip (or the shin from the knee) by so many degrees (up, if below 0)."""
    a = I[at + d]; way = X[I["foot_" + d]] - X[a]; T = about(np.cross(way * [1, 1, 0], [0, 0, -1.]), by); D, X, o = D.copy(), X.copy(), X[a].copy()
    for j in range(N):
        if within(j, a): X[j] = o + T @ (X[j] - o); D[j] = T @ D[j]
    return D, X


def leg_drop(S, D, X, d):
    """How far that is for its skin to lie on the ground, wherever it is lowest."""
    by = 0.; a = I["thigh_" + d]
    for _ in range(3): E, Y = swung_leg(D, X, d, by); q = S.at(E, Y, ("calf_" + d, "foot_" + d, "ball_" + d)); i = int(q[:, 2].argmin()); way = unit((Y[I["foot_" + d]] - Y[a]) * [1, 1, 0]); by += math.degrees((q[i, 2] + .01) / max(.25, abs((q[i] - Y[a]) @ way)))
    return float(np.clip(by, -12, 16))


def nod(D, X, by):
    """Neck and head bent back by so many degrees, half in the neck."""
    if by < .1: return D, X
    a, h = I["neck_01"], I["head"]; up = X[h] - X[I["spine_03"]]; ax = np.cross(up * [1, 1, 0], [0, 0, 1.]); D, X = D.copy(), X.copy()
    for at, g in ((a, by * .5), (h, by * .5)):
        T = about(ax, g); o = X[at].copy()
        for j in range(N):
            if within(j, at): X[j] = o + T @ (X[j] - o); D[j] = T @ D[j]
    return D, X


def drawn(a, k): return np.array([-a[1], a[0], a[2]]) * 1.2132 * k      # the clip's man as the body is drawn


def between_frames(m, f): f = float(np.clip(f, 0, len(m.P) - 1)); g = int(f); return m.P[g] + (m.P[min(g + 1, len(m.P) - 1)] - m.P[g]) * (f - g)


def regrip(out, first, k):
    """The hands where the clip has them. A body plays a clip's turns, and arms that aren't as long as the recorded man's end up elsewhere: both hands go back to
    their places, measured from the standing foot, as the game's own hands on a pole do."""
    m = Man("ExecSpearHeld")
    for i in range(first, len(out)):
        t = (i - first) / FPS; C = between_frames(m, t * 30); on = float(np.clip(min((t - .1) / 1., (drive.END - .1 - t) / 1.), 0, 1)); on = on * on * (3 - 2 * on)
        if on <= 0: continue
        D, X = out[i]["D"], out[i]["X"]
        for d, S in (("r", "Right"), ("l", "Left")): D, X = arm_to(D, X, d, (X[I["foot_r"]] + drawn(drive.palms(m, C, S) - C[m.i["RightFoot"]], k) / 1.011 - palm(X, d)) * on)
        out[i]["D"], out[i]["X"] = D, X


def within(j, b):
    while j >= 0 and j != b: j = PAR[j]
    return j == b


class Scene:
    def __init__(s, killer, victim, lies="front"):
        guard(); s.K, s.V, s.how = Body2(killer), Body2(victim), lies; k, v = s.K.k / Body2("man").k, s.V.k / Body2("man").k; s.size, s.part = (k, v), {}
        part = lambda t: s.V.fk(*s.V.at(PART, max(0., t - FROM)))
        out = played(s.K, CLIP, "Spear", .5)[0]; regrip(out, int(.5 * FPS), k); s.hit, s.Rz, s.at, s.mid = drive.place(out, .5, part); s.roll = None
        north = lambda q: np.array([q[0], -q[1]])   # drawn y is north, the sim's is south
        rows = []; stand = lambda p, w, n: rows.extend([[*p, *w, "", 0., 1., 0, 0, 0, 0, 0]] * n)
        def go(points, pace, last):
            q = path(points, pace); w = np.gradient(q, axis=0); w /= np.linalg.norm(w, axis=1)[:, None] + 1e-9; n = len(q); w[0], w[-1] = w[1], w[-2]; near = np.linalg.norm(q - q[-1], axis=1)
            for a, b, m in zip(q, w, near): u = max(0., 1 - m / .55) if last is not None else 0.; x = b * (1 - u) + np.array(last if last is not None else b) * u; rows.append([*a, *(x / np.linalg.norm(x)), "", 0., 1., 0, 0, 0, 0, 0])
        def play(name, p, w):
            c = clips()[name]; side = np.array([-w[1], w[0]])
            for i in range(int(c["seconds"] * 30)): q = c["root"][min(i, len(c["root"]) - 1)]; rows.append([*(np.array(p) + (np.array(w) * q[0] + side * q[1]) * k), *w, name, max(i / 30, 1e-3), 1., 0, 0, 0, 0, 0])
        here = np.array([0., 0.]); ahead = np.array([1., 0.])
        if lies in ("front", "crawl"): go([[1.0, 2.9], [.22, 1.3], [.12, .5], here], WALKS, ahead); stand(here, ahead, 4)
        else:
            s.roll = ROLLS[lies]; w = north((s.Rz @ np.array([1., 0., 0.]))[:2]); side = np.array([-w[1], w[0]])
            r = np.load(f"{stage.WORK}/clips/{TURNS[lies]}_root.npz"); walk, turned = r["path"] * 1.1633 * k, r["way"] - r["way"][0]; ang = math.radians(turned[-1]); turned = turned * (1 + (math.degrees(math.atan2(w[0] * -ahead[1] + w[1] * ahead[0], w @ ahead)) - turned[-1]) / turned[-1])
            to = here - (w * -walk[-1, 1] - side * walk[-1, 0])   # it ends where the execution begins, so that is where it has to start
            go([to - w * 2.6 - side * .9, to - w * 1.2 - side * .25, to], WALKS, w); stand(to, w, 8); s.to, s.w = to, w; s.t_shove = len(rows)
            for i in range(len(walk)): q = math.radians(turned[i]); rows.append([*(to + w * -walk[i, 1] - side * walk[i, 0]), *(w * math.cos(q) - side * math.sin(q)), TURNS[lies], max(i / 30, 1e-3), 1., 0, 0, 0, 0, 0])
        s.t0 = len(rows); play(CLIP, here, ahead); stand(rows[-1][:2], ahead, 30); s.rows = rows; table = clips() | {c: dict(defName="Motion_" + c, kind="Clip", anim="Mocap/A_" + c, seconds=9., **{"from": 0.}) for c in TURNS.values()}; f = s.F = Turner(s.K, "Spear", table, True)
        for i in range(1, len(rows)):
            for a in range(2): f.frame(rows[i], rows[i - 1], (a + 1) / 2, 1 / FPS)
        s.out = f.out; regrip(s.out, int(round((s.t0 - 1) / 30 * FPS)), k); i0 = next((i for i, o in enumerate(s.out) if o["name"] in TURNS.values()), None)
        if i0:   # from where he stopped to where the push begins is one small step of the standing foot, not a hop
            a, b = (s.out[i]["X"][I["foot_l"]].copy() for i in (i0 - 1, i0 + 24)); p, q = (o["D"][I["pelvis"]].T @ unit(o["X"][I["calf_l"]] - (o["X"][I["thigh_l"]] + o["X"][I["foot_l"]]) / 2) for o in (s.out[i0 - 1], s.out[i0 + 24]))
            for i in range(24):
                o = s.out[i0 + i]; w = (i + 1) / 25; e = w * w * (3 - 2 * w); o["D"], o["X"] = arm_to(o["D"], o["X"], "l", a * (1 - e) + b * e + [0, 0, .035 * math.sin(math.pi * w)] - o["X"][I["foot_l"]], LEG, o["D"][I["pelvis"]] @ unit(p * (1 - min(1., 1.8 * e)) + q * min(1., 1.8 * e)))
                f, l = I["foot_l"], I["ball_l"]; D, X = o["D"], o["X"]; by = man.within(D[I["calf_l"]], D[f], 48.) @ D[f].T; X[l] = X[f] + by @ (X[l] - X[f]); D[f], D[l] = by @ D[f], by @ D[l]
        s.t0 = (s.t0 - 1) / 30; s.start, s.end = -s.t0, len(s.out) / FPS - s.t0; s.rollat = (s.t_shove - 1) / 30 - s.t0 + shove.TOUCH - LEAD[lies] if s.roll else None
        # nobody floats or sinks as the hips rise and fall in a walk
        low = np.array([min(min(o["X"][I["foot_" + d]][2] - s.K.flat["lr".index(d)], o["X"][I["ball_" + d]][2] - s.K.flat[2 + "lr".index(d)]) for d in "lr") for o in s.out]); free = np.array([o["name"] == "" for o in s.out], float); g = np.exp(-.5 * (np.arange(-9, 10) / 3.) ** 2); g /= g.sum(); free = np.convolve(np.pad(free, 9, "edge"), g, "valid"); low = np.convolve(np.pad(low, 2, "edge"), np.ones(5) / 5, "valid") * free
        for o, z in zip(s.out, low): o["X"] = o["X"] - [0, 0, z]
        s.grounds(); s.treads()

    def treads(s):
        """The foot stands on this very back, however thick it is, and the point meets it."""
        A, B = Skin(s.K.b, 1), Skin(s.V.b, 2); s.tread = None; T = np.arange(.7, drive.FOOT_OFF + .3, 1 / 15); up = []
        for t in T:
            sole = A.at(*s.killer(t), ("foot_l", "ball_l")); back = B.at(*s.lies(t), TRUNK); sole = sole[sole[:, 2] < sole[:, 2].min() + .035]; far = np.linalg.norm(sole[:, None, :2] - back[None, :, :2], axis=2); top = np.where(far < .04, back[None, :, 2], -9.).max(1); q = top > -1; up.append(np.percentile(top[q] - sole[q, 2], 85) - .006 if q.sum() > 5 else 0.)
        g = np.exp(-.5 * (np.arange(-6, 7) / 2.) ** 2); s.tread = T, np.convolve(np.pad(up, 6, "edge"), g / g.sum(), "valid")
        X = s.killer(drive.SET)[1]; p, v = palm(X, "r"), shaft(X); q = B.at(*s.lies(drive.SET), TRUNK) - p; along = q @ v; near = np.linalg.norm(q - along[:, None] * v, axis=1) < .035; s.more = along[near].min() - drive.curve(drive.GRIP, drive.SET); print("the foot comes up %.0f to %.0f cm to this back, the spear %.0f cm" % (min(up) * 100, max(up) * 100, -s.more * 100))

    def reach(s, t):
        """From the upper fist to the point: the shaft slides through the fists as in the clip, and so far that the point meets this back on this killer's arms."""
        q = float(np.clip(t, 0, drive.END)); return drive.curve(drive.GRIP, q) + s.more * float(np.clip(min(q / 1.2, (drive.END - q) / 1.1), 0, 1))

    def killer(s, t):
        o = s.out[int(np.clip(round((t + s.t0) * FPS), 0, len(s.out) - 1))]; D, X = o["D"], o["X"]
        if s.tread is None or not .5 < t < drive.FOOT_DOWN: return D, X
        a = float(np.clip(min((t - .5) / .4, (drive.FOOT_DOWN - t) / .8), 0, 1)); return arm_to(D, X, "l", np.array([0, 0, np.interp(t, *s.tread) * a * a * (3 - 2 * a)]), LEG)

    def bare(s, t):
        """The one on the ground as the clips have it, before the ground is asked."""
        if s.roll: D, X = s.V.fk(*s.V.at(s.roll, max(0., t - s.rollat))) if t < FROM - .2 else s.settled(t)
        elif s.how == "crawl": D, X = s.crawl(t)
        else: D, X = s.V.fk(*s.V.at(PART, max(0., t - FROM)))
        return D, X

    def grounds(s):
        """How far this body has to come up, and its face, at every moment, for its skin to lie on the ground."""
        S = Skin(s.V.b); s.when = np.arange(-7., 10., 1 / 15); up, nods = [], []; raw = [s.bare(t) for t in s.when]
        for t, (D, X) in zip(s.when, raw): up.append(max(-.14 if s.roll and t < FROM else 0., -.018 - S.at(D, X, TRUNK)[:, 2].min()))      # before the thrust also down: nobody hovers
        s.up = np.where((s.when < FROM - .6) & bool(s.roll), soft(np.array(up), 2, 1.3), soft(np.array(up)))      # a body being rolled follows the ground closer
        for (D, X), u in zip(raw, s.up): nods.append(next((g for g in range(0, 61, 3) if S.at(*nod(D, X + [0, 0, u], g), HEAD_)[:, 2].min() > -.012), 60) if S.at(D, X + [0, 0, u], HEAD_)[:, 2].min() < -.012 else 0)
        s.nods = soft(np.array(nods, float)); g = np.exp(-.5 * (np.arange(-6, 7) / 1.8) ** 2); s.drops = {d: np.convolve(np.pad([leg_drop(S, D, X + [0, 0, u], d) for (D, X), u in zip(raw, s.up)], 6, "edge"), g / g.sum(), "valid") for d in "lr"}

    def lies(s, t):
        """The one on the ground, where he lies: on it, not in it. The trunk is as high as it is thick, the face is off the ground, hands and feet are where the clip has them."""
        D, X = s.bare(t); u = float(np.interp(t, s.when, s.up)); X = X + [0, 0, u]; D, X = nod(D, X, float(np.interp(t, s.when, s.nods)))
        for d in "lr": D, X = swung_leg(D, X, d, float(np.interp(t, s.when, s.drops[d])))
        name, u = (s.roll, t - s.rollat) if s.roll and t < FROM - .1 else (PART, t - FROM)
        if s.how != "crawl" or t > FROM - .1:
            m = s.part.get(name) or s.part.setdefault(name, Man(name)); C = between_frames(m, max(0., u) * 30)
            for d, S in (("r", "Right"), ("l", "Left")): near = float(np.clip((.34 - C[m.i[S + "Hand"]][2]) / .22, 0, 1)); D, X = arm_to(D, X, d, (X[I["pelvis"]] * [1, 1, 0] + (C[m.i[S + "Hand"]] - C[m.i["Hips"]] * [1, 1, 0]) * 1.2132 * s.size[1] - X[I["hand_" + d]]) * ([0, 0, 1] if name == s.roll else [1, 1, 1]) * near * near * (3 - 2 * near) * (float(np.clip((t - FROM) / .3, 0, 1)) if s.how == "crawl" else 1.))
        return s.Rz @ D, X @ s.Rz.T + s.at

    def settled(s, t):   # the last frame of the roll is the first of his part, within a centimetre
        w = float(np.clip((t - FROM + .2) / .2, 0, 1)); a, g = s.V.at(s.roll, 9.); b, h = s.V.at(PART, max(0., t - FROM)); return s.V.fk(mix(a, b, w), g * (1 - w) + h * w)

    def crawl(s, t, src="cmu_111_03", begin=8.0, over=.30):
        V = s.V; first = I["pelvis"]
        if not hasattr(s, "off"): way = lambda q, h: (lambda X: math.atan2(*(X[I["neck_01"]] - X[I["pelvis"]])[[1, 0]]))(V.fk(q, h)[1]); s.off = way(*V.at(PART, 0.)) - way(*V.at(src, begin))
        c, z = math.cos(s.off), math.sin(s.off); R = np.array([[c, -z, 0], [z, c, 0], [0, 0, 1]]); q, h = V.at(src, begin + min(t - FROM, over)); M = quat_mats(q); M[first] = R @ M[first]; q = mats_to_quats(M); h0, h1 = V.at(src, begin)[1], V.at(PART, 0.)[1]; h = R @ (h - h0 * [1, 1, 0]) + h1 * [1, 1, 0] + [0, 0, .035]
        if t <= FROM: return V.fk(q, h)
        p, g = V.at(PART, t - FROM); w = min(1., (t - FROM) / over); w = w * w * (3 - 2 * w); return V.fk(mix(q, p, w), g * w + h * (1 - w))


if __name__ == "__main__":
    import cast
    from PIL import Image, ImageDraw
    out, killer, victim, how, *more = sys.argv[1:]; S = Scene(killer, victim, how); print("%s: from %.2f to %.2f s; the shove touches at %s" % (how, S.start, S.end, S.rollat)); a, b = map(float, more[0].split(",")) if more else (S.start, S.end); n, w = 14, 190; im = Image.new("RGB", (w * n, 420), "white"); d = ImageDraw.Draw(im)
    for c in range(n):
        t = a + (b - a) * c / (n - 1); (_, K), (_, V) = S.killer(t), S.lies(t); mid = V[I["spine_01"]] * 0 + S.mid
        for q in (lambda p: (w * c + w / 2 + (p[0] - mid[0]) * 55, 130 - (p[1] - mid[1]) * 55), lambda p: (w * c + w / 2 + (p[1] - mid[1]) * 60 + (p[0] - mid[0]) * 25, 400 - p[2] * 70 - (p[0] - mid[0]) * -12)):
            for X, col in ((V, "red"), (K, "blue")):
                for i in range(N):
                    if PAR[i] > 0 and not any(z in BONES[i] for z in ("thumb", "index", "middle", "ring", "pinky")): d.line([q(X[PAR[i]]), q(X[i])], fill="darkorange" if BONES[i].endswith("_r") and col == "red" else "teal" if BONES[i].endswith("_r") else col, width=3)
            p = palm(K, "r"); g = shaft(K); d.line([q(p - g * .6), q(p + g * S.reach(t))], fill="black", width=2)
        d.text((w * c + 4, 4), f"{t:.2f}", fill="gray")
    im.save(out)
