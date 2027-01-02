"""Weight, one rule for whoever is on the ground (sneed 2026-12-29: "why do they float ... why can't they just rest on the ground with laws of physics, squirms is ok but they don't fly,
they push off stuff"). Two ends carry a body: behind the hips, or the knees where he is up on them; in front the chest, or hands and elbows that push off the ground, or whoever holds him up.
An end that nothing carries falls until something does. Legs lie on the ground between two kicks: a kick begins and ends there.

    PAIR_WORK=... python3 tools/executions/weight.py --bake NAME ...      after a victim's clip was built, before togame.py
    PAIR_WORK=... python3 tools/executions/weight.py [NAME ...] [--who killer,victim ...]     the check, on the drawn skin: who floats, and wrists that spin

A new act gets it by calling `settle` on its victim."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *
from roll import LOW

TOE, KICK, SQUIRM = .022, .27, .012       # how low the ball of a foot lies; how high a kick goes; how far hips and chest may lift without anything under them (m)
bell = lambda w: (lambda k: k / k.sum())(np.exp(-.5 * (np.arange(-3 * w, 3 * w + 1) / w) ** 2))
def run(x, w): return np.convolve(np.pad(x, 3 * w, "edge"), bell(w), "valid")
def floor_of(x, reach=12, w=4): return np.minimum(run(np.array([x[max(0, i - reach):i + reach + 1].min() for i in range(len(x))]), w), x)      # the height it keeps coming back to
step = lambda a, b, x: float(ease(a, b, x))
LIES = dict(Hips=(.078, .125), Spine2=(.133, .125), Head=(.11, .075))      # how high these joints are when they lie, on the front and on the back: a body has a belly and a chest


def tilted(m, R, X, a, b, z):
    """The bone a (its far end is b) turned up or down until b is at height z."""
    d = X[m.i[b]] - X[m.i[a]]; l = np.linalg.norm(d); s = np.clip((z - X[m.i[a]][2]) / l, -.999, .999); flat = d * [1, 1, 0]; far = np.linalg.norm(flat)
    if far < .02: return
    m.turn(R, a, between(d, flat / far * l * np.sqrt(1 - s * s) + [0, 0, l * s]))


def facing(m, X):
    """1 on the back, -1 on the front."""
    g = lambda n: X[m.i[n]]; return np.cross(unit(g("LeftArm") - g("RightArm")), unit(g("Neck") - g("Hips")))[2]


def ends(m, X):
    """(how far the hind end is off whatever could carry it, the fore end, how far up on the knees, how far the fore end has to be carried at all)"""
    g = lambda n: X[m.i[n]]; back = step(-.3, .3, facing(m, X)); low = LOW | {k: a * (1 - back) + b * back for k, (a, b) in LIES.items()}; gap = lambda n: g(n)[2] - low[n.replace("Left", "").replace("Right", "")]; up = {}
    for S in ("Left", "Right"): d = g(S + "UpLeg") - g(S + "Leg"); up[S] = step(.25, .50, d[2] / np.linalg.norm(d))
    knee = min(max(gap(S + "Leg"), 0) + (1 - up[S]) * .5 for S in up); hind = min(gap("Hips"), knee); d = g("Spine2") - g("Hips"); steep = step(.55, .85, d[2] / np.linalg.norm(d)); k = max(up.values())
    flat = unit(d * [1, 1, 0]); com = g("Hips") * .45 + g("Spine2") * .40 + g("Head") * .15; ahead = min((com - g(S + "Leg")) @ flat for S in up); need = 1 - k * max(steep, 1 - step(.0, .16, ahead))
    return hind, min([gap("Spine2"), gap("Head") + .04] + [gap(S + b) for S in up for b in ("Hand", "ForeArm")]), k, need


def settle(m, P, Rs, held=()):
    """held: from when to when somebody holds the fore end up (s)."""
    P, Rs = np.array(P), np.array(Rs); n = len(P); T = np.arange(n) / FPS; hold = np.array([max([0.] + [step(a, a + .25, t) * (1 - step(b, b + .30, t)) for a, b in held]) for t in T]); i = m.i; SS = ("Left", "Right"); had = {S: P[:, i[S + "Hand"]].copy() for S in SS}
    for _ in range(3):      # a part that comes down changes what carries the other
        E = np.array([ends(m, X) for X in P]); hind = run(np.maximum(E[:, 0] - SQUIRM, 0), 2); fore = run(np.maximum(E[:, 1] - SQUIRM, 0) * E[:, 3] * (1 - hold), 2)
        if max(hind.max(), fore.max()) < .004: break
        for f in range(n):
            X = P[f]; hip = X[i["Hips"]] - [0, 0, hind[f]]; d = X[i["Spine2"]] - X[i["Hips"]]; flat = np.linalg.norm(d[:2]); keep_ = E[f, 3] * (1 - hold[f]); by = (fore[f] - hind[f]) * keep_      # what carries itself on the knees or hangs in a hand comes down as it is
            if keep_ > .01 and fore[f] < .004: by = -min(hind[f], max(0., .30 - 0)) * 1.0 * keep_
            if flat > .05 and abs(by) > 5e-4:
                T_ = about(np.cross(d, [0, 0, 1.]), -np.degrees(np.clip(by / flat, -.45, .45)))
                for b, u in (("Spine", .35), ("Spine1", .35), ("Spine2", .30)): m.turn(Rs[f], b, about(np.cross(d, [0, 0, 1.]), -np.degrees(np.clip(by / flat, -.45, .45)) * u * 1.6))
            P[f] = m.fk(Rs[f], hip)
        for S in SS:      # a hand on the ground stays there, any other goes along but not into it
            for f in range(n):
                X = P[f]; h = X[i[S + "Hand"]]; on = 1 - step(.05, .12, had[S][f][2]); to = h * (1 - on) + had[S][f] * on; to[2] = max(to[2], LOW["Hand"])
                if np.linalg.norm(to - h) > .001: m.limb(Rs[f], X, (S + "Arm", S + "ForeArm", S + "Hand"), to, pole=X[i[S + "ForeArm"]] - (X[i[S + "Arm"]] + h) / 2 + [0, 0, .02]); P[f] = m.fk(Rs[f], X[i["Hips"]])
    lack = run(np.array([max(0., LIES["Head"][0] * (1 - u) + LIES["Head"][1] * u - X[i["Head"]][2]) for X in P for u in [step(-.3, .3, facing(m, X))]]), 2)      # the face stays off the ground: the neck bends back
    for f in np.nonzero(lack > .002)[0]:
        X = P[f]; d = X[i["Head"]] - X[i["Spine2"]]; far = np.linalg.norm(d); ax = np.cross(d, [0, 0, 1.]); by = np.degrees(min(.7, lack[f] / max(.08, np.linalg.norm(d[:2]))))
        for b, u in (("Spine2", .3), ("Neck", .8)): m.turn(Rs[f], b, about(ax, by * u))
        P[f] = m.fk(Rs[f], X[i["Hips"]])
    prone = np.array([step(-.2, .2, -facing(m, X)) for X in P])
    for S in SS:
        hipj, knee, foot, toe = (i[S + b] for b in ("UpLeg", "Leg", "Foot", "ToeBase")); K = P[:, knee, 2] - LOW["Leg"]; F = np.minimum(P[:, foot, 2] - LOW["Foot"], P[:, toe, 2] - TOE); d = P[:, hipj] - P[:, knee]; up = np.array([step(.25, .50, v[2] / np.linalg.norm(v)) for v in d])
        both = floor_of(np.maximum(np.minimum(K, F), 0)); kk, ff = floor_of(np.maximum(K, 0)), floor_of(np.maximum(F, 0)); lie = np.maximum(prone, up); k_to = np.maximum(K, 0) - (both * (1 - lie) + kk * lie); f_to = np.maximum(F, 0) - (both * (1 - lie) + ff * lie)
        k_to = k_to * (1 - lie) + np.minimum(k_to, .05) * lie * (1 - up); f_to = np.where(f_to > KICK * .6, KICK * .6 + KICK * .4 * np.tanh((f_to - KICK * .6) / (KICK * .4)), f_to); k_to, f_to = run(k_to, 1), run(f_to, 1)
        for f in range(n):
            X = P[f]; hip = X[i["Hips"]]; off = min(X[foot][2] - LOW["Foot"], X[toe][2] - TOE); ankle = X[foot][2] - off; tilted(m, Rs[f], X, S + "UpLeg", S + "Leg", k_to[f] + LOW["Leg"]); X = m.fk(Rs[f], hip); tilted(m, Rs[f], X, S + "Leg", S + "Foot", f_to[f] + ankle); P[f] = m.fk(Rs[f], hip)
        for f in range(n):      # the turn of the shin moves the toes as well: once more by what is left
            X = P[f]; hip = X[i["Hips"]]; off = min(X[foot][2] - LOW["Foot"], X[toe][2] - TOE); tilted(m, Rs[f], X, S + "Leg", S + "Foot", X[foot][2] + f_to[f] - off); P[f] = m.fk(Rs[f], hip)
    return P, Rs


def on_skin(S, bare, end):
    """For one drawn body, at every moment: (when, how far it comes up or down, how far the neck bends back, each hand up, each leg down, each shin down)."""
    from scene import nod, soft, swung_leg, TRUNK, HEAD_
    from play import I
    when = np.arange(0, end, 1 / 15); raw = [bare(t) for t in when]; low = lambda D, X, bones, k=6: np.partition(S.at(D, X, bones)[:, 2], k)[k]; carry = TRUNK + tuple(b + d for b in ("thigh_", "calf_") for d in "lr"); up = np.array([-.012 - low(D, X, carry, 25) for D, X in raw])
    up = np.maximum(run(up, 1), run(np.array([up[max(0, i - 1):i + 2].max() for i in range(len(up))]), 1) - .015); raw = [(D, X + [0, 0, u]) for (D, X), u in zip(raw, up)]
    nods = soft(np.array([next((g for g in range(0, 61, 3) if low(*nod(D, X, g), HEAD_) > -.012), 60) for D, X in raw], float), 1, 1.3); drops = []
    for d in "lr":
        a = I["thigh_" + d]; gap = np.array([low(D, X, ("calf_" + d, "foot_" + d, "ball_" + d)) + .01 for D, X in raw]); flat = np.array([1 - step(.25, .50, (X[a] - X[I["calf_" + d]])[2] / np.linalg.norm(X[a] - X[I["calf_" + d]])) for _, X in raw]); by = np.where(gap > 0, floor_of(np.maximum(gap, 0), 6, 2), gap) * flat
        drops.append(run(np.array([np.degrees(b / max(.3, np.linalg.norm((X[I["foot_" + d]] - X[a])[:2]))) for b, (_, X) in zip(by, raw)]), 1))
    raw = [swung_leg(*swung_leg(*nod(D, X, g), "l", l), "r", r) for (D, X), g, l, r in zip(raw, nods, *drops)]
    for d in "lr":      # a shin whose knee lies on the ground lets its foot down as well, between two kicks
        a, foot = I["calf_" + d], ("foot_" + d, "ball_" + d); gap = np.maximum([low(D, X, foot) + .005 for D, X in raw], 0); on = np.array([1 - step(.03, .10, low(D, X, ("calf_" + d,))) for D, X in raw])
        drops.append(run(np.array([np.degrees(b / max(.2, np.linalg.norm((X[I["foot_" + d]] - X[a])[:2]))) for b, (_, X) in zip(floor_of(gap, 9, 2) * on, raw)]), 1))
    raw = [swung_leg(*swung_leg(D, X, "l", l, "calf_"), "r", r, "calf_") for (D, X), l, r in zip(raw, *drops[2:])]
    hands = [soft(np.array([max(0., -.010 - low(D, X, ("hand_" + d, "lowerarm_" + d) + tuple(b for b in I if b.endswith("_" + d) and b.split("_")[0] in ("thumb", "index", "middle", "ring", "pinky")))) for D, X in raw]), 1, 1.) for d in "lr"]; return when, up, nods, hands, drops


def laid_on(D, X, up, nods, hl, hr, ll, lr, sl, sr, H=None):
    from scene import nod, swung_leg, arm_to
    D, X = nod(D, X + [0, 0, float(up)], float(nods))
    for d, u in (("l", ll), ("r", lr)): D, X = swung_leg(D, X, d, float(u))
    for d, u in (("l", sl), ("r", sr)): D, X = swung_leg(D, X, d, float(u), "calf_")
    for d, u in (("l", hl), ("r", hr)):
        if u > .002: D, X = arm_to(D, X, d, np.array([0, 0, float(u)]))
        if H is not None: from play import limber; D, X = limber(H, D, X, d)
    return D, X



def bake(name):
    """Legs and feet that come down on the middling body's skin come down in the clip as well: that is all the game sees of this. Again and again until nothing is left."""
    import play, bodies, stage
    for go in range(3):
        for b in stage._b.values(): b.clips.clear()      # (it remembers the clip as it was)
        A = play.act(name, "smith", "drifter"); clip = A.vc; m = Man(clip); P, R = m.P.copy(), m.R.copy(); most = 0.
        for f in range(len(P)):
            t = min(f / FPS, A.hit + .1)
            hip = P[f][m.i["Hips"]].copy()
            for k, (S, b) in enumerate((("Left", "UpLeg"), ("Right", "UpLeg"), ("Left", "Leg"), ("Right", "Leg"))):
                by = float(np.interp(t, A.when, A.drops[k])); X = m.fk(R[f], hip); way = (X[m.i[S + "Foot"]] - X[m.i[S + b]]) * [1, 1, 0]
                if abs(by) > .2 and np.linalg.norm(way) > .03: m.turn(R[f], S + b, about(np.cross(way, [0, 0, -1.]), by)); most = max(most, abs(by))
            P[f] = m.fk(R[f], hip)
        keep(m, P, R, clip); print(f"{clip}: a leg came down by at most {most:.0f} degrees; {hardest(m, P)}", flush=True)
        if most < 4: break


