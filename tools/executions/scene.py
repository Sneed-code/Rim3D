"""The whole long spear execution as the game would run it, for blowfilm.py and the checks: the killer walks up, turns to the one on the ground,
turns them over with the foot if they aren't face down (shove.py, roll.py), steps round, and drives the spear in (spear.py --held, victim.py).
All in the frame of the last clip: it begins at 0 s, the killer at the origin facing +x."""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from blow import *
import stage, spear, shove, roll
from spear import palm, place, shaft, unit
from victim import FROM, NAME as PART

CLIP = "Motion_Exec_SpearHeld"
WALKS, NEAR, TURNING = 1.35, .85, 100.      # m/s walking up, m/s in the few steps round; how fast it turns (degrees a second at most)
LEAD = dict(back=.04, side=.06)         # the shove: how long before the touch the body starts to give
ROLLS, TURNS = dict(back="ExecRollBack", side="ExecRollSide"), dict(back="ExecTurnBack", side="ExecTurnSide")


def guard():
    """The stance, spear low: the first frame of the clip. The walk is a recorded one: the game's own isn't to be had in the cloud."""
    z = np.load(f"{stage.WORK}/clips/ExecSpearHeld.npz"); still = lambda x: np.repeat(x[:1], 40, 0); np.savez(f"{stage.WORK}/clips/SpearGuard.npz", names=z["names"], P=still(z["P"]), R=still(z["R"]), R0=z["R0"], H0=z["H0"])
    pace = shove.walk(); stage.IDLE["two"] = "SpearGuard"; stage.WALK, stage.STRIDE, stage.PACE = "SpearWalk", (0, 31), pace; stage.LEGS[:] = range(N)


def path(points, pace, dt=1 / 30):
    """Along the points at a walk, gathering speed and slowing down: places, dt apart."""
    p = np.array(points, float); d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]; T = d[-1] / pace + .45; t = np.arange(0, T + dt, dt); v = np.clip(np.minimum(t, T - t) / .45, 0, 1); s = np.cumsum(v); s *= d[-1] / s[-1]
    return np.array([np.interp(s, d, p[:, i]) for i in (0, 1)]).T


class Turner(Fighter):
    def turned(s, want, dt):   # in the turn the clip's own heading leads the body, nothing trails behind it
        if s.cur is None or s.cur["defName"][7:] not in TURNS.values(): return super().turned(want, dt)
        s.yaw = s.drawn = want; s.spin = 0.; return want


