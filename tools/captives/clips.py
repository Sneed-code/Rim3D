"""The motions of chained and bound people (docs/design/captives.md), cut by rule from recordings we have: the trunk, the weight and the steps are the
recording's, hands and feet are where the chains let them be (Bound.cpp, the same rule the game runs again on every body). Nothing is keyed by hand but the
numbers below.

    PAIR_WORK=... python3 tools/captives/clips.py [Name ...]          writes clips/<Name>.npz and tools/captives/clips.json (lengths, the walks' speed)
    PAIR_WORK=... blender -b -P tools/executions/tofbx.py -- <any cleaned clip's .fbx> <out> Captive...        makes the .fbx for Unreal

Needs tools/mocap/pair/extract.py over the recordings in SOURCES, and project files 0xse71/kimodo/KimodoStruggle.npz in clips/."""
import json, os, sys
from bound import *
from man import Man, FPS, about, between, unit, ortho, ease, swung, frame, keep, curve

SOURCES = "DreamySway WaitRestless SadSlump LimpWalk KneelToPray StandFromKneel Pray SadHuddle CampfireSit AmpedIdle".split()
SIZE = 1.5552 / 1.8        # the recording's man, as a share of 1.80 m
SIDES = (("Left", 0), ("Right", 1))
UP = np.array([0, 0, 1.])


class Take:
    """Frames of turns and hips on one skeleton."""
    def __init__(s, name, a=0., b=None, rate=1., back=False):
        s.m = Man(name); n = (len(s.m.R) - 1) / FPS; b = n if b is None else min(b, n); t = np.arange(int(round((b - a) / rate * FPS)) + 1) / FPS * rate + a
        q = [s.m.at(x) for x in (t[::-1] if back else t)]; s.R = [r.copy() for r, _ in q]; s.h = [np.array(h) for _, h in q]; o = s.h[0] * [1, 1, 0]; s.h = [h - o for h in s.h]
        if back: s.h = [h - s.h[0] * [1, 1, 0] for h in s.h]
    def __len__(s): return len(s.R)
    def fk(s, f): return s.m.fk(s.R[f], s.h[f])
    def part(s, other, blend=.4):
        """Another take carries on where this one ends."""
        n = int(blend * FPS); d = (s.h[-n] - other.h[0]) * [1, 1, 0]; o = [h + d for h in other.h]
        for i in range(n):
            u = ease(0, 1, (i + 1) / (n + 1)); f = len(s) - n + i; s.R[f] = np.array([ortho(a * (1 - u) + b * u) for a, b in zip(s.R[f], other.R[i])]); s.h[f] = s.h[f] * (1 - u) + o[i] * u
        s.R += other.R[n:]; s.h += o[n:]; return s
    def loop(s, blend=.5):
        """Its end runs into its beginning, and it comes back to where it began."""
        n = int(blend * FPS); R, h = s.R, s.h; L = len(R) - n; off = (h[L] - h[0]) * [1, 1, 0]
        for i in range(n):
            u = ease(0, 1, (i + .5) / n); R[L + i] = np.array([ortho(a * (1 - u) + b * u) for a, b in zip(R[L + i], R[i])]); h[L + i] = h[L + i] * (1 - u) + (h[i] + off) * u
        s.R = R[n:] + [R[n].copy()]; s.h = h[n:] + [h[n] + off]; k = len(s.h) - 1; d = (s.h[-1] - s.h[0]) * [1, 1, 0]; s.h = [x - d * i / k for i, x in enumerate(s.h)]; return s
    def turn(s, f, bone, axis, deg):
        if abs(deg) > 1e-3: s.m.turn(s.R[f], bone, about(axis, deg))
    def side(s, f): X = s.fk(f); return unit((X[s.m.i["LeftUpLeg"]] - X[s.m.i["RightUpLeg"]]))
    def bow(s, f, back, head):
        """The back bends forward and the head hangs, degrees."""
        x = s.side(f)
        for b in ("Spine", "Spine1", "Spine2"): s.turn(f, b, x, back / 3)
        for b in ("Neck", "Head"): s.turn(f, b, x, head / 2)
    def arms(s, f, deg, out=8.):
        """The arms hang by the sides first: what the recording did with them is not what a captive's can do."""
        X = s.fk(f); m = s.m; l = s.side(f); ahead = np.cross(l, UP)
        for S, k in SIDES:
            g = 1 if k == 0 else -1; d = unit(-UP + l * g * np.sin(np.radians(out)) + ahead * np.sin(np.radians(deg)))
            for a, b in ((S + "Arm", S + "ForeArm"), (S + "ForeArm", S + "Hand")): X = s.fk(f); m.turn(s.R[f], a, between(X[m.i[b]] - X[m.i[a]], d))
    def bind(s, f, holds, rings=None):
        m = s.m; X = s.fk(f); R = s.R[f]; P = lambda n: X[m.i[n]]; J = [P("Hips"), P("Spine2"), P("Neck"), P("Head")]
        for n in ("Arm", "ForeArm", "Hand", "HandMiddle1", "UpLeg", "Leg"): J += [P(S + n) for S, _ in SIDES]
        ahead = R[m.i["Spine2"]] @ m.R0[m.i["Spine2"]].T @ [0, -1., 0]
        hand, foot = solve(J, SIZE, 0., ahead, [P(S + "Foot") for S, _ in SIDES], [P(S + "ToeBase") for S, _ in SIDES], holds, rings)
        for S, k in SIDES:
            if hand[k][0] > 0:
                X = s.fk(f); m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), hand[k][1:4], keep=False, pole=hand[k][10:13]); X = s.fk(f); p = lambda n: X[m.i[S + n]]
                a = p("HandMiddle1") - p("Hand"); w = np.cross(a, p("HandIndex1") - p("HandPinky1")) * (1 if k == 0 else -1); m.turn(R, S + "Hand", frame(hand[k][4:7], hand[k][7:10]) @ frame(a, w).T)
            if foot[k][0] > 0: X = s.fk(f); m.limb(R, X, (S + "UpLeg", S + "Leg", S + "Foot"), foot[k][1:4], pole=foot[k][4:7])
        return s
    def every(s, fn):
        for f in range(len(s)): fn(f, f / FPS)
        return s
    def save(s, name): P = np.array([s.fk(f) for f in range(len(s))]); keep(s.m, P, np.array(s.R), name); return P


