"""Goblins: small, wiry, grown-up people of a race of their own (docs/design/goblins.md). Shapes of MakeHuman's own body, point for point and bone for bone, as
every race here (tools/makehuman/mh_races.py): a goblin wears the clips, clothes, hair and expressions of everybody. No game uses them yet, so their files
lie apart from the races that are in (assets/races_waiting/goblin) and no list of the game names them.

    python3 tools/races/goblin/goblin.py <MakeHuman data folder>        writes the shapes and prints what was checked

Grown-up by rule, never by luck (GROWN below, checked each run): a low sloping skull over a long heavy face, small eyes for the face, a big nose, a wide mouth and a jaw
that juts, at least five and a half heads tall, a full-grown body with muscle. What makes a face a child's is the opposite of every one of these."""
import gzip
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.join(HERE, "..", "..", "..")
sys.path[:0] = [os.path.join(REPO, "tools", "makehuman"), os.path.join(REPO, "tools", "races")]
import eye_pieces    # noqa: E402
import head_only     # noqa: E402
import mh_builds     # noqa: E402
import mh_eyes       # noqa: E402
import mh_races      # noqa: E402
from mh_races import both, push     # noqa: E402

OUT = os.path.join(REPO, "assets", "races_waiting", "goblin")
NUMBER = 8                       # its place in RaceArt.h's list, kept free for it
HEIGHT = {"f": 0.74, "m": 0.78}        # times the drawn body, as RaceArt.h's Height (a human's is 0.94, 1.02)
BUILD = {"f": {"Thin": 0.30, "Muscular": 0.62}, "m": {"Thin": 0.35, "Muscular": 0.95}}
HEAD = {"f": 1.24, "m": 1.25}        # the head, times a human's on the same body: big enough to be a goblin's, never a child's

RULES = {
    "head": {"head-age-incr": 0.35, "head-fat-decr": 0.6, "head-round": 0.35, "head-scale-horiz-incr": 0.35, "forehead-scale-vert-decr": 0.5, "forehead-trans-backward": 0.3,
             "forehead-temple-decr": 0.3, "eyebrows-trans-forward": 0.6, "eyebrows-trans-down": 0.25, "eyebrows-angle-down": 0.45,
             "nose-scale-vert-incr": 0.45, "nose-scale-depth-incr": 0.45, "nose-volume-incr": 0.5, "nose-flaring-incr": 0.6, "nose-width2-incr": 0.4,
             "mouth-scale-horiz-incr": 1.0, "mouth-upperlip-volume-decr": 0.5, "mouth-lowerlip-volume-decr": 0.2, "mouth-laugh-lines-in": 0.5,
             "chin-prognathism-incr": 0.55, "chin-prominent-incr": 0.5, "chin-bones-incr": 0.4,
             **both("cheek-bones-incr", 0.9), **both("cheek-volume-decr", 0.7), **both("cheek-inner-decr", 0.6), **both("eye-corner1-up", 0.55),
             **both("eye-bag-in", 0.3), **both("eye-scale-incr", 0.75), **both("eye-trans-out", 0.35)},
    "body": {"neck-scale-vert-decr": 0.5, "neck-trans-forward": 0.35, "torso-vshape-incr": 0.25, "measure-waist-circ-decr": 0.35, "measure-shoulder-dist-decr": 0.9,
             **both("lowerarm-scale-vert-incr", 0.45), **both("upperarm-scale-vert-incr", 0.25), **both("upperleg-scale-vert-decr", 0.75), **both("lowerleg-scale-vert-decr", 0.75)},
    "hands": {**both("hand-scale-incr", 0.55), **both("hand-fingers-length-incr", 0.55), **both("hand-fingers-diameter-incr", 0.2)},
    "feet": {**both("foot-scale-incr", 0.45), **both("foot-scale-horiz-incr", 0.35)},
    "bones": [
        push((0, 1.5, 7.5), (5.5, 4.5, 3.0), (0, 0.8, -0.35)),          # the forehead runs back
        push((0, 7.0, 11.5), (4.5, 6.0, 3.0), (0, 0, 0.35)),            # under a crown that is round, not flat
        push((3.0, 0.2, 1.9), (2.3, 1.9, 0.9), (0.05, -0.62, -0.18)),     # a heavy brow
        push((0, -0.2, 1.7), (1.3, 1.9, 1.0), (0, -0.30, 0)),
        push((3.1, 0.6, -0.1), (1.8, 2.2, 1.2), (0, 0.15, 0)),          # eyes deep under it
        push((5.9, 3.2, -2.0), (1.8, 2.5, 1.1), (0.62, -0.60, 0.15)),     # cheekbones like knuckles
        push((4.7, 3.2, -5.0), (1.5, 2.6, 1.7), (-0.55, 0.45, 0)),        # hollow under them
        push((0, 0.2, -6.4), (4.2, 3.0, 2.2), (0, -0.95, 0)),           # the mouth stands forward
        push((3.0, 1.0, -6.3), (1.8, 2.6, 1.1), (1.25, 0.15, 0.15)),      # and runs far round
        push((6.1, 7.2, -7.0), (2.3, 3.4, 2.4), (0.45, 0, -0.1)),        # a broad hinge of the jaw
        push((0, 0.4, -9.2), (3.2, 2.8, 2.6), (0, -0.75, -0.25)),       # a chin that juts
    ],
    "ears": {**both("ear-shape-pointed", 2.0), **both("ear-wing-incr", 0.6), **both("ear-scale-incr", 0.6)},
}
SOFT = {"m": 1.0, "f": 0.55}        # how much of the pushes at the bones a woman has
WOMAN = {"head-age-incr": 0.08, "mouth-upperlip-volume-decr": 0.0, "mouth-lowerlip-volume-decr": 0.0, "mouth-lowerlip-volume-incr": 0.25, "mouth-upperlip-volume-incr": 0.2, "eyebrows-trans-forward": 0.1,
         "eyebrows-trans-down": 0.0, "chin-prognathism-incr": 0.25, "nose-scale-vert-incr": 0.4, "chin-bones-incr": 0.0, "nose-volume-incr": 0.3, "mouth-laugh-lines-in": 0.25, "mouth-scale-horiz-incr": 0.8,
         **both("eye-scale-incr", 0.95), **both("eye-height2-incr", 0.35), **both("eye-bag-in", 0.1), **both("cheek-volume-decr", 0.45), **both("cheek-inner-decr", 0.3)}

