"""Two dressed people of any size doing an execution as the game draws it: the clips on their bodies, the weapon where ExecutionFit.h
puts it (the game's own code, api.cpp) and the hands on the weapon or on the victim. Needs tools/mocap/pair/setup.sh and export.py."""
import ctypes, json, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, "../clipping")); sys.path.insert(0, os.path.join(HERE, "../melee"))
import rule, stage
from stage import Body2, I, BONES, PAR, REPO, WORK, between, cast
from pose import MAP

stage.RIG = {k: stage.RIG[k] for k in stage.RIG.files}  # read once: forked workers may not share an open file
CLIPS = os.environ.get("EXECUTION_WORK", "/root/work/executions")
MOVES = {m["name"]: m for m in json.load(open(REPO + "/data/defs/Rules/ExecutionMoves.json"))[0]["moves"]}
# People for the film, all of them grown and shod: height, sex, weight, muscle, clothes, shoes, hair, skin.
FILM = dict(
    hunter=(1.0, 1., .5, .7, "male_casualsuit01", "shoes02", "short04", "middleage_lightskinned_male_diffuse"), drifter=(1.02, 1., .45, .55, "male_casualsuit05", "shoes04", "short01", "middleage_lightskinned_male_diffuse2"),
    smith=(1.04, 1., .75, .85, "male_casualsuit03", "shoes01", "short02", "middleage_darkskinned_male_diffuse"), scout=(.96, 0., .4, .6, "female_casualsuit02", "shoes05", "ponytail01", "middleage_lightskinned_female_diffuse"),
    widow=(.96, 0., .45, .5, "female_casualsuit01", "shoes06", "bob01", "middleage_darkskinned_female_diffuse"), grey=(.99, 1., .55, .5, "male_casualsuit02", "shoes03", "short01", "old_lightskinned_male_diffuse"),
    runner=(.97, 0., .4, .6, "female_casualsuit01", "shoes03", "braid01", "middleage_lightskinned_female_diffuse2"))


def _who(name, usual=cast.who):
    if name not in FILM: return usual(name)
    if name not in cast._c: h, g, w, m, cl, sh, hair, skin = FILM[name]; cast._c[name] = cast.P(h, g, w, m, [cl], sh, hair, skin + ".png")
    return cast._c[name]


cast.who = _who
BACK = {v: k for k, v in MAP.items()}  # the clips' joint -> the body's
Z = np.array([0., 0, 1])
KIDS = {i: [k for k in range(len(BONES)) if PAR[k] == i] for i in range(len(BONES))}


def branch(i):
    out = [i]
    for k in KIDS[i]: out += branch(k)
    return out


BRANCH = {i: branch(i) for i in range(len(BONES))}
unit = lambda v: v / max(1e-9, np.linalg.norm(v))


def lib():
    so = "/root/work/ef.so"; P = REPO + "/game/Plugins/ColonySim"; S = P + "/Source/ColonySim"; src = [S + "/Private/ExecutionFit.cpp", S + "/Private/Defs.cpp", S + "/Private/Unclip.cpp", S + "/Private/ArmPose.cpp", HERE + "/api.cpp"]
    if not os.path.exists(so) or os.path.getmtime(so) < max(map(os.path.getmtime, src + [S + "/Public/ColonySim/ExecutionFit.h"])):
        assert os.system(f"g++ -std=c++20 -O2 -shared -fPIC -I{S}/Public -isystem {P}/ThirdParty/entt -isystem {P}/ThirdParty {' '.join(src)} -o {so}") == 0
    L = ctypes.CDLL(so); assert L.ef_load((REPO + "/data").encode()) > 0; return L


_lib = None
_joints = None


def fit(motion, t, frame, joints, reach, behind):
    global _lib
    _lib = _lib or lib(); d = lambda a: np.ascontiguousarray(a, "f8").ctypes.data_as(ctypes.c_void_p); out = np.zeros(17)
    k = _lib.ef_at(motion.encode(), ctypes.c_double(t), d(np.concatenate([np.ravel(x) for x in frame])), d(joints), ctypes.c_double(reach), ctypes.c_double(behind), out.ctypes.data_as(ctypes.c_void_p))
    return (dict(on=k == 2, grip=out[:3], way=out[3:6], two=out[6], touching=out[7], hand={"l": (out[8], out[9:12]), "r": (out[12], out[13:16])}, slide=out[16]) if k else None)