def wave(t, secs, phase=0.): return np.sin(2 * np.pi * (t / secs + phase))


def stand():
    """Standing in cuffs, hands behind the back: the weight goes from foot to foot, the head hangs and now and then looks up."""
    c = Take("DreamySway", 0., 9.2).loop(); n = (len(c) - 1) / FPS
    def f(k, t): u = t / n; c.bow(k, 7, curve([(0, 22), (.30, 24), (.42, 2), (.55, 0), (.70, 20), (1, 22)], u)); c.turn(k, "Neck", UP, curve([(0, 0), (.34, 0), (.44, 24), (.52, -16), (.66, 0), (1, 0)], u)); c.arms(k, -25); c.bind(k, how(BEHIND, True))
    return c.every(f)


def restless():
    """Cuffed before the belly, shifting about."""
    c = Take("WaitRestless", 0., 14.).loop()
    return c.every(lambda k, t: (c.bow(k, 6, 12), c.arms(k, 30), c.bind(k, how(FRONT, True))))


def walk(source, a, b, rate, back, head, holds):
    """A recorded weary walk with its steps drawn in until the chain allows them: the cadence is the recording's, a little quicker."""
    c = Take(source, a, b, rate).loop(.3); m = c.m; X = np.array([c.fk(k) for k in range(len(c))]); hip = X[:, m.i["Hips"]]; F = np.array([X[:, m.i[S + "Foot"]] for S, _ in SIDES]); rel = F - hip; mid = rel[:, :, 1].mean(); low = F[:, :, 2].min()
    most = .97 * .42 * SIZE; lateral = .55; far = lambda q: np.linalg.norm(((rel[0] - rel[1]) * [lateral, q, .6]), axis=1).max(); k = next(q for q in np.arange(1., .1, -.01) if far(q) < most)
    def f(i, t):
        for S, j in SIDES: p = F[j][i].copy(); p[0] = hip[i][0] + rel[j][i][0] * lateral; p[1] = hip[i][1] + mid + (rel[j][i][1] - mid) * k; p[2] = low + (p[2] - low) * .6; c.m.limb(c.R[i], c.fk(i), (S + "UpLeg", S + "Leg", S + "Foot"), p)
        c.bow(i, back, head); c.arms(i, 30 if holds[0] == FRONT else -25); c.bind(i, holds)
    c.every(f); v = np.diff(F[:, :, 1] - hip[None, :, 1], axis=1) * FPS * k; down = F[:, 1:, 2] - low < .05; c.speed = float(np.median(v[down & (v > 0)]) / SIZE); c.squeezed = k; return c