# Faces of their own: shapes, pushes, ears, and a real person under each ("who": which of the 24 ways scanned faces differ, assets/people_faces, drawn by this seed).
FACES = {
    "m": [
        # a hooked nose over a jutting chin, lean
        dict(name="Hook", who=11, head={"nose-hump-incr": 1.0, "nose-point-down": 0.9, "nose-point-width-decr": 0.5, "nose-scale-vert-incr": 0.5, "chin-triangle": 0.5,
                                        "chin-height-incr": 0.35, "head-rectangular": 0.3, **both("cheek-volume-decr", 0.4)},
             bones=[push((0, -2.6, -3.0), (1.1, 2.0, 1.5), (0, -0.70, -0.55)), push((0, -1.6, -0.9), (1.0, 2.0, 1.1), (0, -0.45, 0)), push((0, 0.4, -11.0), (1.6, 2.2, 1.5), (0, -0.5, -0.5))]),
        # a broad squashed nose, a wide frog's mouth, heavy jaw
        dict(name="Squash", who=23, head={"nose-width1-incr": 0.8, "nose-width2-incr": 1.0, "nose-width3-incr": 1.0, "nose-point-up": 0.9, "nose-flaring-incr": 0.9, "nose-scale-vert-decr": 0.7, "nose-scale-depth-decr": 0.4,
                                          "nose-point-width-incr": 1.0, "head-square": 0.5, "chin-width-incr": 0.7, "mouth-lowerlip-volume-incr": 0.5, "mouth-lowerlip-height-incr": 0.4},
             bones=[push((0, -1.6, -1.4), (1.2, 2.2, 1.6), (0, 0.55, 0)), push((6.0, 7.0, -7.4), (2.3, 3.4, 2.2), (0.5, 0, -0.2)), push((3.6, 1.2, -6.4), (1.6, 2.2, 1.0), (0.35, 0, -0.1))]),
        # old at the edges: a long bulb of a nose, sunken cheeks, thin lips
        dict(name="Bulb", who=37, head={"nose-point-width-incr": 1.1, "nose-volume-incr": 0.8, "nose-scale-vert-incr": 0.8, "nose-point-down": 0.35, "head-age-incr": 0.35, "head-oval": 0.3,
                                        "mouth-upperlip-volume-decr": 0.4, "mouth-lowerlip-volume-decr": 0.4, "mouth-angles-down": 0.5, **both("cheek-inner-decr", 0.5), **both("eye-bag-out", 0.5)},
             bones=[push((0, -2.5, -3.2), (1.5, 2.0, 1.3), (0, -0.65, -0.25)), push((4.8, 3.4, -4.8), (1.5, 2.6, 1.8), (-0.35, 0.3, 0))]),
        # sharp: a fox's wedge of a face with a broken nose
        dict(name="Wedge", who=58, head={"head-invertedtriangular": 0.6, "chin-triangle": 0.9, "chin-width-decr": 0.6, "nose-hump-incr": 0.7, "nose-point-up": 0.35, "nose-width1-decr": 0.3,
                                         "nose-point-width-decr": 0.3, "mouth-angles-up": 0.45, **both("eye-corner1-up", 0.5), **both("eye-height2-decr", 0.25)},
             bones=[push((5.9, 3.2, -1.7), (1.7, 2.4, 1.0), (0.30, -0.25, 0.15)), push((0, 0.2, 2.1), (4.0, 2.0, 0.9), (0, -0.15, 0))]),
    ],
    "f": [
        # a long fine hook, high bones
        dict(name="Hook", who=14, head={"nose-hump-incr": 0.8, "nose-point-down": 0.5, "nose-point-width-decr": 0.5, "chin-triangle": 0.5, "head-oval": 0.3, "mouth-lowerlip-volume-incr": 0.4,
                                        **both("eye-corner1-up", 0.3)},
             bones=[push((0, -2.6, -3.0), (1.1, 2.0, 1.4), (0, -0.60, -0.35)), push((0, -1.6, -0.9), (1.0, 2.0, 1.1), (0, -0.40, 0))]),
        # broad: a flat wide nose, full wide lips, a strong jaw
        dict(name="Broad", who=29, head={"nose-width2-incr": 0.9, "nose-width3-incr": 0.9, "nose-point-width-incr": 0.8, "nose-flaring-incr": 0.6, "nose-scale-vert-decr": 0.3, "nose-point-up": 0.3,
                                         "head-square": 0.35, "chin-width-incr": 0.5, "mouth-upperlip-volume-incr": 0.5, "mouth-lowerlip-volume-incr": 0.6, "mouth-lowerlip-height-incr": 0.3},
             bones=[push((0, -1.5, -1.3), (1.2, 2.2, 1.6), (0, 0.45, 0)), push((6.0, 7.0, -7.2), (2.2, 3.2, 2.0), (0.35, 0, -0.1))]),
        # lined and dry, a drooping nose
        dict(name="Crone", who=41, head={"head-age-incr": 0.45, "nose-point-width-incr": 0.6, "nose-point-down": 0.7, "nose-scale-vert-incr": 0.5, "chin-prominent-incr": 0.5, "mouth-upperlip-volume-decr": 0.5,
                                         "mouth-angles-down": 0.3, **both("cheek-inner-decr", 0.5), **both("eye-bag-out", 0.5)},
             bones=[push((0, -2.5, -3.2), (1.3, 2.0, 1.3), (0, -0.50, -0.35)), push((0, 0.4, -11.0), (1.6, 2.2, 1.5), (0, -0.45, -0.3))]),
        # a wedge with a sly mouth
        dict(name="Wedge", who=66, head={"head-invertedtriangular": 0.55, "chin-triangle": 0.8, "chin-width-decr": 0.5, "nose-point-up": 0.45, "nose-hump-incr": 0.4, "mouth-angles-up": 0.5,
                                         "mouth-lowerlip-volume-incr": 0.35, "mouth-upperlip-volume-incr": 0.2, **both("eye-corner1-up", 0.45), **both("eye-height2-decr", 0.2)},
             bones=[push((5.9, 3.2, -1.7), (1.7, 2.4, 1.0), (0.30, -0.25, 0.20))]),
    ],
}
# What a goblin's head must measure, so that it is grown up at a glance. Shares of the face from brow to chin; a child's face goes the other way in every one.
GROWN = {"skull": (0.0, 0.66),      # crown over brow: low
         "nose": (0.42, 1.0),       # brow to the nose's foot: long
         "eye": (0.0, 0.26),        # how wide the eye's opening is: small
         "mouth": (0.42, 1.0),      # how wide the mouth is: wide
         "heads": (5.4, 8.5)}       # how many heads tall


