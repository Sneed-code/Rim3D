"""An execution of acts.py on any two bodies, for show.py and the checks: the clips on their bones, the killer shifted so that the weapon meets this neck, the hands
back where they hold something, and from the moment of death a limp, weighted body (limp.py) and, for a cut neck, a loose head.

    python3 tools/executions/play.py NAME KILLER,VICTIM ...     own arms, legs and weapon and the other body: centimetres of air (apart.py), jumps"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from scene import *
import acts, apart, kneel, limp, shoulders, weight
from man import ease

WEAPON = dict(slash2=("Longsword", 1.10, .20, .02), axe2=("Axe", .80, .42, .016), blunt2=("Hammer", .86, .46, .017), slash1=("Sword", .80, .12, .016), blunt1=("Mace", .62, .16, .014), axe1=("Hatchet", .60, .12, .014), fists=(None, 0., 0., .001))    # to the point or head, behind the hand, how thick (m from the right palm)


class Arms:
    """The last two things for every killer: the shoulders hang (shoulders.py), and an elbow that would then sit in the own leg or trunk swings out of it round
    the line from shoulder to hand, so the hands and the weapon stay where they are. How far, for the whole act at once: as little as possible, never in a jerk."""
    TURNS = np.arange(-70., 71., 7.)
    elbows = away = None

    def killer(s, t):
        D, X = shoulders.ease(s.K.b["head"], *s.reaching(t))
        if s.away is not None:
            go = np.array([np.interp(t, s.beat, s.away[:, k]) for k in range(3)])
            if go @ go > 1e-6:
                p, w = s.held_at(X); both = np.linalg.norm(palm(X, "l") - p - w * ((palm(X, "l") - p) @ w)) < .06; D, X = arm_to(D, X, "r", go)
                if both: D, X = arm_to(D, X, "l", go)
        for i, d in enumerate("lr"):
            if s.elbows is not None: D, X = swing(D, X, d, float(np.interp(t, s.beat, s.elbows[i])))
            D, X = limber(s.K.b["head"], D, X, d)
        return D, X

    def held_at(s, X): return grip(X)

    def clear_hands(s, blows):
        """The hand with the weapon, and the weapon, come off the own hip and thigh by as much as they are in it, but never while a blow lands."""
        s.beat = np.arange(getattr(s, "start", 0.), s.end + .05, 1 / 15); R = apart.Rods(s.K.b); _, front, back, thick = WEAPON.get(s.name, (None, .75, .75, .016)); go = np.zeros((len(s.beat), 3)); L = np.linspace(0, 1, 25)[:, None]
        for _ in range(2):
            new = np.zeros_like(go)
            for f, t in enumerate(s.beat):
                X = s.killer(t)[1]; mine = R.at(X); p, w = s.held_at(X); rods = [(*mine["hand_r"][0], mine["hand_r"][1])] + ([(p - w * back, p + w * front, thick)] if front else [])
                for a, b, r in rods:
                    for m in ("thigh_l", "thigh_r", "calf_l", "calf_r", "belly"):
                        (x, y), z = mine[m]; P = a + (b - a) * L; k = np.clip((P - x) @ (y - x) / ((y - x) @ (y - x)), 0, 1)[:, None]; v = P - x - k * (y - x); n = np.linalg.norm(v, axis=1); i = n.argmin(); deep = r + z - .035 - n[i]
                        if deep > np.linalg.norm(new[f]): new[f] = v[i] / n[i] * deep
                new[f] *= min([1.] + [float(ease(.2, .5, abs(t - b))) for b in blows])
            g = np.exp(-.5 * (np.arange(-9, 10) / 3.) ** 2); g /= g.sum(); go = go + np.array([np.convolve(np.pad(c, 9, "edge"), g, "valid") for c in new.T]).T * 1.15; n = np.linalg.norm(go, axis=1)[:, None]; s.away = go * np.minimum(1, .09 / np.maximum(n, 1e-6))

    def clear_elbows(s, blows=()):
        s.clear_hands(blows); R = apart.Rods(s.K.b); r = R.r; cost = np.zeros((2, len(s.beat), len(s.TURNS))); far = np.linspace(0, 1, 7)[:, None]
        for f, t in enumerate(s.beat):
            X = s.killer(t)[1]; mine = R.at(X)
            for i, d in enumerate("lr"):
                a, e, h = (X[I[n + d]] for n in ("upperarm_", "lowerarm_", "hand_")); u = unit(h - a); foot = a + u * ((e - a) @ u); v = e - foot; w = np.cross(u, v); g = np.radians(s.TURNS)[:, None]; E = foot + v * np.cos(g) + w * np.sin(g)
                for (p, q), n, thick in (((a[None], E), "upperarm_" + d, 1), ((E, h[None]), "lowerarm_" + d, 1)):
                    P = p[:, None] + (q - p)[:, None] * far       # turns x points along the arm
                    for m in ("thigh_l", "thigh_r", "calf_l", "calf_r", "chest", "belly", "head"):
                        if n[:5] == "upper" and m in ("chest", "belly", "head"): continue
                        (x, y), z = mine[m]; k = np.clip((P - x) @ (y - x) / ((y - x) @ (y - x)), 0, 1)[..., None]; deep = r[n] + z - np.linalg.norm(P - x - k * (y - x), axis=2).min(1); cost[i, f] += np.maximum(deep * 100 + 1., 0) ** 2
        cost += (s.TURNS / 14) ** 2; s.elbows = np.zeros((2, len(s.beat))); step = ((s.TURNS[:, None] - s.TURNS) / 7) ** 2 * 3.
        for i in range(2):      # the cheapest way through all the moments
            best, back = cost[i, 0], []
            for f in range(1, len(s.beat)): q = best[:, None] + step; back.append(q.argmin(0)); best = q.min(0) + cost[i, f]
            k = [int(best.argmin())]
            for b in back[::-1]: k.append(int(b[k[-1]]))
            g = np.exp(-.5 * (np.arange(-5, 6) / 1.6) ** 2); s.elbows[i] = np.convolve(np.pad(s.TURNS[k[::-1]], 5, "edge"), g / g.sum(), "valid")


def limber(H, D, X, d, most=78., free=60.):
    """An arm moved to a place keeps its hand's turn: where that bends the wrist further than a wrist goes, the hand gives way and the palm stays where it is."""
    a, h = I["lowerarm_" + d], I["hand_" + d]; u = unit(H[h] - H[a]); mine = [j for j in range(len(BONES)) if within(j, h)]
    for _ in range(3):
        r = D[a].T @ D[h] @ u; w = np.cross(u, r); far = np.degrees(np.arctan2(np.linalg.norm(w), u @ r)); to = free + (most - free) * np.tanh((far - free) / (most - free))
        if far < free or far - to < .3: break
        T = about(D[a] @ w, to - far); p = palm(X, d); D, X = D.copy(), X.copy(); o = X[h].copy()
        for j in mine: D[j], X[j] = T @ D[j], o + T @ (X[j] - o)
        go = p - palm(X, d)
        if np.linalg.norm(go) > .002: D, X = arm_to(D, X, d, go)
    return D, X