class Scene:
    def __init__(s, killer, victim, lies="front"):
        guard(); s.K, s.V, s.how = Body2(killer), Body2(victim), lies; k, v = s.K.k / Body2("man").k, s.V.k / Body2("man").k; s.size = k, v
        spear.SET, spear.FOOT_ON = spear.HELD["SET"], spear.HELD["FOOT_ON"] + .1; part = lambda t: s.V.fk(*s.V.at(PART, max(0., t - FROM)))
        out = played(s.K, CLIP, "Spear", .5)[0]; s.hit, s.Rz, s.at, s.mid = place(out, .5, part); s.roll = None
        north = lambda q: np.array([q[0], -q[1]])   # drawn y is north, the sim's is south
        rows = []; stand = lambda p, w, n: rows.extend([[*p, *w, "", 0., 1., 0, 0, 0, 0, 0]] * n)
        def go(points, pace, last):
            q = path(points, pace); w = np.gradient(q, axis=0); w /= np.linalg.norm(w, axis=1)[:, None] + 1e-9; n = len(q); w[0], w[-1] = w[1], w[-2]; near = np.linalg.norm(q - q[-1], axis=1)
            for a, b, m in zip(q, w, near): u = max(0., 1 - m / .55) if last is not None else 0.; x = b * (1 - u) + np.array(last if last is not None else b) * u; rows.append([*a, *(x / np.linalg.norm(x)), "", 0., 1., 0, 0, 0, 0, 0])
        def play(name, p, w):
            c = clips()[name]; side = np.array([-w[1], w[0]])
            for i in range(int(c["seconds"] * 30)): q = c["root"][min(i, len(c["root"]) - 1)]; rows.append([*(np.array(p) + (np.array(w) * q[0] + side * q[1]) * k), *w, name, max(i / 30, 1e-3), 1., 0, 0, 0, 0, 0])
        here = np.array([0., 0.]); ahead = np.array([1., 0.])
        if lies in ("front", "crawl"): go([[-1.5, -2.6], [-.55, -.9], here], WALKS, ahead); stand(here, ahead, 4)
        else:
            s.roll = ROLLS[lies]; w = north((s.Rz @ np.array([1., 0., 0.]))[:2]); side = np.array([-w[1], w[0]])
            r = np.load(f"{stage.WORK}/clips/{TURNS[lies]}_root.npz"); walk, turned = r["path"] * 1.1633 * k, r["way"] - r["way"][0]; ang = math.radians(turned[-1]); turned = turned * (1 + (math.degrees(math.atan2(w[0] * -ahead[1] + w[1] * ahead[0], w @ ahead)) - turned[-1]) / turned[-1])
            to = here - (w * -walk[-1, 1] - side * walk[-1, 0])   # it ends where the execution begins, so that is where it has to start
            go([to - w * 2.6 - side * .9, to - w * 1.2 - side * .25, to], WALKS, w); stand(to, w, 8); s.to, s.w = to, w; s.t_shove = len(rows)
            for i in range(len(walk)): q = math.radians(turned[i]); rows.append([*(to + w * -walk[i, 1] - side * walk[i, 0]), *(w * math.cos(q) - side * math.sin(q)), TURNS[lies], max(i / 30, 1e-3), 1., 0, 0, 0, 0, 0])
        s.t0 = len(rows); play(CLIP, here, ahead); stand(rows[-1][:2], ahead, 30); s.rows = rows; table = clips() | {c: dict(defName="Motion_" + c, kind="Clip", anim="Mocap/A_" + c, seconds=9., **{"from": 0.}) for c in TURNS.values()}; f = s.F = Turner(s.K, "Spear", table, True)
        for i in range(1, len(rows)):
            for a in range(2): f.frame(rows[i], rows[i - 1], (a + 1) / 2, 1 / FPS)
        s.out = f.out; s.t0 = (s.t0 - 1) / 30; s.start, s.end = -s.t0, len(s.out) / FPS - s.t0; s.rollat = (s.t_shove - 1) / 30 - s.t0 + shove.TOUCH - LEAD[lies] if s.roll else None
        # nobody floats or sinks as the hips rise and fall in a walk
        low = np.array([min(min(o["X"][I["foot_" + d]][2] - s.K.flat["lr".index(d)], o["X"][I["ball_" + d]][2] - s.K.flat[2 + "lr".index(d)]) for d in "lr") for o in s.out]); free = np.array([o["name"] == "" for o in s.out], float); g = np.exp(-.5 * (np.arange(-9, 10) / 3.) ** 2); g /= g.sum(); free = np.convolve(np.pad(free, 9, "edge"), g, "valid"); low = np.convolve(np.pad(low, 2, "edge"), np.ones(5) / 5, "valid") * free
        for o, z in zip(s.out, low): o["X"] = o["X"] - [0, 0, z]

    def killer(s, t): o = s.out[int(np.clip(round((t + s.t0) * FPS), 0, len(s.out) - 1))]; return o["D"], o["X"]

    def lies(s, t):
        """The one on the ground, where he lies."""
        if s.roll: D, X = s.V.fk(*s.V.at(s.roll, max(0., t - s.rollat))) if t < FROM - .2 else s.settled(t)
        elif s.how == "crawl": D, X = s.crawl(t)
        else: D, X = s.V.fk(*s.V.at(PART, max(0., t - FROM)))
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
            p = palm(K, "r"); g = shaft(K); d.line([q(p - g * .6), q(p + g * spear.LENGTH)], fill="black", width=2)
        d.text((w * c + 4, 4), f"{t:.2f}", fill="gray")
    im.save(out)