def ways(human, seed):
    """A real person's share in a face: how scanned heads differ, a few of each, both sides alike."""
    much = np.clip(np.random.default_rng(seed).normal(0, 0.75, 24), -1.3, 1.3)
    d = np.zeros_like(human.rest)
    for i, w in enumerate(much):
        with gzip.open(os.path.join(REPO, "assets", "people_faces", "%02d.target.gz" % i), "rt") as f:
            r = np.array([x.split() for x in f if not x.startswith("#")], float)
        d[r[:, 0].astype(int)] += r[:, 1:] * w
    return mh_builds.metres(d)


def moved(human, names):
    return mh_builds.metres(sum((human.target(n, w) for n, w in names.items() if w), np.zeros_like(human.rest)))


def eye_level(p):
    return (mh_eyes.ball(p, 1)[0] + mh_eyes.ball(p, -1)[0]) / 2


def shapes(human, sex):
    """{part: how far each of MakeHuman's points moves, metres}: head, body, hands, feet, ears for all, face0 and on for each of FACES.
    main() adds blink0 and on: what each face's eyes need on top of everybody's blink, as the measured orcs have them."""
    p = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))
    head = mh_races.Head(human, p)
    only = head_only.share(p, eye_level(p))[:, None]
    out = {part: moved(human, RULES[part]) for part in ("body", "hands", "feet")}
    look = {**RULES["head"], **(WOMAN if sex == "f" else {})}
    top = p[human.joint_verts["head"]].mean(0)
    grow = lambda q: top + (q - top) * HEAD[sex]        # noqa: E731
    big = ears(human, p)
    faces = []
    for face in FACES[sex]:
        q = p + moved(human, look) + moved(human, face["head"]) + 0.7 * ways(human, face["who"])
        q = mh_races.pushed(head, q, RULES["bones"], SOFT[sex])
        q = mh_races.pushed(head, q, face["bones"], 0.5 + 0.5 * SOFT[sex])
        q = mh_eyes.seated(human, q)
        faces.append((grow(q) - p) * only)
    mean = sum(faces) / len(faces)
    out["ears"] = big * HEAD[sex] * only
    out["head"] = mean
    for i, d in enumerate(faces):
        out["face%d" % i] = d - mean
    return out


