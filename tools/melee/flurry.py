"""The flurry of blows' clip: two punches of a recorded boxer, then a karate front kick, stepping punch and high roundhouse kick (CMU motion library, cmu.py),
one body flowing through all five in 1.1 seconds and back into the fists' own guard.

  python3 tools/melee/flurry.py      PAIR_WORK/clips/Flurry.npz, and the path of its feet for the sim; then tools/executions/tofbx.py makes the .fbx
The body goes forward by its own footwork: whichever foot carries it stands still, so nothing slides."""
import json, sys
import numpy as np
import cmu
from landing import between, foot, mix
from thrust import CLIPS, Rig, about, ease, unit

ROOT = __file__.rsplit("/tools/", 1)[0] if "/tools/" in __file__ else "."
FPS, LONG = 30, 47
KNUCKLES, SOLE = .09, .10          # metres from the wrist, the ankle to what lands
HITS = (4, 9, 17, 24, 33)
# take, mirrored, (frame, second of the take) pairs, when it comes in over which frames
PARTS = [("14_02-boxing", True, ((0, 12.86), (4, 13.05), (9, 13.27), (13, 13.42)), None),
         ("135_04-front-kick", False, ((8, 2.70), (12, 2.90), (17, 3.12), (24, 3.44)), (9.0, 13.0)),
         ("135_09-oiduki", False, ((18, 2.28), (24, 2.54), (29, 2.68)), (18.4, 22.4)),
         ("135_07-mawashigeri", False, ((24, 3.20), (28, 3.44), (33, 3.68), (36, 3.80), (47, 4.3)), (25.0, 28.5))]
GUARD = ("BoxingGuard", (0., 2.5), (36.5, 46.))      # the stance it comes out of and goes back to
CARRIED = (("Left", 0, 23), ("Right", 23, 37), ("Left", 37, 99))      # which foot stands
STANDS = (("Left", 0, 23, None), ("Right", 0, 9, None), ("Right", 23, 39, None), ("Left", 42, 99, None), ("Right", 46, 99, "end"))
# How whoever it meets reels: the head snaps back, then round, folded back a step by the side kick, back again, and round by the last, which comes from their right.
REEL = ({"swing": "Rising"}, {"swing": "Backhand"}, {"swing": "Thrust", "reels": 1}, {"swing": "Rising"}, {"swing": "Backhand"})
RAISE, LEAN = 27., 13.                               # the last kick up to its own head: degrees the leg goes higher, and of them how much by the hips
SIDES = ("Left", "Right")
# The whole body in every blow. How far hips and chest are turned (degrees, minus: left side first), frame by frame between these; None: as recorded.
HIPS = ((0, -46), (2, -40), (4, -56), (6.5, -20), (9, 26), (12, 12), (15, 12), (17, 14), (19, 16), (21, 2), (24, 32), (26, 22), (28, -7), (30, None), (47, None))
CHEST = ((0, -37), (2, -28), (4, -62), (6.5, -12), (9, 52), (12, 16), (15, -8), (17, -16), (20, -26), (22, 8), (24, 56), (26.5, 20), (29, -24), (31, -36), (33, -30), (36, -42), (39, -62), (47, None))
# Each fist: comes off the guard, lands with the arm out, is back again (frames). The next is on its way while the last one goes back.
FISTS = (("Left", 0, 4, 9), ("Right", 4.3, 9, 14), ("Right", 19.2, 24, 29.5))
PUSH = ("Right", 14.5, 17, 19.5)                       # the first kick: the leg goes out, is straight, comes back
FACE = 1.20                                          # how high they aim (1.5 m body): the upper chest and the chin
# The weight goes into them: how far the hips go ahead of the feet, how far down (metres), how far the back leans forward and to its left (degrees) on top of the takes.
DRIVE = ((0, 0, 0, 0, 0), (2, -.02, -.02, 2, 0), (4, .07, -.03, 9, -4), (6.5, .05, -.03, 8, 0), (9, .13, -.05, 16, 7), (12.5, .03, -.01, 5, 2), (15, 0, 0, -2, 0), (17, .02, 0, -6, 0), (20, .02, 0, 6, -4), (24, .13, -.02, 17, 7), (26.5, .08, -.01, 10, 3), (29.5, 0, 0, 0, 0), (40, 0, 0, 0, 0), (47, 0, 0, 0, 0))
# Where a hand is that isn't striking: from its place in the guard, in the chest's own directions (out to its side, back, up; metres). The arm of the kicking side swings down and back past the leg.
IDLE = {"Left": ((0, 0, 0, 0), (16, .02, 0, .02), (24, 0, .02, 0), (27.5, .03, 0, 0), (31, .14, .12, -.26), (33.5, .18, .24, -.42), (37, .12, .12, -.26), (44, 0, 0, 0), (47, 0, 0, 0)),
        "Right": ((0, 0, 0, 0), (12, .06, .02, -.05), (15, .24, .18, -.24), (17.5, .26, .24, -.32), (20, .10, .10, -.12), (24, 0, 0, 0), (31, 0, -.04, .04), (36, 0, -.04, .04), (44, 0, 0, 0), (47, 0, 0, 0))}