def clear(grip, way, reach, behind, thick, tubes, share):
    d = lambda a: np.ascontiguousarray(a, "f8").ctypes.data_as(ctypes.c_void_p); w = np.concatenate([grip, way]).astype("f8"); f = ctypes.c_double; t = np.ascontiguousarray(tubes, "f8")
    _lib.ef_clear(w.ctypes.data_as(ctypes.c_void_p), f(reach), f(behind), f(thick), t.ctypes.data_as(ctypes.c_void_p), len(t), f(share)); return w[:3], w[3:]


TRACK_BONES = json.load(open(REPO + "/data/defs/Rules/ExecutionTracks.json"))[0]["bones"]


def turnmat(yaw): c, s = np.cos(yaw), np.sin(yaw); return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def partly(M, w):
    """A turn, w of the way."""
    a = np.arccos(np.clip((np.trace(M) - 1) / 2, -1, 1))
    if a < 1e-5 or w >= 1: return M if w >= 1 else np.eye(3)
    v = np.array([M[2, 1] - M[1, 2], M[0, 2] - M[2, 0], M[1, 0] - M[0, 1]])
    if np.linalg.norm(v) < 1e-9: return M
    v = unit(v); a *= w; K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]); return np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K


class Person:
    def __init__(s, name): s.name = name; s.b = Body2(name); s.H = s.b.b["head"]; s.h = s.b.b["h"]

    def pose(s, clip, t, at, yaw, loop=False):
        q, h = s.b.at(clip, t, loop); D, X = s.b.fk(q, h); R = turnmat(yaw); return R @ D, X @ R.T + [at[0], at[1], 0]

    def palm(s, D, X, sd):
        a, b, h = (X[I[f"{n}_{sd}"]] for n in ("index_01", "pinky_01", "hand")); f = X[I["middle_01_" + sd]] - h; n = unit(np.cross(a - b, f)) * (1 if sd == "l" else -1)
        return (a + b) / 2 * .8 + h * .2 + n * .024 * s.h, unit(a - b)

    @staticmethod
    def swing(D, X, i, M): b = BRANCH[i]; D[b] = M @ D[b]; X[b] = (X[b] - X[i]) @ M.T + X[i]

    def reach(s, D, X, a, b, c, to, pole):
        l1, l2 = np.linalg.norm(X[b] - X[a]), np.linalg.norm(X[c] - X[b]); v = to - X[a]; d = np.clip(np.linalg.norm(v), abs(l1 - l2) + .01, (l1 + l2) * .998); u = unit(v)
        n = pole - u * (pole @ u); n = unit(n) if np.linalg.norm(n) > 1e-4 else unit(np.cross(u, [0, 1, .1])); k = np.clip((l1 * l1 + d * d - l2 * l2) / (2 * l1 * d), -1, 1)
        mid = X[a] + u * l1 * k + n * l1 * np.sqrt(1 - k * k); end = X[a] + u * d; keep = D[BRANCH[c]].copy(); kx = X[BRANCH[c]] - X[c]
        s.swing(D, X, a, between(X[b] - X[a], mid - X[a])); s.swing(D, X, b, between(X[c] - X[b], end - X[b])); D[BRANCH[c]] = keep; X[BRANCH[c]] = X[c] + kx

    def hand_to(s, D, X, sd, at=None, along=None, wrist=None, w=1.):
        """The fist round a shaft at `at` that runs `along`, or the wrist to a place. Returns how far short it falls."""
        c0, a, b, c = (I[f"{n}_{sd}"] for n in ("clavicle", "upperarm", "lowerarm", "hand")); pole = unit(X[b] - (X[a] + X[c]) / 2)
        if along is not None: p, g = s.palm(D, X, sd); way = unit(g * (1 - w) + along * w) if w < 1 else along
        full = np.linalg.norm(X[b] - X[a]) + np.linalg.norm(X[c] - X[b]); start = X[c].copy(); goal0 = None
        for _ in range(4):
            if along is not None: p, g = s.palm(D, X, sd); s.swing(D, X, c, between(g, way) if g @ way > -.999 else np.eye(3))
            off = s.palm(D, X, sd)[0] - X[c] if at is not None else 0; goal = (at - off) if at is not None else wrist
            goal = start + (goal - start) * w
            if np.linalg.norm(goal - X[a]) > full * .97: M = between(X[a] - X[c0], unit(goal - X[c0])); ang = np.degrees(np.arccos(np.clip((np.trace(M) - 1) / 2, -1, 1))); s.swing(D, X, c0, partly(M, min(1, 8 / max(ang, 1e-3))))
            s.reach(D, X, a, b, c, goal, pole)
        return float(np.linalg.norm(goal - X[c]))