EAR = {"out": (0.86, 0.38, 0.34), "long": 1.65, "broad": 1.45}        # which way an ear points, how much longer and broader than its own pointed self


def ears(human, p):
    """Big ears that stand out sideways like a bat's: MakeHuman's pointed ear, turned about where it grows from the head and drawn out. Only the ear moves."""
    ids = np.load(os.path.join(REPO, "tools", "makehuman", "skin_rules_mesh.npz"))["ears"].astype(int)
    q = p + moved(human, RULES["ears"])
    for side in (1, -1):
        e = ids[p[ids, 0] * side > 0]
        mine = np.zeros(mh_builds.SKIN, bool)
        mine[e] = True
        a, b = human.edges[:, 0], human.edges[:, 1]
        ring = np.unique(a[mine[a] & ~mine[b]])
        root = q[ring].mean(0)
        far = np.linalg.norm(q[e][:, None] - q[ring][None], axis=2).min(1)
        tip = q[e[np.argsort(far)[-4:]]].mean(0)
        x = (tip - root) / np.linalg.norm(tip - root)
        want = np.array(EAR["out"]) * [side, 1, 1]
        want /= np.linalg.norm(want)
        axis, c = np.cross(x, want), x @ want
        K = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
        turn = np.eye(3) + K + K @ K / (1 + c)
        v = q[e] - root
        along = np.maximum(v @ x, 0)[:, None] * x
        v = (v + along * (EAR["long"] - 1)) @ turn.T
        flat = (v @ want)[:, None] * want
        v = flat + (v - flat) * EAR["broad"]
        w = np.clip(far / 0.016, 0, 1)[:, None]
        w = w * w * (3 - 2 * w)
        q[e] = (q[e]) * (1 - w) + (root + v) * w
    return q - p


def whole(human, sex, face, made=None, build=True):
    """One goblin: every point of MakeHuman's figure, standing as it does, full size (HEIGHT makes it small)."""
    made = made or shapes(human, sex)
    p = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))
    p = p + sum(made[k] for k in ("head", "body", "hands", "feet", "ears")) + made["face%d" % face]
    if build:
        p = p + builds(human, sex)
    return p