def swing(D, X, d, turn):
    if abs(turn) < .3: return D, X
    a, e, h = (I[n + d] for n in ("upperarm_", "lowerarm_", "hand_")); K = shoulders.KIDS; u = unit(X[h] - X[a]); T = acts.about(u, turn); D, X = D.copy(), X.copy(); at = X[a].copy()
    for k in K[a]:
        if k not in K[h]: D[k] = T @ D[k]; X[k] = at + T @ (X[k] - at)
    return D, X


class Act(Arms):
    def __init__(s, name, killer, victim, clips=None, look=""):
        s.look = look; s.name, s.a = name, acts.ACTS[name]; s.K, s.V = Body2(killer), Body2(victim); s.kc, s.vc = clips or ("Exec_" + name, "Exec_" + name + "Victim")
        _, _, s.more = acts.keys(name); s.hit = s.more["hit"]; s.end = s.a["begin"] + s.a["length"]; s.held = acts.HELD[s.a["victim"]]; s.shift = np.zeros(3); s.up = None; s.raised = 0.
        s.size = s.K.k / Body2("man").k, s.V.k / Body2("man").k; s.long = WEAPON[name][1]; s.ground()
        # The weapon meets this neck (or face): the whole killer moves over by what is missing, level.
        for _ in range(3):
            (_, X), (_, Y) = s.killer(s.hit), s.lies(s.hit - 1 / FPS, True); p, w = grip(X); miss = s.spot(Y) - (p + w * s.a["reach"]); s.miss = miss[2]; s.raised += miss[2]; s.shift = s.shift + miss * [1, 1, 0]
        s.dead = None; s.clear_elbows((s.hit,)); s.die()

    def spot(s, Y): return Y[I["neck_01"]] * .6 + Y[I["head"]] * .4 if s.a["victim"] == "knees" else Y[I["head"]] + [0, 0, .06]
    def cutoff(s): return s.a["victim"] == "knees"

    def ground(s):
        """This body's weight on the ground, whatever it is built like (weight.py has settled the clip): trunk, thighs and shins say how high it lies, never a hand or the head; those lift themselves off it."""
        s.when, s.up, s.nods, s.hands, s.drops = weight.on_skin(Skin(s.V.b, 2), lambda t: s.V.fk(*s.V.at(s.vc, t)), s.hit + .2)

    def reaching(s, t):
        t = float(np.clip(t, 0, s.end)); D, X = s.K.fk(*s.K.at(s.kc, t)); X = X + s.shift; low = min(X[I["ball_" + d]][2] - s.K.flat[2 + "lr".index(d)] for d in "lr"); X = X - [0, 0, min(0., low)]; up = s.raised * float(ease(s.hit - .55, s.hit - .06, t)) * (1 - float(ease(s.hit + .12, s.hit + .7, t)))
        if abs(up) > .002:     # a taller or shorter neck: knees and back give half, the arms the rest
            feet = {d: X[I["foot_" + d]].copy() for d in "lr"}; X = X + [0, 0, up * .5]
            for d in "lr": D, X = arm_to(D, X, d, feet[d] - X[I["foot_" + d]], LEG)
            l = palm(X, "l"); D, X = arm_to(D, X, "r", np.array([0, 0, up * .5])); D, X = arm_to(D, X, "l", l + [0, 0, up * .5] - palm(X, "l"))
        b = s.a["begin"]; hold = float(ease(acts.GRAB - .4, acts.GRAB - .02, t)) * (1 - float(ease(s.held, s.held + .35, t))); p, w = grip(X)
        haft = max(1 - float(ease(.0, .45, t)), float(ease(b - 1.0, b - .35, t)))
        if haft > 0:   # the left hand is behind the right one on the haft, as in the recording, whatever the arms' length
            if not hasattr(s, "rel"): _, Y = s.K.fk(*s.K.at(s.kc, b)); q, v = grip(Y); s.rel = float(np.clip((palm(Y, "l") - q) @ v, -.30, -.085))
            D, X = arm_to(D, X, "l", (p + w * s.rel - palm(X, "l")) * haft)
        if hold > 0: _, Y = s.lies(t, True); D, X = arm_to(D, X, "l", (s.handle(Y) - palm(X, "l")) * hold)
        return D, X

    def handle(s, Y): return Y[I["neck_01"]] * .75 + Y[I["spine_03"]] * .25 + acts.behind(Y[I["upperarm_l"]], Y[I["upperarm_r"]], Y[I["neck_01"]], Y[I["spine_02"]]) * .09 * s.size[1] if s.cutoff() else Y[I["upperarm_l"]] + [0, 0, .07 * s.size[1]]

    def lies(s, t, alive=False):
        if not alive and s.dead is not None and t >= s.hit: return s.dead[min(len(s.dead) - 1, int(round((t - s.hit) * FPS)))]
        return weight.laid_on(*s.V.fk(*s.V.at(s.vc, min(t, s.hit + .1))), *(np.interp(t, s.when, c) for c in (s.up, s.nods, *s.hands, *s.drops)), H=s.V.b["head"])

    def weapon(s, t): X = s.killer(t)[1]; p, w = grip(X); return p, w

    def die(s):
        a, b = s.lies(s.hit - 1 / FPS, True), s.lies(s.hit, True); (p, w), (q, v) = s.weapon(s.hit - 1 / 60), s.weapon(s.hit + 1 / 60); way = unit((q + v * s.a["reach"] - p - w * s.a["reach"])); at = s.spot(b[1])
        push = {"chest": (way * [2., 2., 0] + [.8, 0, 0], at), "pelvis": (way * [1.2, 1.2, 0], b[1][I["pelvis"]] + [0, 0, .1])} if s.cutoff() else {}      # off the knees, or they stay sitting on them
        if s.name == "axe2":      # chopped straight down on hands and knees they would stay propped up on their arms: they go over sideways
            f = unit((b[1][I["spine_03"]] - b[1][I["pelvis"]]) * [1, 1, 0]); over = np.array([-f[1], f[0], 0]) * 1.2 + f * .8; push = {n: (v + over, q) for n, (v, q) in push.items()}
        s.dead, s.loose = limp.fall(s.V.b, [a, b], 4.5, off=s.cutoff(), push=push, head=(way * [1.7, 1.7, 0] + [.2, 0, .9]) if s.cutoff() else None, jolt=float(s.look == "zeus"))

    def head_at(s, t): return s.loose[min(len(s.loose) - 1, int(round((t - s.hit) * FPS)))] if s.loose and t >= s.hit else None