def swap(n): return n.replace("Left", "#").replace("Right", "Left").replace("#", "Right").replace(".L", "#").replace(".R", ".L").replace("#", ".R")


def smooth(x, a, b): return float(ease(np.clip((x - a) / (b - a), 0, 1)))


def sample(D, h, t):
    f = t * cmu.FPS; k = int(f); return mix(D[k], D[k + 1], f - k), h[k] * (1 - f + k) + h[k + 1] * (f - k)


def stand2(B, D, hip, side, at, turn, knee0):
    """The foot there and turned so, the knee the way it went before."""
    U, L, F = (B.i[side + n] for n in ("UpLeg", "Leg", "Foot")); a = B.at(D, hip, side + "UpLeg"); l1, l2 = np.linalg.norm(B.H0[L] - B.H0[U]), np.linalg.norm(B.H0[F] - B.H0[L]); v = at - a; d = min(np.linalg.norm(v), (l1 + l2) * .998); u = unit(v)
    pole = knee0 - a; pole = unit(pole - u * (pole @ u)); c = (l1 * l1 + d * d - l2 * l2) / (2 * l1 * d); knee = a + u * l1 * c + pole * l1 * np.sqrt(max(0, 1 - c * c)); end = a + u * d
    D[U] = between(D[U] @ (B.H0[L] - B.H0[U]), knee - a) @ D[U]; D[L] = between(D[L] @ (B.H0[F] - B.H0[L]), end - knee) @ D[L]; old = D[F].copy(); D[F] = turn
    for n in B.n:
        if n.startswith(side + "Toe"): D[B.i[n]] = turn @ old.T @ D[B.i[n]]


def through(keys, f, own=None):
    """A smooth line through (frame, value) that never swings past them; None takes the recorded one."""
    x = np.array([k[0] for k in keys], float); y = np.array([[own(k[0]) if v is None else v for v in k[1:]] for k in keys], float); h = np.diff(x)[:, None]; k = np.diff(y, axis=0) / h; m = np.zeros_like(y)
    with np.errstate(divide="ignore", invalid="ignore"): m[1:-1] = np.where(k[:-1] * k[1:] > 0, 2 * k[:-1] * k[1:] / (k[:-1] + k[1:]), 0)
    f = np.asarray(f, float); q = np.clip(np.searchsorted(x, f, "right") - 1, 0, len(h) - 1); u = ((f - x[q]) / h[q, 0])[:, None]; g = h[q]
    return (1 + 2 * u) * (1 - u) ** 2 * y[q] + u * (1 - u) ** 2 * g * m[q] + u * u * (3 - 2 * u) * y[q + 1] + u * u * (u - 1) * g * m[q + 1]


def spin(D, i, n): x = D[i[n]] @ [1., 0, 0]; return np.degrees(np.arctan2(x[1], x[0]))