def builds(human, sex):
    """Lean and hard: the ordinary body sliders every goblin starts from, as creator.json has them."""
    b = mh_builds.BASE[sex]
    plain = human.macro(**b)
    lean = human.macro(**{**b, "weight": 0.0}) - plain
    strong = human.macro(**{**b, "muscle": 1.0}) - plain
    return mh_builds.metres(lean * BUILD[sex]["Thin"] + strong * BUILD[sex]["Muscular"])


def stored(name):
    d = np.zeros((19158, 3))
    with open(os.path.join(REPO, "assets", "mh_faceshapes", name + ".target"), encoding="utf-8") as f:
        r = np.array([x.split() for x in f if x.strip() and x[0] != "#"], float)
    d[r[:, 0].astype(int)] = r[:, 1:]
    return mh_builds.metres(d)


def shut(p, over=0.0009):
    """What a face needs on top of everybody's blink so that its own bigger eye is shut (worn as far as the eye is shut): the upper lid's edge comes down on
    the lower one and no further, and both lids lie over the ball. As the orcs' (orc/express.py)."""
    from scipy.spatial import cKDTree
    n = mh_builds.SKIN
    flip = eye_pieces.mirror(p)
    d = stored("eyeBlinkLeft") + stored("eyeBlinkRight")
    o = p + d
    q = o[:n].copy()

    def far(a):
        v = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p[a][:, [0, 2]], axis=0), axis=1))]
        return v / v[-1]
    for side in (1, -1):
        c, R = mh_eyes.ball(o, side)
        u, low = (np.array(x) if side > 0 else flip[x] for x in (eye_pieces.UPPER, eye_pieces.LOWER))
        meet = np.stack([np.interp(far(u), far(low), q[low, k]) for k in range(3)], 1)
        move = meet - q[u]
        move[:, 2] -= 0.0003        # over the lower edge by a hair
        near = np.nonzero((p[:n, 0] * side > 0) & (np.linalg.norm(p[:n] - c, axis=1) < R + 0.024) & (p[:n, 1] < c[1] + 0.004))[0]
        du, k = cKDTree(p[u]).query(p[near])
        dl = cKDTree(p[low]).query(p[near])[0]
        q[near] += move[k] * np.where(du <= dl, np.exp(-(du / 0.007) ** 2), 0)[:, None]
        fall = np.clip(1 - (np.minimum(du, dl) - 0.009) / 0.009, 0, 1)
        for _ in range(3):
            r = q[near] - c
            rr = np.linalg.norm(r, axis=1)
            q[near] += r / rr[:, None] * (np.maximum(R * 1.02 + over - rr, 0) * (r[:, 1] < 0.001) * fall)[:, None]
    out = np.zeros_like(p)
    e = q - o[:n]
    out[:n] = 0.5 * (e + e[flip] * [-1, 1, 1])
    return out


def peeks(human, p):
    """Square millimetres of eyeball that show: open, shut, and shut a little too far (1.1, as the game's blink may go)."""
    b, mine, tri = stored("eyeBlinkLeft") + stored("eyeBlinkRight"), shut(p), mh_eyes.triangles(human)
    return [max(mh_eyes.shows(q, tri, *mh_eyes.ball(q, side))[2].sum() for side in (1, -1)) * (mh_eyes.STEP * 1000) ** 2 for q in (p, p + b + mine, p + 1.1 * (b + mine))]


def measured(human, p):
    skin = p[:mh_builds.SKIN]
    eyes = eye_level(p)
    unmoved = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE["m"]))

    def spot(name):
        d = np.linalg.norm(human.target(name)[:mh_builds.SKIN], axis=1)
        mid = np.abs(unmoved[:mh_builds.SKIN, 0]) < 0.006
        return skin[(d > 0.6 * d[mid].max()) & mid].mean(0)
    d = np.linalg.norm(human.target("chin-prominent-incr")[:mh_builds.SKIN], axis=1)
    chin = skin[(d > 0.6 * d.max()) & (np.abs(skin[:, 0]) < 0.02)][:, 2].min()
    brow = spot("eyebrows-trans-forward")[2]
    face = brow - chin
    rim = p[mh_eyes.RIM[1]]
    lips = skin[np.load(os.path.join(REPO, "tools", "makehuman", "skin_rules_mesh.npz"))["lips"].astype(int)]
    return {"skull": (skin[:, 2].max() - brow) / face, "nose": (brow - spot("nose-base-down")[2]) / face, "eye": np.ptp(rim[:, 0]) / face,
            "mouth": np.ptp(lips[:, 0]) / face, "heads": np.ptp(skin[:, 2]) / (skin[:, 2].max() - chin)}


