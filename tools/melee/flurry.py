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
# The hand that isn't striking comes up to the guard and out to its side: (side, comes over which frames, goes over which, how much, degrees out). A fist left low meets the raised leg, or a big belly.
UP = (("Left", (4, 6.5), (9, 12), 0., 26.), ("Right", (11, 14.5), (19, 22.5), .4, 40.), ("Left", (18.5, 22), (26, 29), .9, 0.), ("Left", (27, 30), (35, 40), .3, 50.), ("Right", (36.5, 39.5), (41.5, 46), 0., 12.))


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
    for f in range(LONG + 1):
        chest = D[f, i["Spine2"]] @ guard[i["Spine2"]].T
        for side in SIDES:
            for s, a, b, much, out in UP:
                u = smooth(f, *a) * (1 - smooth(f, *b))
                if s != side or u <= 0: continue
                ax = D[f, i["Spine2"]] @ [0, 1, 0]; T = about(ax, out * u * (-1 if side == "Left" else 1))
                for n in ("Shoulder", "Arm", "ForeArm", "Hand"): k = i[side + n]; D[f, k] = (np.eye(3) if n == "Shoulder" else T) @ mix(D[f, k], chest @ guard[k], u * much)
    for n in fingers:                                     # both hands fists
        side = "Left" if n.startswith("Left") else "Right"; D[:, i[n]] = D[:, i[side + "Hand"]] @ guard[i[side + "Hand"]].T @ guard[i[n]]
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
             for h, n, into, how in zip(HITS, ("LeftHand", "RightHand", "RightFoot", "RightHand", "LeftFoot"), (.8, .8, .9, .8, .45), REEL)]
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