def kneel_down(): c = Take("KneelToPray", 0., None, .55); n = len(c) - 1; return c.every(lambda k, t: (c.bow(k, 14 * ease(.2, .8, k / n), 20), c.arms(k, -25), c.bind(k, how(BEHIND, True))))
def kneel():
    """On the knees, hands behind the back: breathes, sinks a little, straightens up again."""
    c = Take("StandFromKneel", 0., .3, .05).loop(.6); n = (len(c) - 1) / FPS
    def f(k, t): u = t / n; c.bow(k, 10 + 3 * wave(t, n) + .8 * wave(t, n / 2), curve([(0, 24), (.35, 27), (.5, 4), (.68, 6), (.85, 22), (1, 24)], u)); c.turn(k, "Spine", [0, 1, 0], 2.5 * wave(t, n, .2)); c.arms(k, -25); c.bind(k, how(BEHIND, True))
    return c.every(f)
def kneel_up(): c = Take("StandFromKneel", .1, None, .9); n = len(c) - 1; return c.every(lambda k, t: (c.bow(k, 10 - 3 * k / n, 24 - 2 * k / n), c.arms(k, -25), c.bind(k, how(BEHIND, True))))


def sit():
    """On the ground with the knees drawn up, cuffed hands round them."""
    c = Take("SadHuddle", 0., None, .5).loop(.6); m = c.m
    return c.every(lambda k, t: c.bind(k, how(FRONT, True)))


def sit_behind():
    """On the ground, the legs crossed, hands tied behind the back."""
    c = Take("CampfireSit", 0., 4.2, .8); c.part(Take("CampfireSit", 0., 4.2, .8, back=True)).loop()
    n = (len(c) - 1) / FPS
    return c.every(lambda k, t: (c.bow(k, 8, 14 + 8 * wave(t, n)), c.arms(k, -35), c.bind(k, how(BEHIND, rope=True))))


def stumble():
    """In the line: a foot catches on the chain, down on the knees with the trunk thrown forward, a breath, and up again."""
    c = Take("KneelToPray", 0., None, 1.15); down = len(c) / FPS; c.part(Take("StandFromKneel", 0., None, .95), .3); n = (len(c) - 1) / FPS
    def f(k, t): c.bow(k, curve([(0, 4), (.25, 20), (down, 44), (down + .5, 34), (down + 1.3, 16), (n, 6)], t), curve([(0, 15), (.3, -12), (down, 18), (down + .6, 26), (n, 15)], t)); c.arms(k, curve([(0, 30), (.35, 62), (down, 40), (n, 30)], t)); c.bind(k, how(FRONT, True))
    return c.every(f)


def hogtied(a, b, rate, hard):
    """Face down, wrists behind the back, ankles drawn up to them by a rope: lies still, or pulls at it with the whole body."""
    c = Take("KimodoStruggle", a, b, rate).loop(.7); m = c.m; n = (len(c) - 1) / FPS
    def f(k, t):
        X = c.fk(k); q = lambda x: X[m.i[x]]; down = unit((q("Hips") - q("Neck")) * [1, 1, 0]); l = c.side(k); e = hard * max(0., wave(t, n / 2, -.1)) ** 2
        prone(c, k, -down, e)
        for S, j in SIDES:
            g = 1 if j == 0 else -1; X = c.fk(k); m.turn(c.R[k], S + "UpLeg", between(q_(X, m, S + "Leg") - q_(X, m, S + "UpLeg"), unit(down + l * g * .07 + UP * (-.02 + .22 * e)))); X = c.fk(k)
            bend = np.radians(112 - 22 * e + 5 * wave(t, n / 3)); m.turn(c.R[k], S + "Leg", between(q_(X, m, S + "Foot") - q_(X, m, S + "Leg"), unit(down * np.cos(bend) + UP * np.sin(bend) - l * g * .05)))
            X = c.fk(k); m.turn(c.R[k], S + "Foot", between(q_(X, m, S + "ToeBase") - q_(X, m, S + "Foot"), unit(q_(X, m, S + "Foot") - q_(X, m, S + "Leg") + down * .5)))
        x = np.cross(UP, down)
        for b_ in ("Spine1", "Spine2"): c.turn(k, b_, x, 2 * e)
        up_ = m.i["Spine2"]
        for b_ in ("Neck", "Neck1", "Head", "HeadTop_End"):       # the recording tucks the head under; here it lies on a cheek and comes up with each pull
            if b_ in m.i: c.R[k][m.i[b_]] = c.R[k][up_] @ m.R0[up_].T @ m.R0[m.i[b_]]
        side_ = curve([(0, 1), (.18, 1), (.30, 0), (.42, 0), (.55, -1), (.72, -1), (.84, 0), (.92, .2), (1, 1)], t / n) if hard else 1.
        c.turn(k, "Neck", x, 6 + 16 * e); c.turn(k, "Head", x, 4 + 10 * e); c.turn(k, "Neck", down, 22 * side_ * (1 - e)); c.turn(k, "Head", down, 34 * side_ * (1 - e)); c.turn(k, "Hips", down, 7 * hard * wave(t, n, .1))
        X = c.fk(k); ahead = c.R[k][m.i["Spine2"]] @ m.R0[m.i["Spine2"]].T @ [0, -1., 0]
        for S, j in SIDES:
            g = 1 if j == 0 else -1
            for a_, b_ in ((S + "Arm", S + "ForeArm"), (S + "ForeArm", S + "Hand")): X = c.fk(k); m.turn(c.R[k], a_, between(q_(X, m, b_) - q_(X, m, a_), unit(down + l * g * .25 - ahead * .35)))
        c.bind(k, how(hogtied=True, rope=True)); X = c.fk(k); c.h[k] = c.h[k] + UP * max(far - q_(X, m, z)[2] for z, far in (("Hips", .10), ("Spine1", .11), ("Spine2", .12), ("LeftLeg", .055), ("RightLeg", .055), ("LeftArm", .075), ("RightArm", .075), ("Head", .075)) if z in m.i); chin_up(c, k, x)
    return c.every(f)