class Kneel(Act):
    """The same for kneel.py: the knee on this back, the hands on this head, the weapon on this neck, whatever the two are built like."""
    def __init__(s, name, killer, victim, clips=None):
        s.name, s.a = name, kneel.ACTS[name]; s.K, s.V = Body2(killer), Body2(victim); s.kc, s.vc = clips or ("Exec_" + name, "Exec_" + name + "Victim"); s.hit, s.end, s.held = s.a["die"], s.a["length"], s.a["held"]; s.size = s.K.k / Body2("man").k, s.V.k / Body2("man").k; s.long = WEAPON[name][1]; s.up = s.dead = s.loose = None; s.shift, s.fix, s.knee = np.zeros(3), None, 0.
        s.blows = s.a.get("blows") or (2.6, 3.1, 3.7, 4.3); s.ground(); s.side = "r" if name == "fists" else "l"; B = Skin(s.V.b, 2)
        for _ in range(2):      # where they kneel or stand: above this body, so that the blows land on this one
            m = np.mean([s.missing(b) for b in s.blows], axis=0); s.shift = s.shift + m * ([1, 1, 0] if name == "axe1" else [.5, .5, 0])
        D, Y = s.lies(2.9, True); X = s.killer(2.9)[1]; at = X[I["calf_" + s.side]] if name != "axe1" else X[I["ball_l"]] * .5 + X[I["foot_l"]] * .5; q = B.at(D, Y, TRUNK + ("thigh_l", "thigh_r")); q = q[np.linalg.norm(q[:, :2] - at[:2], axis=1) < .07 * s.size[1]]; s.knee = float(np.clip((q[:, 2].max() if len(q) else .2) + (.085 if name == "axe1" else .075) * s.size[0] - at[2], -.12, .25)); s.knee *= name != "fists"; s.fix = np.array([s.missing(b) for b in s.blows]); s.fix = s.fix if name in ("axe1", "blunt1") else s.fix * 0 + s.fix.mean(0); s.miss = np.linalg.norm(np.mean([s.missing(b) for b in s.blows], axis=0)); s.clear_elbows(s.blows if name != "slash1" else np.arange(s.a["grab"], s.hit + .3, .3)); s.die()

    def cutoff(s): return s.name in ("slash1", "axe1")
    def point(s, t): X = s.killer(t)[1]; p, w = grip(X); return p + w * (kneel.saw(t) if s.name == "slash1" else s.a["reach"] * (s.long and 1)) if s.long else palm(X, "r")
    def missing(s, t): return s.marks(*s.lies(t, True))[1] - s.point(t)
    def on(s, t): return 1. if s.name == "slash1" else max(float(ease(b - .28, b - .02, t)) * (1 - float(ease(b + .10, b + .40, t))) for b in s.blows)

    def marks(s, D, Y):
        """kneel.marks on this body."""
        g = lambda b: Y[I[b]]; k = 1.2132 * s.size[1]; top, face = D[I["head"]] @ [0, 0, 1.], D[I["head"]] @ [0, -1., 0]
        if s.name == "slash1": return g("head") + (top * .12 - face * .075) * k, g("neck_01") * .5 + g("head") * .5 + face * .06 * k
        if s.name == "blunt1": return g("neck_01") * .5 + g("spine_03") * .5 + [0, .02, .15 * k], g("head") + top * .06 * k + [0, -.02, .085 * k]
        if s.name == "fists": return g("spine_03") * .55 + g("neck_01") * .45 + [0, -.08 * k, .14 * k], g("head") + (top * .05 + face * .10) * k
        return None, g("neck_01") * .6 + g("head") * .4 + [0, 0, .05 * k]

    def reaching(s, t):
        t = float(np.clip(t, 0, s.end - .034)); D, X = s.K.fk(*s.K.at(s.kc, t)); X = X + s.shift; other = "l" if s.side == "r" else "r"; axe = s.name == "axe1"; a, b = ((.15, .8), (5.1, 5.9)) if axe else (s.a.get("down", (1.0, 1.4)), s.a.get("up", (s.a["hit"] + .15, s.a["hit"] + .6))); kn = float(ease(*a, t)) * (1 - float(ease(*b, t)))
        low = min(X[I["ball_" + d]][2] - s.K.flat[2 + "lr".index(d)] for d in "lr") * (1 - kn); X = X - [0, 0, min(0., low)]; go = np.array([0, 0, s.knee * kn])
        if abs(go[2]) > .001:
            f = X[I["foot_" + other]].copy(); X = X + go * (.5 if axe else 1); D, X = arm_to(D, X, other, f - X[I["foot_" + other]], LEG)
            if axe: D, X = arm_to(D, X, "l", go * .5, LEG)
        w = kneel.striking(s.name, t)[2] if s.name == "slash1" else s.on(t)
        if w > .01 and s.fix is not None: D, X = arm_to(D, X, "r", np.array([np.interp(t, s.blows, c) for c in s.fix.T]) * w)
        end = s.a["hit"] if s.name == "slash1" else s.held; hold = float(ease(s.a["grab"] - .35, s.a["grab"] - .02, t)) * (1 - float(ease(end, end + .35, t)))
        if s.name == "fists": hold *= 1 - float(ease(.92, 1.17, t)) * (1 - float(ease(2.2, 2.6, t)))
        if hold > .01:
            E, Y = s.lies(min(t, s.hit - 1 / FPS), True); to = s.marks(E, Y)[0]
            if s.name == "fists": u = float(ease(1.6, 2.2, t)); to = (Y[I["upperarm_r"]] + np.array([-.17, 0, .12]) * s.size[1]) * (1 - u) + to * u
            D, X = arm_to(D, X, "l", (to - palm(X, "l")) * hold)
        return D, X

    def die(s):
        a, b = s.lies(s.hit - 1 / FPS, True), s.lies(s.hit, True); s.dead = s.loose = None
        if s.name == "axe1": s.dead, s.loose = limp.fall(s.V.b, [a, b], 4.5, off=True, head=np.array([.5, .35, .7]))
        else: s.dead, _ = limp.fall(s.V.b, [a, b], 4.5, off=s.cutoff())
        if s.name == "slash1": s.let_go = 6.70; s.at_cut = b[0][I["head"]].copy(), b[1][I["head"]].copy(); (M, x), (N_, y) = s.carried(s.let_go - 1 / FPS), s.carried(s.let_go); s.flight = limp.thrown(s.size[1], N_, y, (y - x) * FPS + [0, 0, .3], [2., -1., 3.], 4.)

    def carried(s, t):
        """The head in the fist that has it by the hair: it swings to hang straight down, and looks the way they do."""
        D, X = s.killer(t); p = palm(X, "l"); w = X[I["upperarm_l"]] - X[I["upperarm_r"]]; yaw = math.atan2(w[1], w[0]) - .5; c, z = math.cos(yaw), math.sin(yaw); Q = np.array([[c, -z, 0], [z, c, 0], [0, 0, 1.]]); u = float(ease(s.hit, s.hit + .9, t)); wag = .22 * math.exp(-(t - s.hit) / .9) * math.sin(7 * (t - s.hit)); Q = Q @ acts.about((1, 0, 0), math.degrees(wag)); M = acts.halfway(s.at_cut[0], Q, u); k = 1.2132 * s.size[1]
        return M, p - M @ np.array([0, .045, .185]) * (k / 1.2132) * 1.0

    def head_at(s, t):
        if t < s.hit or not s.cutoff(): return None
        if s.name == "axe1": return s.loose[min(len(s.loose) - 1, int(round((t - s.hit) * FPS)))]
        if t >= s.let_go: return s.flight[min(len(s.flight) - 1, int(round((t - s.let_go) * FPS)))]
        M, p = s.carried(t); u = float(ease(s.hit, s.hit + .12, t)); return M, p * u + s.at_cut[1] * (1 - u)