def kept(human, sex, plain, p):
    """The body stays whole: [(part, its size, how much of its form is there)] against the plain body, form as how far each point stands out from those round
    it for the size of that part. 1 is the same form; well under 1 would mean smoothed over."""
    n = mh_builds.SKIN
    e = human.edges
    J = {b: plain[v].mean(0) for b, v in human.joint_verts.items()}
    q = plain[:n]
    chest = (np.abs(q[:, 0]) < 0.15) & (np.abs(q[:, 2] - J["upperarm_l"][2] + 0.14) < 0.08) & (q[:, 1] < J["spine_03"][1] - 0.03)
    groin = (np.abs(q[:, 0]) < 0.05) & (np.abs(q[:, 2] - J["thigh_l"][2] + 0.07) < 0.07)

    def form(x):
        ring = np.stack([np.bincount(e[:, 0], x[e[:, 1], k], n) for k in range(3)], 1) / human.degree
        return np.linalg.norm(x[:n] - ring, axis=1)
    length = lambda x, on: np.linalg.norm(x[e[on[e].all(1), 0]] - x[e[on[e].all(1), 1]], axis=1).mean()     # noqa: E731
    out = []
    for name, on in (("chest", chest), ("groin", groin)):
        size = length(p, on) / length(plain, on)
        out.append((name, size, form(p)[on].mean() / form(plain)[on].mean() / size))
    return out


def check(human, sex, made):
    """Grown up, eyes straight, nothing of the body moved by a head. What is wrong, in words."""
    bad, plain = [], mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))
    tri = mh_eyes.triangles(human)
    body = head_only.body(plain, eye_level(plain))
    for k, d in made.items():
        if (k in ("head", "ears") or k.startswith("face")) and np.abs(d[body]).max() > 1e-4:
            bad.append(f"{sex} {k} moves the body by {np.abs(d[body]).max() * 1000:.1f} mm")
    for where, much, least in kept(human, sex, plain, whole(human, sex, 0, made)):
        print(f"{sex} {where}: size {much:.2f}, form {least:.2f} of the plain body's")
        bad += [f"{sex} {where} is smoothed over"] if least < 0.75 else []
    for i, face in enumerate(FACES[sex]):
        p = whole(human, sex, i, made)
        m = measured(human, p)
        e = mh_eyes.measure(p, tri)
        print(sex, face["name"], " ".join(f"{k} {v:.2f}" for k, v in m.items()), "iris off %.2f mm" % (e["off"] * 1000), "open %.1f mm" % (e["open"] * 1000))
        bad += [f"{sex} {face['name']}: {k} {m[k]:.2f} is not grown up ({lo} to {hi})" for k, (lo, hi) in GROWN.items() if not lo <= m[k] <= hi]
        seen = peeks(human, p)
        print("    eyeball that shows, mm2: open %.0f, shut %.1f, a tenth past shut %.1f" % tuple(seen))
        bad += [f"{sex} {face['name']}: the eye does not shut ({max(seen[1:]):.1f} mm2 shows)"] if max(seen[1:]) > 2.0 else []
        bad += [f"{sex} {face['name']}: looks crossed"] if abs(e["off"]) > mh_eyes.OFF else []
    return bad


def main(data):
    human, bad = mh_builds.Human(data), []
    os.makedirs(OUT, exist_ok=True)
    for sex in "fm":
        made = shapes(human, sex)
        bad += check(human, sex, made)
        for i in range(len(FACES[sex])):
            made["blink%d" % i] = shut(whole(human, sex, i, made))
        for part, d in made.items():
            u = mh_builds.units(d)
            at = np.nonzero(np.abs(u).max(1) > 1e-3)[0]
            text = "".join("%d %.4g %.4g %.4g\n" % (i, *u[i]) for i in at)
            with gzip.GzipFile(os.path.join(OUT, f"{sex}_goblin_{part}.target.gz"), "wb", mtime=0) as f:
                f.write(("# Rim3D race shape, tools/races/goblin/goblin.py\n" + text).encode())
    print("\n".join(bad) or "all grown up, eyes straight, bodies untouched by the heads")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