def prone(c, k, ahead, pull):
    """The trunk flat on its front, a third of the recording's own writhing left in it; `pull` arches it."""
    m = c.m
    for b, rise, own in (("Hips", 2, .35), ("Spine", 3, .35), ("Spine1", 5 + 7 * pull, .3), ("Spine2", 7 + 13 * pull, .25)):
        i = m.i[b]; r = np.radians(rise); a = ahead * np.cos(r) + UP * np.sin(r); x = unit(np.cross(a, -UP)); f = np.cross(x, a)
        to = np.stack([x, -f, a], 1) @ m.R0[i]; w = c.R[k][i] @ to.T; an = np.arccos(np.clip((np.trace(w) - 1) / 2, -1, 1)); ax = np.array([w[2, 1] - w[1, 2], w[0, 2] - w[2, 0], w[1, 0] - w[0, 1]]); n = np.linalg.norm(ax)
        m.turn(c.R[k], b, (about(ax / n, np.degrees(min(an, 1.2)) * own) if n > 1e-6 else np.eye(3)) @ to @ c.R[k][i].T)
def chin_up(c, k, across):
    """Lying face down: the neck bends back just as far as the face needs to stay out of the floor."""
    m = c.m; was = c.R[k].copy()
    def low(deg):
        c.R[k] = was.copy(); c.turn(k, "Neck", across, deg * .6); c.turn(k, "Head", across, deg * .4); X = c.fk(k); i = m.i["Head"]; r = c.R[k][i] @ m.R0[i].T
        return min((X[i] + r @ np.array(p))[2] - far for p, far in (((0, -.03, .10), .10), ((0, -.10, .03), .04)))
    a, b = 0., 50.
    if low(0.) >= 0: c.R[k] = was; return
    for _ in range(12): d = (a + b) / 2; a, b = (d, b) if low(d) < 0 else (a, d)
    low(b)
def q_(X, m, n): return X[m.i[n]]


# Where the rings of the wall shackles and the frame are, metres on a man of 1.80 m: (out to the side, up). The models have them there (props.py).
RING_UP, RING_LOW = (.66, 1.92), (.44, .12)
def rings(): return np.array([[g * o, .10, u] for o, u in (RING_UP, RING_LOW) for g in (1, -1)]) * SIZE