def act(name, killer, victim, clips=None, look=""):
    if name.startswith("spear"): return Spear(killer, victim, (name.split("_") + ["front"])[1])
    return Kneel(name, killer, victim, clips) if name in kneel.ACTS else Act(name, killer, victim, clips, look)


class Spear(Arms):
    """The long spear execution (scene.py) in the same shape; from the moment the point is out the body is limp. lies: front, back or side (then the foot turns them over first)."""
    def __init__(s, killer, victim, lies="front"):
        import drive, spear
        from scene import Scene
        S = s.S = Scene(killer, victim, lies); s.K, s.V, s.size, s.begin, s.end, s.hit, s.free, s.out, s.start = S.K, S.V, S.size, 0., drive.END + .6, drive.SET, drive.FREE, drive.OUT, S.start; s.reaching, s.name = S.killer, "spear"; s.dead = None; s.head_at = lambda t: None; s.fists = spear.palm, spear.shaft
        s.dead, _ = limp.fall(S.V.b, [S.lies(s.free - 1 / FPS), S.lies(s.free)], 4.); s.clear_elbows(np.arange(.9, s.out + .3, .3))
    def held_at(s, X): return s.fists[0](X, "r"), s.fists[1](X)

    def lies(s, t): return s.S.lies(t) if t < s.free or s.dead is None else s.dead[min(len(s.dead) - 1, int(round((t - s.free) * FPS)))]
    def weapon(s, t): X = s.killer(t)[1]; return s.fists[0](X, "r"), s.fists[1](X)
    def point(s, t): p, v = s.weapon(t); return p + v * s.S.reach(t)