# What each kind is shown with: fist to the far end, how much shaft is behind the fist, how far from the right fist the left one is (along the weapon).
ARMS = {"Slash": (.68, .10, 0), "TwoSlash": (1.05, .20, -.13), "Blunt": (.60, .12, 0), "TwoBlunt": (.78, .52, -.30), "Spear": (1.12, .92, .38), "Axe": (.60, .12, 0), "TwoAxe": (.78, .52, -.30), "Fist": (0, 0, 0), "Pistol": (.19, .03, 0), "Gun": (.50, .34, .29)}
TRACKS = {t["name"]: t for t in json.load(open(REPO + "/data/defs/Rules/ExecutionTracks.json"))[0]["tracks"]}


def spot(keys, t):
    k = np.array(keys, float).reshape(-1, 4); return [np.interp(t, k[:, 0], k[:, i]) for i in (1, 2, 3)]


_solid = {}
SPEED = float(os.environ.get("SPEED", 4))  # these two are drawn into and off one another quicker than people who chat


class Pair:
    def __init__(s, move, killer="man", victim="tallman", arm=None):
        s.m = MOVES[move]; s.name = move; s.k, s.v = Person(killer), Person(victim); s.size = (s.k.h + s.v.h) / 2; s.kind = TRACKS[move]["kind"]; s.arm = arm or ARMS[s.kind]
        s.frame = (np.zeros(3), np.array([1., 0, 0]), np.array([0, -1., 0]), Z, 1., s.size); s.T = s.m["seconds"]; s.cues = {}; s.frames = []; s.tubes = None; s.off = 0.
        for b in s.m["beats"]: s.cues.setdefault(b["cue"], b["at"])

    def place(s, keys, t): a, r, turn = spot(keys, t); return (a * s.size, -r * s.size), np.radians(90 - turn)

    def weapon_tube(s, o, hands):
        """The weapon as a solid for the no-clipping rule: what is more than a hand's breadth from the fists that hold it."""
        if o["weapon"] is None: return np.zeros((0, 8))
        g, x, slid = o["weapon"]; lo, hi = -s.arm[1] + slid, s.arm[0] + slid; cuts = sorted([0.] + ([s.arm[2] * s.size] if o["two"] > .5 else [])); out = []
        for a, b in zip([lo] + [c + .16 for c in cuts], [c - .16 for c in cuts] + [hi]):
            if b - a > .04: out.append([*(g + x * a), *(g + x * b), .014, .014])
        if s.kind in ("TwoBlunt", "Blunt", "Axe", "TwoAxe"): out.append([*(g + x * (hi - .10)), *(g + x * (hi - .02)), .06, .06])
        return np.array(out).reshape(-1, 8)

    def solve(s, fps=30):
        """The whole move, with the game's no-clipping rule run over both from frame to frame (Unclip.h, as ASimPawnActor::UpdateUnclip)."""
        if s.frames: return s.frames
        S = [_solid.setdefault(p.name, None) or _solid.__setitem__(p.name, rule.person(p.b.b)) or _solid[p.name] for p in (s.k, s.v)]
        if s.k.name == s.v.name: S[1] = rule.person(s.v.b.b)
        s.solids = S; s.tubes = ((None, ~np.isin(S[0].limb, (0, 1)) | np.isin(S[0].bone, [I["upperarm_l"], I["upperarm_r"]])), None)
        [q.reset() for q in S]; last = None; cues = [(b["at"], b["cue"]) for b in s.m["beats"]]; limp = min([b["at"] for b in s.m["beats"] if b.get("kill")] + [1e9])
        for i in range(int(round(s.T * fps)) + 1):
            t = i / fps; o = s.raw(t); P = [S[0].pose(*o["K"]), S[1].pose(*o["V"])]; T = [q.tubes(p) for q, p in zip(S, P)]; other = last or T; W = s.weapon_tube(o, None); into = o["touching"] > .05; Q = []
            S[0].fixed([k for k, sd in enumerate("lr") if (sd == "r" and o["weapon"] is not None) or o["two"] > .5 and sd == "l" or o["hand"][sd][0] > .5], SPEED); S[1].fixed([], SPEED)
            for k in (0, 1):
                X = [other[1 - k]] + ([W] if k == 0 or not into else []); tr = [int(q < 0) for q in S[1 - k].limb] + [0] * sum(len(x) for x in X[1:]); q, r = S[k].step(P[k], np.concatenate(X), (1. - k) if t > limp else .5, floor=True, dt=1 / fps, trunk=tr); Q.append(q); o.setdefault("moved", []).append(float(r[2]))
            at = [I[BACK[b]] for b in TRACK_BONES]; s.off = Q[1][at, :3] - P[1][at, :3]  # the weapon and the hands go by the victim as it is drawn
            last = [q.tubes(p) for q, p in zip(S, Q)]; o["K"], o["V"] = S[0].back(Q[0]), S[1].back(Q[1])
            if o["weapon"] is not None:  # the game clears it of both bodies as they were last drawn: here, as they are now
                g, x, slid = o["weapon"]; own = last[0][s.tubes[0][1]]
                for tb, share in ((last[1], 1. - min(1., o["touching"] * 1.6)), (own, 1.)): g, x = clear(g, x, s.arm[0] + slid, s.arm[1] - slid, .016, tb, share)
                a, b, c = (o["K"][1][I[q + "_r"]] for q in ("upperarm", "lowerarm", "hand")); far = np.linalg.norm(b - a) + np.linalg.norm(c - b) + .045 * s.k.h / 1.7; v = g - a; g = a + v * min(1, far / np.linalg.norm(v))  # withinReach (ExecutionFit.h)
                o["weapon"] = (g, x, slid)
            s.hands(o)
            s.frames.append(o)
        return s.frames

    def at(s, t):
        """The solved moment nearest to t."""
        F = s.solve(); return F[min(len(F) - 1, max(0, int(round(t * 30))))]

    def raw(s, t):
        """Both bodies (D, X), the weapon (grip, way) and how far short the hands fall, all metres."""
        t = min(max(t, 0), s.T); n = "Exec" + s.name; V = s.v.pose(n + "Victim", t, *s.place(s.m["victim"], t)); K = s.k.pose(n, t, *s.place(s.m["killer"], t))
        J = np.array([V[1][I[BACK[b]]] for b in TRACK_BONES]) + s.off; reach, behind, off = s.arm; f = fit(n, t, s.frame, J, reach, behind); miss = {}
        if f["on"]:
            slid = f["slide"]; f = fit(n, t, s.frame, J, reach + slid, behind - slid); s.slid = slid
            if s.tubes:  # out of its bearer's trunk, legs and head, and out of the victim where it isn't cutting
                (kt, own), vt = s.tubes; S = s.solids; mine = S[0].tubes(S[0].pose(*K))[own]; his = S[1].tubes(S[1].pose(*V)); f["grip"], f["way"] = clear(f["grip"], f["way"], reach + slid, behind - slid, .016, mine, 1.)
                f["grip"], f["way"] = clear(f["grip"], f["way"], reach + slid, behind - slid, .016, his, 1. - min(1., f["touching"] * 1.6)); f["grip"], f["way"] = clear(f["grip"], f["way"], reach + slid, behind - slid, .016, mine, 1.)
        o = dict(K=K, V=V, weapon=(f["grip"], f["way"], getattr(s, "slid", 0.)) if f["on"] else None, two=f["two"], touching=f["touching"], hand=f["hand"], miss=miss); s.hands(o); return o

    def hands(s, o):
        """The killer's hands on the weapon, or where they hold the victim."""
        K = o["K"]; on = o["weapon"] is not None
        if on:
            g, x, _ = o["weapon"]; o["miss"]["r"] = s.k.hand_to(*K, "r", at=g, along=x)
            if o["two"] > .01: o["miss"]["l"] = s.k.hand_to(*K, "l", at=g + x * s.arm[2] * s.size, along=x, w=min(1., o["two"]))
        for sd in "lr":
            w, p = o["hand"][sd]
            if w > .01 and not (sd == "r" and on): o["miss"][sd] = s.k.hand_to(*K, sd, wrist=p, w=w)