def whole(B, D, hips, guard):
    """Hips and shoulders drive every blow, the fists go straight out and snap back, the eyes stay on whoever it is for."""
    i = B.i; frames = np.arange(LONG + 1.); legs = [k for n, k in i.items() if any(x in n for x in ("Leg", "Foot", "Toe"))]; up = [0, 0, 1.]
    h0 = np.array([spin(D[f], i, "Hips") for f in range(LONG + 1)]); c0 = np.array([spin(D[f], i, "Spine2") for f in range(LONG + 1)])
    # As recorded from the last given frame on: keys with None follow the take itself.
    def want(keys, own):
        w = through(keys, frames, lambda f: own[int(round(f))])[:, 0]; free = min((k[0] for k in keys if k[1] is None), default=99); return np.where(frames >= free, own, w)
    hw, cw = want(HIPS, h0), want(CHEST, c0); G = guard[i["Spine2"]]; gs = {}
    for s in SIDES: gs[s] = {n: G.T @ guard[i[s + n]] for n in ("Shoulder", "Arm", "ForeArm", "Hand")}
    zero = np.zeros(3); rest = {s: G.T @ (B.at(guard, zero, s + "Hand") - B.at(guard, zero, "Spine2")) for s in SIDES}; idle = {s: through(IDLE[s], frames) for s in SIDES}; drive = through(DRIVE, frames)
    for f in range(LONG + 1):
        d = D[f]; hip = hips[f]; feet = {s: (foot(B, d, hip, s), d[i[s + "Foot"]].copy(), B.at(d, hip, s + "Leg")) for s in SIDES}
        go, dip, bow, tilt = drive[f]; hips[f] = hip = hip + [0, 0, dip]
        for s in SIDES: feet[s] = (feet[s][0] + [0, go, 0], feet[s][1], feet[s][2] + [0, .6 * go, 0])
        T = about(up, hw[f] - h0[f]); d[:] = T @ d
        for s in SIDES:                                # the feet stay where the takes have them
            stand2(B, d, hip, s, feet[s][0], feet[s][1], feet[s][2])
        q, a, c, b = PUSH; u = smooth(f, a, c) * (1 - smooth(f, c, b))
        if u > 0:                                      # the first kick goes in with the leg straight
            top = B.at(d, hip, q + "UpLeg"); ankle = foot(B, d, hip, q); far = sum(np.linalg.norm(B.H0[i[q + x]] - B.H0[i[q + y]]) for x, y in (("Leg", "UpLeg"), ("Foot", "Leg")))
            stand2(B, d, hip, q, ankle + (top + unit(ankle + [0, 0, .02] - top) * far * .985 - ankle) * u, d[i[q + "Foot"]].copy(), B.at(d, hip, q + "Leg"))
        more = cw[f] - spin(d, i, "Spine2")
        for n, k in i.items():
            if n in ("Hips",) or k in legs or "Glute" in n: continue
            d[k] = about(up, more * {"Spine": .34, "Spine1": .7}.get(n, 1.)) @ d[k]
        for n, k in i.items():
            if n in ("Hips",) or k in legs or "Glute" in n: continue
            q = {"Spine": .4, "Spine1": .75}.get(n, 1.); d[k] = about([0, 1., 0], tilt * q) @ about([1., 0, 0], bow * q) @ d[k]
        # Eyes front.
        d[i["Head"]] = about([1., 0, 0], -bow * .7) @ d[i["Head"]]; look = d[i["Head"]] @ [0, -1., 0]; turn = np.degrees(np.arctan2(look[0], -look[1])); d[i["Head"]] = about(up, -turn * .9) @ d[i["Head"]]; d[i["Neck"]] = about(up, -turn * .5) @ d[i["Neck"]]
        C = d[i["Spine2"]]; root = B.at(d, hip, "Spine2")
        for s in SIDES:
            o = 1. if s == "Left" else -1.; e = 0.
            for q, a, c, b in FISTS:
                if q == s and a < f < b: e = max(e, ((f - a) / (c - a)) ** 1.6 if f <= c else (1 - ease((f - c) / (b - c))) ** 1.15)
            out = idle[s][f]
            for n in ("Shoulder", "Arm", "ForeArm", "Hand"): d[i[s + n]] = C @ gs[s][n]
            if e > 0:                                   # the shoulder goes with the fist
                ax = np.cross(C @ [0, 0, 1.], [0, -1., 0]); d[i[s + "Shoulder"]] = about(C @ [0, 0, 1.], -o * 16 * e) @ d[i[s + "Shoulder"]]
            home = root + C @ (rest[s] + [out[0] * o, out[1], out[2]]); sh = B.at(d, hip, s + "Arm"); long = sum(np.linalg.norm(B.H0[i[s + x]] - B.H0[i[s + y]]) for x, y in (("ForeArm", "Arm"), ("Hand", "ForeArm")))
            dy = np.sqrt(max(.01, (long * .984) ** 2 - (sh[0] - .03 * o) ** 2 - (FACE - sh[2]) ** 2)); goal = np.array([.03 * o, sh[1] - dy, FACE]); w = home * (1 - e) + goal * e
            pole0 = C @ (G.T @ (B.at(guard, zero, s + "ForeArm") - .5 * (B.at(guard, zero, s + "Arm") + B.at(guard, zero, s + "Hand")))); low = np.hypot(out[0], out[2])
            pole = unit(unit(pole0) * (1 - e) + np.array([.55 * o, .1, -1.]) * e + C @ [.35 * o, .5, -.8] * low * 3)
            B.reach(d, hip, s, w, d[i[s + "Hand"]].copy(), pole)
            line = unit(B.at(d, hip, s + "Hand") - B.at(d, hip, s + "ForeArm")); flat = between(B.H0[i[s + "Hand"]] - B.H0[i[s + "ForeArm"]], line); own = d[i[s + "ForeArm"]].copy()
            d[i[s + "ForeArm"]] = mix(own, flat, .55 * e); d[i[s + "Hand"]] = mix(own @ gs[s]["ForeArm"].T @ gs[s]["Hand"], flat, e)      # knuckles up as the arm is out