def hang(a, b, tired):
    """Shackled to a wall or frame, arms and legs spread: hangs in the chains, shifts from leg to leg, lifts the head. `tired` 0: pulls at them instead."""
    c = Take("DreamySway", a, b).loop(.7); m = c.m; n = (len(c) - 1) / FPS; r = rings()
    def f(k, t):
        u = t / n; h0 = c.h[k]; sway = .045 * wave(t, n) ; pull = (1 - tired) * max(0., wave(t, n / 2)) ** 2
        c.h[k] = np.array([sway + (h0[0]) * .4, h0[1] * .3 - .07 - .05 * pull, h0[2] * (1 - .012 * tired - .010 * tired * wave(t, n / 2, .3)) - .010])
        for S, j in SIDES:
            g = 1 if j == 0 else -1; m.limb(c.R[k], c.fk(k), (S + "UpLeg", S + "Leg", S + "Foot"), np.array([g * .31 * SIZE, 0.015, .088]), pole=unit([g * .35, -1, .1]))
            X = c.fk(k); q = lambda z: q_(X, m, z); m.turn(c.R[k], S + "Foot", about(UP, g * 16.))
        c.bow(k, 7 * tired - 9 * pull, curve([(0, 34), (.25, 37), (.40, 6), (.55, 2), (.72, 30), (1, 34)], u) if tired else 10 - 22 * pull); c.turn(k, "Neck", UP, curve([(0, 9), (.4, 4), (.48, -18), (.6, 12), (1, 9)], u))
        for S, j in SIDES:
            g = 1 if j == 0 else -1; X = c.fk(k); s = q_(X, m, S + "Arm"); w = r[j] + [-.07 * g, -.045, -.06]; w = w + np.array([g * -.02, -.05, -.03]) * pull * (1 if j == int(t / n * 2) % 2 else .4); m.turn(c.R[k], S + "Shoulder", about([0, 1, 0], -g * 14.))
            m.limb(c.R[k], c.fk(k), (S + "Arm", S + "ForeArm", S + "Hand"), w, keep=False, pole=np.array([g * .5, .15, -1.]))
        c.bind(k, how(SPREAD, True), r)
    return c.every(f)


def freed():
    """The cuffs are off: rubs one wrist, then the other, and lets the arms drop."""
    c = Take("AmpedIdle", 0., 4.2); m = c.m; n = (len(c) - 1) / FPS
    def f(k, t):
        c.bow(k, 4, 16 * (1 - ease(n - 1.2, n, t))); c.arms(k, 10); w = ease(.0, .45, t) * (1 - ease(n - 1., n - .2, t)); X = c.fk(k); R = c.R[k]; l = c.side(k); ahead = np.cross(l, UP); mid = q_(X, m, "Hips") + ahead * .27 + UP * .17; own = 0 if t < n * .48 else 1; z = ease(n * .44, n * .54, t)
        for S, j in SIDES:
            g = 1 if j == 0 else -1; held = (1 - z) if j == 0 else z; rub = .022 * wave(t, .62) * (1 - held); to = mid + l * g * (.035 + .035 * (1 - held)) + ahead * (.03 * held + .01) + l * -g * rub + UP * (.03 * (1 - held) - .01)
            p = q_(X, m, S + "Hand"); m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), p * (1 - w) + to * w, keep=False, pole=unit(l * g - UP * .5)); X = c.fk(k)
    return c.every(f)


CLIPS = dict(CaptiveStand=stand, CaptiveRestless=restless, CaptiveWalk=lambda: walk("SadSlump", .1, 3.3, 2.1, 5, 16, how(FRONT, True)), CaptiveWalkBehind=lambda: walk("LimpWalk", 0., None, 1.35, 2, 14, how(BEHIND, True)),
             CaptiveStumble=stumble, CaptiveKneelDown=kneel_down, CaptiveKneel=kneel, CaptiveKneelUp=kneel_up, CaptiveSit=sit, CaptiveSitBehind=sit_behind, CaptiveHogtied=lambda: hogtied(0., 2.0, .35, 0.), CaptiveHogtiedStruggle=lambda: hogtied(0., 7.4, 1., 1.),
             CaptiveHang=lambda: hang(0., 9.2, 1.), CaptiveHangPull=lambda: hang(0., 5.4, 0.), CaptiveFreed=freed)
LOOPS = {"CaptiveStand", "CaptiveRestless", "CaptiveWalk", "CaptiveWalkBehind", "CaptiveKneel", "CaptiveSit", "CaptiveSitBehind", "CaptiveHogtied", "CaptiveHogtiedStruggle", "CaptiveHang", "CaptiveHangPull"}

if __name__ == "__main__":
    f = HERE + "/clips.json"; rows = json.load(open(f)) if os.path.exists(f) else {}
    for n in sys.argv[1:] or CLIPS:
        c = CLIPS[n](); P = c.save(n); d = np.linalg.norm(np.diff(P, axis=0), axis=2).max() * FPS; seam = np.linalg.norm(P[0] - P[-1], axis=1).max() if n in LOOPS else 0.
        rows[n] = dict(seconds=round((len(P) - 1) / FPS, 3), loop=n in LOOPS, **({"metresPerSecond": round(c.speed, 3)} if hasattr(c, "speed") else {}))
        print("%-24s %5.2f s, fastest joint %.1f m/s, seam %.1f cm%s" % (n, rows[n]["seconds"], d, seam * 100, ", walks %.2f m/s, steps x%.2f" % (c.speed, c.squeezed) if hasattr(c, "speed") else ""))
    json.dump(dict(sorted(rows.items())), open(f, "w"), indent=1); open(f, "a").write("\n")