def hunched(A):
    """How far a shoulder stands higher than its own arm asks for (shoulders.py), at worst: over 5 degrees somebody hunches."""
    bad = False
    for n, b, f, to in (("killer", A.K.b, A.killer, A.end - .1), ("victim", A.V.b, A.lies, A.hit - .05)):
        W = np.array([shoulders.raised(b["head"], *f(t)) for t in np.arange(getattr(A, "start", 0.), to, 1 / 15)]); over = W[..., 0] - W[..., 1]; i, d = np.unravel_index(over.argmax(), over.shape); bad |= over.max() > 5
        print("   shoulders, %s: %s, %.0f degrees over at worst (%s, %.1f s); on average up %.0f and %.0f" % (n, "HUNCHED" if over.max() > 5 else "fine", over.max(), "left right".split()[d], getattr(A, "start", 0.) + i / 15, *W[..., 0].mean(0)))
    return bad


def report(name, k, v, clips=None):
    A = act(name, k, v, clips)
    if hunched(A): print("   ^ let them down (tools/melee/shoulders.py)")
    if name.startswith("spear"): return A      # scene.py measures the rest
    R, Q = apart.Rods(A.K.b), apart.Rods(A.V.b); rows = []; T = np.arange(0, A.end, 1 / 15); print(f"{name} {k} on {v}: the weapon meets the spot {A.miss * -100:+.0f} cm too high; moved over {np.linalg.norm(A.shift) * 100:.0f} cm")
    for t in T: X = A.killer(t)[1]; p, w = grip(X); _, L, back, thick = WEAPON[name]; rows.append((t, apart.gaps(R, X, (p - w * back, p + w * L, thick), Q.at(A.lies(t)[1]))))
    print("  ", "; ".join("%s / %s %.0f at %.1f (%.1f-%.1f)" % (*q, *z) for q, z in sorted(apart.worst(rows, -2.).items(), key=lambda x: x[1][0])[:14]))
    J = [i for i, b in enumerate(BONES) if not any(z in b for z in ("thumb", "index", "middle", "ring", "pinky", "root", "Root"))]; T = np.arange(0, A.end, 1 / 30)
    for n, f, to in (("killer", A.killer, A.a.get("begin", A.end - .1)), ("victim", A.lies, A.hit - .05)):
        P = np.array([f(t)[1] for t in T if t < to])[:, J]; W = np.linalg.norm(np.diff(P, 2, axis=0), axis=2) * 900; o = []
        for _ in range(5): i, j = np.unravel_index(W.argmax(), W.shape); o.append("%.0f %s %.2f" % (W[i, j], BONES[J[j]], (i + 1) / 30)); W[max(0, i - 5):i + 6] = 0
        print("   jumps,", n, "; ".join(o))
    return A


if __name__ == "__main__":
    import bodies
    for x in sys.argv[2:]: k, v, *c = x.split(","); report(sys.argv[1], k, v, (c[0], c[0] + "V") if c else None)      # a third name: a try's clips