def main():
    B = Rig("BoxingGuard", Rig("Rig")); i = B.i; M = np.diag([-1., 1, 1]); other = [i[swap(n)] for n in B.n]; guard, gh = B.D[0], B.P[0, i["Hips"]] * [0, 0, 1]
    fingers = [n for n in B.n if "Hand" in n and not n.endswith("Hand")]; takes = {}
    for take, turned, when, _ in PARTS:
        D, h = cmu.read(take, B)
        if turned: D = M @ D[:, other] @ M; h = h @ M
        takes[take] = D, h
    D = np.empty((LONG + 1, len(B.n), 3, 3)); hips = np.zeros((LONG + 1, 3))
    for f in range(LONG + 1):
        d = None
        for take, _, when, into in PARTS:
            if d is not None and f < into[0]: continue
            x, z = sample(*takes[take], float(np.interp(f, *zip(*when)))); u = 1 if into is None else smooth(f, *into); d, e = (x, z[2]) if d is None else (mix(d, x, u), e * (1 - u) + z[2] * u)
        # The last kick comes round: what the karateka turns on past it is taken back as the foot comes down.
        w = 1 - smooth(f, *GUARD[1]) + smooth(f, *GUARD[2]); d = mix(d, guard, w); hips[f, 2] = e * (1 - w) + gh[2] * w; D[f] = d
    # The last kick as high as his own head: leg and hips go up together, the back leans away, the standing leg stretches.
    for f in range(LONG + 1):
        u = smooth(f, 28.5, 33) * (1 - smooth(f, 34, 38.5))
        if u <= 0: continue
        h = hips[f]; at = lambda n: B.at(D[f], h, n); foot_ = foot(B, D[f], h, "Left"); way = unit((foot_ - h) * [1, 1, 0]); ax = np.cross(way, [0, 0, 1]); hipT, legT = about(ax, LEAN * u), about(ax, RAISE * u); back = about(ax, LEAN * .8 * u)
        for n, k in i.items():
            leg = n.startswith("Left") and any(x in n for x in ("Leg", "Foot", "Toe")); D[f, k] = (legT if leg else hipT if n == "Hips" or n.startswith("Right") and any(x in n for x in ("Leg", "Foot", "Toe")) or "Glute" in n else back) @ D[f, k]
        D[f, i["Head"]] = about(ax, -LEAN * .8 * u) @ D[f, i["Head"]]; hips[f, 2] += .035 * u
    whole(B, D, hips, guard)
    sys.path.insert(0, ROOT + "/tools/executions"); from spear import fists; closed = fists()      # hands closed round nothing, as round a grip
    for n in fingers:
        side = "Left" if n.startswith("Left") else "Right"; h, k = i[side + "Hand"], i[n]; D[:, k] = D[:, h] @ (B.R0[h] @ closed[n] @ B.R0[k].T) if n in closed else D[:, h] @ guard[h].T @ guard[k]
    for n in B.n:
        if "Breast" in n: D[:, i[n]] = D[:, i["Spine2"]] @ guard[i["Spine2"]].T @ guard[i[n]]
        if "Glute" in n: D[:, i[n]] = D[:, i["Hips"]] @ guard[i["Hips"]].T @ guard[i[n]]
    # The way of the body: the standing foot stays where it is, a little smoothed.
    free = lambda s: np.array([foot(B, D[f], [0, 0, hips[f, 2]], s) for f in range(LONG + 1)]); rel = {s: free(s) for s in SIDES}; path = np.zeros((LONG + 1, 3))
    for f in range(1, LONG + 1):
        s = next(c[0] for c in CARRIED if c[1] < f <= c[2]); path[f] = path[f - 1] - (rel[s][f] - rel[s][f - 1]) * [1, 1, 0]
    for f in range(1, 11): path[f] = path[11] * f / 11
    w = np.exp(-.5 * (np.arange(-4, 5) / 1.3) ** 2); w /= w.sum(); wide = np.concatenate([np.repeat(path[:1], 4, 0), path, np.repeat(path[-1:], 4, 0)]); path = np.stack([np.convolve(wide[:, k], w, "valid") for k in range(3)], 1); path -= path[0]
    # Where each foot stands, and from when to when; between them it flies as recorded.
    spots = {s: [] for s in SIDES}
    for s, a, b, at in STANDS:
        p = rel[s][a] + path[a] if at is None else rel[s][LONG] + path[LONG]; spots[s].append((a, b, np.array([p[0], p[1], rel[s][0][2]])))
    for f in range(LONG + 1):
        for s in SIDES:
            h = path[f] + [0, 0, hips[f, 2]]; own = rel[s][f] + path[f]; turn = D[f, i[s + "Foot"]].copy(); goal = own.copy(); pull = 0
            for a, b, p in spots[s]:
                u = smooth(f, a - 4, a) * (1 - smooth(f, b, b + 4)); p = np.array([p[0], p[1], np.clip(own[2], p[2] - .005, p[2] + .05)]); goal += (p - own) * u; pull = max(pull, u)
            stand2(B, D[f], h, s, goal, turn, B.at(D[f], h, s + "Leg"))
    rel = {s: free(s) for s in SIDES}
    if "-v" in sys.argv:
        for f in range(LONG + 1): print(f, "hips", hips[f, 2].round(3), "path", path[f, :2].round(3), *[(s[0], (rel[s][f] + path[f]).round(2).tolist()) for s in SIDES])
    P = np.zeros((LONG + 1, len(B.n), 3)); P[:, i["Hips"]] = hips
    np.savez(f"{CLIPS}/Flurry.npz", names=B.names, P=P.astype("f4"), R=(D @ B.R0).astype("f4"), R0=B.R0.astype("f4"), H0=B.H0.astype("f4"), path=path.astype("f4"))
    j = {n: np.array([B.at(D[f], hips[f] + path[f], n) if n in i and not n.endswith("Foot") else rel[n[:-4]][f] + path[f] for f in range(LONG + 1)]) for n in ("LeftHand", "RightHand", "Head", "LeftFoot", "RightFoot", "Hips")}
    print("goes forward", (-path[-1, 1]).round(2), "m; farthest in one frame", {n: (float(np.linalg.norm(np.diff(x, axis=0), axis=1).max().round(2)), int(np.linalg.norm(np.diff(x, axis=0), axis=1).argmax())) for n, x in j.items()})
    for h, n in zip(HITS, ("LeftHand", "RightHand", "RightFoot", "RightHand", "LeftFoot")): print("hit", h, n, (j[n][h] - path[h] * [1, 1, 0]).round(2), "own head", (j["Head"][h] - path[h]).round(2))

    # What the sim goes by: when each blow lands, how far ahead of the hips and how high (1.80 m), how much of whoever it meets is before it.
    blows = [{"at": round(h / FPS, 4), "limb": n, "ahead": round(float(-(j[n][h] - path[h])[1]) + (SOLE if "Foot" in n else KNUCKLES), 3), "into": into, "high": round(float(j[n][h][2]), 2)} | ({"kick": 1} if "Foot" in n else {}) | ({"head": 1} if h == HITS[-1] else {}) | how
             for h, n, into, how in zip(HITS, ("LeftHand", "RightHand", "RightFoot", "RightHand", "LeftFoot"), (.85, .85, 1.1, 1.1, .5), REEL)]
    rows = ",\n      ".join(json.dumps(b) for b in blows)
    open(f"{ROOT}/data/defs/Rules/FlurryRules.json", "w").write(f"""[
  {{
    "defName": "FlurryRules",
    "label": "flurry of blows",
    "source": "ours: measured on the clip by tools/melee/flurry.py, which writes this file. docs/design/martial-arts.md \\"Flurry\\".",
    "clip": "Motion_Flurry",
    "seconds": 1.1,
    "nearest": 0.04, "back": 1.2, "gains": 0.055, "late": 0.4,
    "blows": [
      {rows}
    ]
  }}
]
""")
    way = np.maximum.accumulate(-path[:, 1]); file = f"{ROOT}/data/defs/MotionClips/MotionClips.json"; text = open(file).read(); text = text[:text.index(',\n  {"defName": "Motion_Flurry"')] if "Motion_Flurry" in text else text.rstrip()[:-1].rstrip()
    root = ",".join(f"[{round(float(w), 4) + 0.0:g},0,0]" for w in way)
    open(file, "w").write(text + f',\n  {{"defName": "Motion_Flurry", "kind": "Attack", "anim": "Mocap/A_Flurry", "from": 0.0, "seconds": {round(LONG / FPS, 4)}, "hitSeconds": {round(HITS[0] / FPS, 4)}, "source": "tools/melee/flurry.py: CMU motion library 14_02 (boxing), 135_04 (front kick), 135_09 (stepping punch), 135_07 (roundhouse kick) in one",\n     "root": [{root}]}}\n]\n')


if __name__ == "__main__": main()