class Haul(Pair):
    """Dragged clear before a move, step by step as the sim had it: lines of phase, clip, place, facing and clip second of both (walk-ups are not in it)."""
    def __init__(s, log, killer="man", victim="tallman"):
        s.rows = [x.split() for x in open(log)]; o = np.array(s.rows[-1][12:14], float); s.name = "Haul"; s.k, s.v = Person(killer), Person(victim); s.size = (s.k.h + s.v.h) / 2; s.kind = "Fist"; s.arm = ARMS["Fist"]; s.T = (len(s.rows) - 1) / 30
        s.m = dict(seconds=s.T, beats=[dict(at=.35, cue="grab")]); s.cues = {"grab": .35}; s.frames = []; s.tubes = None; s.off = 0.; s.o = o; s.frame = None; s.turned = [i for i in range(1, len(s.rows)) if s.rows[i][5] != s.rows[i - 1][5]]

    def one(s, r, clip=None, more=0.):
        spot = lambda c: ((float(r[c + 1]) - s.o[0], -(float(r[c + 2]) - s.o[1])), np.pi / 2 + np.arctan2(-float(r[c + 4]), float(r[c + 3])))
        c = clip or r[5]; t = float(r[10]) + more; long = 1.2; t %= long; return s.k.pose(c, t, *spot(5)), s.v.pose(c + "Victim", t, *spot(11)), c, t

    def raw(s, t):
        i = min(int(round(t * 30)), len(s.rows) - 1); r = s.rows[i]; K, V, c, q = s.one(r); before = [j for j in s.turned if j <= i]
        if before and i - before[-1] < 8:  # from one clip into the next over a quarter of a second
            j = before[-1]; w = (i - j) / 8; w = w * w * (3 - 2 * w); K0, V0, *_ = s.one(r, s.rows[j - 1][5], float(s.rows[j - 1][10]) + (i - j) / 30 - q)
            mix = lambda a, b: (lambda u: u[0] @ u[2])(np.linalg.svd(a * (1 - w) + b * w)); blend = lambda A, B: (mix(A[0], B[0]), A[1] * (1 - w) + B[1] * w); K, V = blend(K0, K), blend(V0, V)
        x, y = float(r[12]) - s.o[0], -(float(r[13]) - s.o[1]); h = np.array([float(r[14]), -float(r[15]), 0]); s.frame = (np.array([x, y, 0]), h, np.array([h[1], -h[0], 0]), Z, 1., s.size)
        J = np.array([V[1][I[BACK[b]]] for b in TRACK_BONES]) + s.off; f = fit(c, q, s.frame, J, 0., 0.); o = dict(K=K, V=V, weapon=None, two=0., touching=0., hand=f["hand"], miss={}); s.hands(o); return o


if __name__ == "__main__":
    for who in (("man", "tallman"), ("bigman", "smallwoman"), ("smallwoman", "giantobese"), ("giant", "obesewoman")):
        for m in MOVES:
            p = Pair(m, *who); worst = {}
            for t in np.arange(0, p.T, 1 / 15):
                o = p.at(t)
                for sd, d in o["miss"].items():
                    if d > worst.get(sd, (0, 0))[0]: worst[sd] = (round(d, 3), round(float(t), 2))
            print(who, m, worst, flush=True)