AIR, CURL, FLINCH, LEG, LONG, BEND, SPIN = .035, .10, .75, .05, 1.3, 82., 1700.       # what the check lets pass: an end off the ground (m), curled up under a blow, for so long (s); a leg off it (a kick, or stiff with pain); a wrist's bend (degrees), its turn against the forearm (degrees/s)
HANDS_ON = dict(slash1=(1.2, 9.), slash2=(.3, 9.), axe2=(.3, 9.), blunt2=(.3, 9.), fists=(.6, 6.4))       # when the killer holds the victim's fore end up by hair or collar, or throws them over


def longest(bad, dt):
    """(seconds, from when) of the longest run of True."""
    best = (0., 0.); k = 0
    for i, b in enumerate(bad): k = k + 1 if b else 0; best = max(best, (k * dt, (i + 1 - k) * dt))
    return best


def check(name, killer, victim):
    import play, bodies, stage
    from play import I, BONES, Skin
    from scene import TRUNK, HEAD_
    A = play.act(name, killer, victim); B = Skin(A.V.b, 2); dt = 1 / 15; T = np.arange(0, A.free if name == "spear" else A.hit, dt); low = lambda D, X, bones, k=6: np.partition(B.at(D, X, bones)[:, 2], k)[k] + .012; F = []
    for t in T:
        D, X = A.lies(t); hand = min(low(D, X, ("hand_" + d, "lowerarm_" + d)) for d in "lr"); legs = [min(low(D, X, ("calf_" + d,)), low(D, X, ("foot_" + d, "ball_" + d))) for d in "lr"]
        hind = min(low(D, X, ("pelvis", "thigh_l", "thigh_r")), *legs); fore = min(low(D, X, tuple(b for b in TRUNK if "spine" in b)), low(D, X, HEAD_), hand); x = X[I["spine_03"]] - X[I["pelvis"]]; up = max(step(.25, .5, (X[I["thigh_" + d]] - X[I["calf_" + d]])[2] / np.linalg.norm(X[I["thigh_" + d]] - X[I["calf_" + d]])) for d in "lr")
        F.append((hind, fore * (1 - max(up * .999, step(.55, .85, x[2] / np.linalg.norm(x)))), *legs))
    F = np.array(F); a, b = HANDS_ON.get(name, (9., 9.)); F[(T >= a) & (T <= b), 1] = 0; said = [f"hind end {F[:, 0].max() * 100:.0f} cm up at {T[F[:, 0].argmax()]:.1f}, fore end {F[:, 1].max() * 100:.0f} at {T[F[:, 1].argmax()]:.1f} (for {longest(F[:, 1] > AIR, dt)[0]:.1f} s)"]; ok = F[:, :2].max() < CURL and max(longest(F[:, k] > AIR, dt)[0] for k in (0, 1)) <= FLINCH
    over = max(longest(F[:, k] > LEG, dt) for k in (2, 3)); said.append(f"a leg off the ground {over[0]:.1f} s from {over[1]:.1f}"); ok &= over[0] <= LONG
    for who, P, f, end in (("killer", A.K, A.killer, A.end), ("victim", A.V, A.lies, T[-1])):
        H = Skin(P.b, 2).H; W = []
        for t in np.arange(getattr(A, "start", 0.) if who == "killer" else 0., end, 1 / 30):
            D, X = f(t); W.append([D[I["lowerarm_" + d]].T @ D[I["hand_" + d]] for d in "lr"])
        W = np.array(W); u = np.array([unit(H[I["hand_" + d]] - H[I["lowerarm_" + d]]) for d in "lr"]); turned = lambda M: np.degrees(np.arccos(np.clip((np.trace(M, axis1=-2, axis2=-1) - 1) / 2, -1, 1)))
        bend = np.degrees(np.arccos(np.clip(np.einsum("sa,fsab,sb->fs", u, W, u), -1, 1))); spin = turned(np.swapaxes(W[:-1], -1, -2) @ W[1:]) * 30; i, j = (np.unravel_index(x.argmax(), x.shape) for x in (bend, spin))
        said.append(f"{who}'s wrists bend {bend.max():.0f} ({'lr'[i[1]]} {i[0] / 30:.1f} s), turn {spin.max():.0f}/s ({'lr'[j[1]]} {j[0] / 30:.1f} s)"); ok &= bend.max() < BEND and spin.max() < SPIN
    print(f"{'ok ' if ok else 'BAD'} {name:7}{killer:>7} on {victim:8}" + "; ".join(said), flush=True); return ok


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["--bake"]: [bake(n) for n in a[1:]]; sys.exit()
    k = a.index("--who") if "--who" in a else len(a); names, pairs = a[:k] or "slash1 axe1 blunt1 fists slash2 axe2 blunt2 spear".split(), a[k + 1:] or ["smith,drifter", "slight,huge", "huge,slight"]
    sys.exit(0 if all([check(n, *p.split(",")) for n in names for p in pairs]) else 1)
