"""The pool's own moves, put together from recordings (docs/design/pools.md "In and out").

    python3 tools/pools/pool_clips.py <folder of cleaned clips> <out folder> [names]

In: the cleaned recordings (project files Mocap/clean). Out: one FBX a move, and the same as .npz for tools/clipping/check.py.
Every move is laid against the pool the game builds: the origin stands DECK under the pool's edge line, the body faces -Y. So
a body of any size that is scaled about the edge keeps its hands and feet on the stone; what must meet the ladder, which is one
size for all, is put there by the game (`poolmove`, PoolMove.h). It also
writes data/defs/PoolMoves/PoolMoves.json. Run it from the repository. Needs Blender as a Python module (bpy).
"""
import json
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

FPS = 30
DECK = 1.2            # the edge stones' top over the clip's origin
GROWN = 1.17          # the recordings' skeleton is a small one: an ordinary person of the game is this much larger
EDGE = .018           # the edge stones' top over the ground, metres (tools/pools/pieces.py; so are the next ones)
RAIL = .25 / GROWN    # the ladder's rails, from its middle (PL_Ladder), in the small skeleton's metres
TREAD_IN = .17 / GROWN   # its treads and rails, from the wall
TREAD = .30 / GROWN   # from tread to tread, the first this far under the ground
ANKLE, BALL = .085, .125   # a standing foot: the ankle over its sole, the ball ahead of the ankle
WRIST = .055          # a wrist over the stone its palm lies on
SIDES = (("Left", 0), ("Right", 1))


def unit(v):
    return v / np.linalg.norm(v)


def tidy(r):
    u, _, v = np.linalg.svd(r)
    return u @ v


def swing(a, b):
    a, b = unit(a), unit(b)
    v = np.cross(a, b)
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / max(1e-6, 1 + a @ b)


def about_z(deg):
    c, s = np.cos(np.radians(deg)), np.sin(np.radians(deg))
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def ease(a, b, t):
    x = np.clip((t - a) / (b - a), 0, 1)
    return x * x * (3 - 2 * x)


def path(keys, t):
    """A smooth way through (time, value) keys: still at each one that repeats, else flowing."""
    times = np.array([k[0] for k in keys], float)
    vals = np.array([k[1] for k in keys], float)
    if t <= times[0]:
        return vals[0]
    if t >= times[-1]:
        return vals[-1]
    i = int(np.searchsorted(times, t, side="right") - 1)
    h = times[i + 1] - times[i]

    def slope(j):
        if j in (0, len(times) - 1):
            return np.zeros_like(vals[0])
        a, b = (vals[j] - vals[j - 1]) / (times[j] - times[j - 1]), (vals[j + 1] - vals[j]) / (times[j + 1] - times[j])
        return np.where(a * b > 0, 2 * a * b / np.where(a + b == 0, 1, a + b), 0)       # never past a key
    u = (t - times[i]) / h
    return ((2 * u ** 3 - 3 * u ** 2 + 1) * vals[i] + (u ** 3 - 2 * u ** 2 + u) * h * slope(i) + (3 * u ** 2 - 2 * u ** 3) * vals[i + 1] +
            (u ** 3 - u ** 2) * h * slope(i + 1))


class Skeleton:
    def __init__(self, folder):
        self.folder = folder
        self.clips = {}
        self.names = None
        self.touches, self.now = [], {}

    def touch(self, limb, weight, at):
        """What this frame's hand or foot has to meet: how firmly, and where its wrist or ankle is then."""
        self.now[limb] = (float(weight), np.array(at, float))

    def done(self, pose):
        X, row = self.joints(pose), []
        for limb in ("LeftHand", "RightHand", "LeftFoot", "RightFoot"):
            w, at = self.now[limb]
            row += [w, *(at - [0, 0, DECK])]
            if limb.endswith("Hand"):
                h, m, i, p = (X[self.at[limb + n]] for n in ("", "Middle1", "Index1", "Pinky1"))
                f = unit(m - h)
                back = np.cross(f, i - p) * (1 if limb[0] == "R" else -1)
                row += [*f, *-unit(back - f * (back @ f))]
        self.touches.append(row)

    def clip(self, name):
        if name not in self.clips:
            bpy.ops.wm.read_factory_settings(use_empty=True)
            bpy.ops.import_scene.fbx(filepath=f"{self.folder}/{name}/{name}.fbx", use_anim=True)
            arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
            first, last = (int(round(x)) for x in arm.animation_data.action.frame_range)
            w = np.array(arm.matrix_world.to_3x3().normalized())
            bones = arm.pose.bones
            if self.names is None:
                self.names = [b.name.split(":")[-1] for b in bones]
                self.at = {n: i for i, n in enumerate(self.names)}
                self.parent = [self.at[b.parent.name.split(":")[-1]] if b.parent else -1 for b in bones]
                self.R0 = np.array([np.array((arm.matrix_world.to_3x3().normalized() @ b.bone.matrix_local.to_3x3()).normalized()) for b in bones])
                self.H0 = np.array([np.array(arm.matrix_world @ b.bone.head_local) for b in bones])
            turns, hips = [], []
            for f in range(first, last + 1):
                bpy.context.scene.frame_set(f)
                turns.append(np.array([w @ np.array(b.matrix.to_3x3().normalized()) @ self.R0[i].T for i, b in enumerate(bones)]))
                hips.append(np.array(arm.matrix_world @ bones[self.at_hips(bones)].head))
            self.clips[name] = (np.array(turns), np.array(hips))
        return self.clips[name]

    def at_hips(self, bones):
        return next(i for i, b in enumerate(bones) if b.name.endswith("Hips"))

    def pose(self, name, f, yaw=0.0, shift=(0, 0, 0)):
        """Frame f (may lie between two) of a clip, turned about the origin and moved: every bone's turn, and the hips."""
        turns, hips = self.clip(name)
        f = min(max(f, 0), len(turns) - 1)
        i, j = int(f), min(int(f) + 1, len(turns) - 1)
        u = f - i
        t = turns[i] if u == 0 else np.array([tidy(a * (1 - u) + b * u) for a, b in zip(turns[i], turns[j])])
        z = about_z(yaw)
        return z @ t, z @ (hips[i] * (1 - u) + hips[j] * u) + np.array(shift, float)

    def joints(self, pose):
        turns, hips = pose
        X = np.zeros_like(self.H0)
        for i, p in enumerate(self.parent):
            X[i] = hips if self.names[i] == "Hips" else X[p] + turns[p] @ (self.H0[i] - self.H0[p]) if p >= 0 else hips
        return X

    def under(self, i, top):
        while i >= 0:
            if i == top:
                return True
            i = self.parent[i]
        return False

    def reach(self, pose, bones, goal, weight, pole=None):
        """A limb's two bones bent so that its end comes to `goal`; the knee or elbow stays on the side it is on (or by `pole`)."""
        if weight <= 0:
            return pose
        turns, hips = pose[0].copy(), pose[1]
        X = self.joints(pose)
        a, b, c = (self.at[n] for n in bones)
        goal = np.array(goal, float)
        upper, lower = np.linalg.norm(X[b] - X[a]), np.linalg.norm(X[c] - X[b])
        way = goal - X[a]
        far = np.clip(np.linalg.norm(way), abs(upper - lower) + .01, (upper + lower) * .998)
        way = unit(way)
        bend = X[b] - X[a] - way * ((X[b] - X[a]) @ way)
        if pole is not None:
            side = np.array(pole, float) - way * (np.array(pole, float) @ way)
            bend = side
        cos = np.clip((upper ** 2 + far ** 2 - lower ** 2) / (2 * upper * far), -1, 1)
        joint = X[a] + way * upper * cos + unit(bend) * upper * np.sqrt(1 - cos * cos)
        end = X[a] + way * far
        first = swing(X[b] - X[a], joint - X[a])
        second = swing(first @ (X[c] - X[b]), end - joint) @ first
        for i in range(len(turns)):
            if self.under(i, c):
                continue                                        # hand and foot keep the way they point
            if self.under(i, b):
                turns[i] = second @ turns[i]
            elif self.under(i, a):
                turns[i] = first @ turns[i]
        return mix(pose, (turns, hips), weight)

    def leg(self, pose, side, goal, weight, pole=None):
        return self.reach(pose, (side + "UpLeg", side + "Leg", side + "Foot"), goal, weight, pole)

    def arm(self, pose, side, goal, weight, pole=None):
        return self.reach(pose, (side + "Arm", side + "ForeArm", side + "Hand"), goal, weight, pole)

    def turn(self, pose, bone, r):
        turns = pose[0].copy()
        for i in range(len(turns)):
            if self.under(i, self.at[bone]):
                turns[i] = r @ turns[i]
        return turns, pose[1]


def mix(a, b, w):
    """From pose a to pose b."""
    if w <= 0:
        return a
    if w >= 1:
        return b
    out = []
    for p, q in zip(a[0], b[0]):
        m, n = Matrix(p.tolist()).to_quaternion(), Matrix(q.tolist()).to_quaternion()
        out.append(np.array(m.slerp(n, w).to_matrix()))
    return np.array(out), a[1] * (1 - w) + b[1] * w


def soften(s, frames):
    """Takes the snap out of a bend that changes sides: each bone's turn averaged over its near frames, arms the most."""
    out = np.array([f[0] for f in frames])
    near = np.arange(-1, 2)                                    # small steps, many times over: a half turn has no middle
    for go in range(16):
        T = out.copy()
        for i in range(T.shape[1]):
            if go < 2 or s.under(i, s.at["LeftArm"]) or s.under(i, s.at["RightArm"]):
                for f in range(1, len(T) - 1):
                    out[f, i] = tidy(np.tensordot([.25, .5, .25], T[f + near, i], 1))
    return [(o, f[1]) for o, f in zip(out, frames)]


def flat_foot(s, pose, side, w, down=0.0, ahead=None):
    """The foot level on what it stands on, its toes the way they point (`down`: toes that hang, degrees)."""
    if w <= 0:
        return pose
    X = s.joints(pose)
    foot, toe = s.at[side + "Foot"], s.at[side + "ToeBase"]
    now = X[toe] - X[foot]
    rest = s.H0[toe] - s.H0[foot]
    way = now if ahead is None else ahead
    level = unit(np.array([way[0], way[1], 0])) * np.hypot(rest[0], rest[1]) + np.array([0, 0, rest[2]])
    level = np.array([level[0], level[1], level[2] - np.tan(np.radians(down)) * np.hypot(rest[0], rest[1])])
    r = tidy(np.eye(3) * (1 - w) + swing(now, level) * w)
    return s.turn(pose, side + "Foot", r)


def flat_hand(s, pose, side, w, out):
    """The palm down on the stone, the fingers to the front of the body and `out` to its side."""
    if w <= 0:
        return pose
    sign = 1 if side == "Left" else -1
    turns, hips = turn_hand(s, pose, side, (sign * out, -1, -.10), (0, 0, -1), w)
    for i, n in enumerate(s.names):                            # and lies flat: the fingers straight on from the palm
        if n.startswith(side + "Hand") and n != side + "Hand" and "Thumb" not in n:
            turns[i] = tidy(turns[i] * (1 - w) + turns[s.at[side + "Hand"]] * w)
    return turns, hips


# ---- The moves. `o` is out from the edge onto the stones, minus into the pool. ------------------------------------------------

def sit_in(s):
    """Stands at the edge facing the pool, sits down on it, dangles the feet, slides in: feet first, hands on the stone."""
    down, kick, slide = 1.9, 3 * 46 / FPS, 1.15
    total = down + kick + slide
    seat = np.array([0, .085, DECK + .11])                    # the hips' joint over the stone
    frames = []
    for f in range(int(total * FPS) + 1):
        t = f / FPS
        stand = s.pose("SitDown", min(t / 1.0, 1) * 22, 0, (0, .46, DECK))
        sit = s.pose("EdgeSitKick", (t - 1.2) * FPS % 45, 0, (seat[0], seat[1], seat[2] - .705))
        pose = mix(stand, sit, ease(.35, 1.45, t))
        hips = path([(0, (0, .44, DECK + .74)), (.5, (0, .43, DECK + .66)), (1.0, (0, .30, DECK + .36)), (1.55, seat + [0, .0, .01]), (1.8, seat)], t)
        gone = t - down - kick
        if gone > 0:
            water = s.pose("SwimTread", gone * FPS * .8, 180 * 0, (0, 0, 0))
            pose = mix(pose, water, ease(.35, 1.1, gone))
            hips = path([(0, seat), (.35, (0, -.03, DECK + .06)), (.75, (0, -.24, DECK - .32)), (1.1, (0, -.33, DECK - .60)), (1.15, (0, -.33, DECK - .60))], gone)
        pose = (pose[0], np.array(hips, float))
        for side, k in SIDES:
            x = .11 if side == "Left" else -.11
            late = .32 * k
            free = s.joints(pose)[s.at[side + "Foot"]]
            stood = np.array([x, .40, DECK + ANKLE])
            # Over the edge and down in front of the wall, one foot after the other.
            way = path([(0, stood), (.30 + late, stood), (.62 + late, (x * 1.15, .06, DECK + .20)), (.88 + late, (x * 1.1, -.26, DECK + .10)),
                        (1.18 + late, (x, -.24, DECK - .28))], t)
            hold = 1 - ease(1.18 + late, 1.5 + late, t)
            pose = s.leg(pose, side, free * (1 - hold) + way * hold, 1.0, (x * 1.2, -.7, .7) if hold > .02 else None)
            pose = flat_foot(s, pose, side, 1 - ease(.30 + late, .5 + late, t))
            # Hands on the stone beside the hips while the body goes down, and again while it slides in.
            sign = 1 if side == "Left" else -1
            w = ease(.85, 1.4, t) * (1 - ease(1.75, 2.2, t))
            goal = (sign * .22, .15, DECK + WRIST + .04)
            if t > 2.3:
                off = ease(.22, .65, gone)
                goal = (goal[0], goal[1] - .30 * off, goal[2] + .16 * off)
                w = ease(down + kick - .55, down + kick - .05, t) * (1 - ease(.40, .75, gone))
                goal = (sign * .22, .12, DECK + WRIST + .04)
            pose = s.arm(pose, side, goal, w, (sign * .6, 1, .1))
            pose = flat_hand(s, pose, side, w, .3)
            s.touch(side + "Hand", w, goal)
            s.touch(side + "Foot", (1 - ease(.30 + late, .5 + late, t)), way)
        pose = off_floor(s, pose)
        s.done(pose)
        frames.append(pose)
    return frames


def climb_out(s):
    """Hands on the stone, up out of the water, a knee and then the other on the edge, and up onto the feet."""
    yaw, out = -90 + 35.6, .16
    wait = .45
    knelt = 84
    lift = DECK - .545                                         # the recorded ledge's top
    turned = s.joints(s.pose("PoolClimbOut", 40, yaw))
    mid = -(turned[s.at["LeftHand"]][0] + turned[s.at["RightHand"]][0]) / 2
    edge = (mid, -out + .015, lift)
    a = s.pose("PoolClimbOut", knelt, yaw, edge)
    b = s.pose("StandFromKneel", 30)
    xa, xb = s.joints(a), s.joints(b)
    knee = lambda x: (x[s.at["LeftLeg"]] + x[s.at["RightLeg"]]) / 2
    move = knee(xa) - knee(xb)
    move[2] = DECK - .0
    frames = []
    up = DECK + .80 - (s.pose("StandFromKneel", 68, 0, move)[1][2])
    secs = wait + knelt / FPS
    total = secs + 38 / FPS + .25
    before = s.joints(s.pose("PoolClimbOut", knelt, yaw, edge))
    inward = .36                                               # it stands up onto the stone, not on its rim
    for f in range(int(total * FPS) + 1):
        t = f / FPS
        g = max(0, t - wait) * FPS
        pose = s.pose("PoolClimbOut", min(g, knelt + 6), yaw, edge)
        rise = ease(secs - .30, secs + .22, t)
        pose = mix(pose, s.pose("StandFromKneel", 30 + max(0, t - secs) * FPS, 0, move), rise)
        # It begins in the water to the shoulders and pushes itself up.
        sink = path([(0, .47), (wait, .47), (wait + .45, .30), (wait + 1.05, 0)], t)
        back = path([(0, .06), (wait, .06), (wait + .5, .13), (wait + .85, .12), (wait + 1.25, .05), (wait + 1.75, 0)], t)
        pose = (pose[0], pose[1] + np.array([0, back - inward * ease(secs - .05, secs + .95, t), -sink + .045 * ease(wait + .9, wait + 1.3, t) + (up - .045) * ease(secs + .1, secs + .95, t)]))
        for side, k in SIDES:
            sign = 1 if side == "Left" else -1
            plain = s.pose("PoolClimbOut", min(max(g, 14), knelt), yaw, edge)
            at = s.joints(plain)[s.at[side + "Hand"]]
            over = ease(wait + .55, wait + 1.0, t)                 # they hang from the edge, then lie on the stone
            goal = (at[0], -.005 * (1 - over) + min(at[1], -.06) * over, DECK + WRIST + .012)
            w = 1 - ease(secs - .45, secs, t)
            goal = (goal[0], goal[1], goal[2] + .16 * ease(secs - .5, secs, t))
            pose = s.arm(pose, side, goal, w)
            pose = flat_hand(s, pose, side, w, -.1)
            s.touch(side + "Hand", w, goal)
            # Legs that hang in the water keep off the wall.
            foot = s.joints(pose)[s.at[side + "ToeBase"]]
            if foot[2] < DECK - .02 and foot[1] < .07:
                ankle = s.joints(pose)[s.at[side + "Foot"]]
                pose = s.leg(pose, side, ankle + [0, .07 - foot[1], 0], 1.0)
            # One foot and then the other is set on the stone.
            go = secs - .02 + (.42 if side == "Right" else 0)
            knelt_at = before[s.at[side + "Foot"]]
            stood = np.array([sign * .12, -inward + .01, DECK + ANKLE])
            way = path([(go, knelt_at), (go + .24, ((knelt_at[0] + stood[0]) / 2 + sign * .05, .0, DECK + .20)), (go + .48, stood)], t)
            hold = ease(go, go + .12, t)
            pose = s.leg(pose, side, way, hold, (sign * .3, -1, .2))
            pose = flat_foot(s, pose, side, ease(go + .1, go + .4, t))
            s.touch(side + "Foot", hold, way)
            for _ in range(2):                                 # a shin on the edge lies on it, not in it
                X = s.joints(pose)
                shin, ankle = X[s.at[side + "Leg"]], X[s.at[side + "Foot"]]
                if shin[1] < .035 < ankle[1]:
                    along = (.035 - shin[1]) / (ankle[1] - shin[1])
                    under = DECK + .072 - (shin[2] + (ankle[2] - shin[2]) * along)
                    pose = s.leg(pose, side, ankle + [0, 0, max(0, under) / max(along, .15)], 1.0)
        pose = off_floor(s, pose)
        s.done(pose)
        frames.append(pose)
    return frames


def on_tread(k, x):
    """The ankle over tread k (0 the stone itself), the ball of the foot on it."""
    if k == 0:
        return np.array([x, -.13, DECK + ANKLE])
    return np.array([x, TREAD_IN + BALL - .02, DECK - TREAD * k + (.012 - EDGE) / GROWN + ANKLE])


def rail(u, sign):
    """A point u up along a rail from the stone's height, over the bend and down behind; and the way the rail runs there."""
    m = u * GROWN + EDGE
    if m <= .60:
        return np.array([sign * RAIL, TREAD_IN, DECK + u]), np.array([0, 0, 1.0])
    a = min((m - .60) / .42, 1) * np.pi
    way = unit(np.array([0, -np.sin(a), np.cos(a)]))
    return np.array([sign * RAIL * GROWN, .17 * np.cos(a), .60 + .19 * np.sin(a) - EDGE]) / GROWN + [0, 0, DECK], way


def grip(u, sign):
    """A hand round the rail: the wrist behind and outside it, the fingers' way across it, the palm to the middle."""
    at, way = rail(u, sign)
    fingers = np.array([0, -way[2], way[1]])
    return at - fingers * .075 + np.array([sign * .038, 0, 0]), fingers, np.array([-sign, 0, 0.0])


def turn_hand(s, pose, side, fingers, palm, w):
    if w <= 0:
        return pose
    X = s.joints(pose)
    h, m, i, p = (X[s.at[side + n]] for n in ("Hand", "HandMiddle1", "HandIndex1", "HandPinky1"))
    now = unit(m - h)
    out = np.cross(now, i - p) * (1 if side == "Right" else -1)
    a = np.stack([now, unit(out - now * (out @ now)), np.cross(now, unit(out - now * (out @ now)))], 1)
    f = unit(np.array(fingers, float))
    o = -np.array(palm, float)
    o = unit(o - f * (o @ f))
    b = np.stack([f, o, np.cross(f, o)], 1)
    return mix(pose, s.turn(pose, side + "Hand", b @ a.T), w)


def off_floor(s, pose):
    """At the shallow end the tiles are a metre under the stones: the feet are drawn up over them."""
    for side, _ in SIDES:
        at = s.joints(pose)[s.at[side + "Foot"]]
        least = DECK - .75
        soft = at[2] - least
        if soft < .1:
            pose = s.leg(pose, side, (at[0], at[1], least + .1 * np.exp(min(0, soft / .1 - 1))), 1.0)
    return pose


SIZES = (1.0, 1.1, 1.21, 1.3)              # bodies the ladder is for, to the clip's: the rails are one size for all of them


def up_the_rail(shoulders, arm, sign, holds, usual):
    """How far up the rail a hand is in each frame, chosen so that shoulder and hand never come too near for an elbow nor too far
    for an arm, and the forearm comes the way the fingers go round it, on all SIZES; it slides along evenly, near `usual`."""
    U = np.arange(.10, .831, .01)
    at, fingers, _ = (np.array(x) for x in zip(*(grip(u, sign) for u in U)))
    at = (at - [0, 0, DECK]) * GROWN
    cost = np.zeros((len(shoulders), len(U)))
    for k in SIZES:
        a, c = arm[0] * k, arm[1] * k
        way = at[None] - (shoulders[:, None] - [0, 0, DECK]) * k
        far = np.linalg.norm(way, axis=2)
        cost += (np.maximum(.24 * k - far, 0) / .02) ** 2 + (np.maximum(far - .97 * (a + c), 0) / .03) ** 2
        reach = np.clip(far, abs(a - c) + .01, (a + c) * .999)
        way /= far[..., None]
        pole = np.array([sign * .6, 0, -.25]) - fingers[None]
        pole = pole - way * (pole * way).sum(2, keepdims=True)
        pole /= np.linalg.norm(pole, axis=2, keepdims=True)
        cos = np.clip((a * a + reach ** 2 - c * c) / (2 * a * reach), -1, 1)
        fore = way * (reach - a * cos)[..., None] - pole * (a * np.sqrt(1 - cos ** 2))[..., None]
        turn = np.degrees(np.arccos(np.clip((fore * fingers[None]).sum(2) / np.linalg.norm(fore, axis=2), -1, 1)))
        cost += (np.maximum(turn - 50, 0) / 8) ** 2
    cost = cost * np.array(holds)[:, None] + ((U[None] - np.array(usual)[:, None]) / .10) ** 2
    step = ((U[:, None] - U[None]) / .02) ** 2 + 1e6 * (np.abs(U[:, None] - U[None]) > .035)
    best, back = cost[0], []
    for row in cost[1:]:
        total = best[None] + step
        back.append(total.argmin(1))
        best = total.min(1) + row
    path_ = [int(best.argmin())]
    for b in back[::-1]:
        path_.append(int(b[path_[-1]]))
    u = np.pad(U[path_[::-1]], 6, mode="edge")
    for _ in range(2):
        u = np.convolve(np.pad(u, 3, mode="edge"), np.ones(7) / 7, "valid")
    return u[6:-6]


def ladder(s, name, wait, tail, feet, hands, hips):
    """feet: keys of (second, tread) a side; hands: (second, metres up the rail) roughly, the body decides (up_the_rail);
    hips: (second, y, over the stone)."""
    n = len(s.clip(name)[0]) - 1
    total = wait + n / FPS + tail
    frames, bodies = [], []
    for f in range(int(total * FPS) + 1):
        t = f / FPS
        pose = s.pose(name, (t - wait) * FPS)
        X = s.joints(pose)
        y, z = path([(k[0], (k[1], k[2])) for k in hips], t)
        bodies.append((pose[0], np.array([X[0][0] * .5, y, DECK + z])))
    X = np.array([s.joints(pose) for pose in bodies])
    times = np.arange(len(bodies)) / FPS
    slid = {}
    for side, k in SIDES:
        S, E, W = (X[:, s.at[side + n]] for n in ("Arm", "ForeArm", "Hand"))
        slid[side] = up_the_rail(S, (np.linalg.norm(E - S, axis=1).mean(), np.linalg.norm(W - E, axis=1).mean()), 1 if side == "Left" else -1,
                                 [hands[k][1](t) for t in times], [path([(q[0], (q[1],)) for q in hands[k][0]], t)[0] for t in times])
    for f, pose in enumerate(bodies):
        t = f / FPS
        for side, k in SIDES:
            sign = 1 if side == "Left" else -1
            x = sign * .095
            keys = feet[k]
            way = path([(key[0], on_tread(key[1], x) if not isinstance(key[1], tuple) else np.array([x, key[1][0] / GROWN, DECK + key[1][1] / GROWN])) for key in keys], t)
            pose = s.leg(pose, side, way, 1.0, (sign * .04, -1, .15))
            pose = flat_foot(s, pose, side, 1.0, ahead=(sign * .08, -1))   # toes between the rails
            s.touch(side + "Foot", 1.0, way)
            w = hands[k][1](t)
            at, fingers, palm = grip(slid[side][f], sign)
            at = at + np.array([0, .22, -.08]) * ease(total - .65, total - .1, t) * (name == "PoolLadderDown")   # off the rail, clear of the wall
            pose = s.arm(pose, side, at, w, np.array([sign * .6, 0, -.25]) - fingers)
            pose = turn_hand(s, pose, side, fingers, palm, w)
            s.touch(side + "Hand", w, at)
        s.done(pose)
        frames.append(pose)
    return frames


def ladder_up(s):
    w = .5
    return ladder(s, "PoolLadderUp", w, .35,
                  ([(0, 3), (.25, 3), (.42, (.42, -.60)), (.62, 2), (w + .27, 2), (w + .45, (.44, -.28)), (w + .62, 1), (w + 1.26, 1), (w + 1.42, (.36, .10)), (w + 1.58, (.10, .26)), (w + 1.88, 0)],
                   [(0, 3), (.05, 3), (.22, (.42, -.60)), (.42, 2), (w + .76, 2), (w + .88, (.42, -.16)), (w + .99, (.36, .12)), (w + 1.11, (.10, .26)), (w + 1.30, 0)]),
                  (([(0, .10), (w + .10, .10), (w + .55, .44), (w + .80, .56), (w + 1.15, .67), (w + 1.5, .74), (w + 2.3, .75)], lambda t: 1 - ease(w + 1.7, w + 2.05, t)),
                   ([(0, .22), (w + .10, .22), (w + .55, .50), (w + .80, .59), (w + 1.15, .68), (w + 1.5, .74), (w + 2.3, .75)], lambda t: 1 - ease(w + 1.7, w + 2.05, t))),
                  [(0, .46, -.29), (.25, .46, -.27), (w + .25, .45, .20), (w + .75, .41, .26), (w + 1.1, .27, .50), (w + 1.5, .03, .74), (w + 1.9, -.10, .80), (w + 2.3, -.12, .795)])


def ladder_down(s):
    return ladder(s, "PoolLadderDown", .25, .75,
                  ([(0, 0), (.95, 0), (1.08, (.10, .26)), (1.20, (.36, .10)), (1.32, (.42, -.14)), (1.50, 2), (2.50, 2), (2.95, (.44, -1.02))],
                   [(0, 0), (.35, 0), (.49, (.10, .26)), (.62, (.36, .10)), (.74, (.42, -.05)), (.90, 1), (1.62, 1), (1.78, (.44, -.38)), (1.98, (.42, -.70)), (2.12, 3), (2.40, 3), (2.95, (.52, -1.10))]),
                  (([(0, .74), (.35, .74), (.8, .69), (1.1, .61), (1.4, .53), (1.6, .45), (2.2, .12), (2.7, .04)], lambda t: ease(.25, .65, t) * (1 - ease(2.55, 2.95, t))),
                   ([(0, .74), (.35, .74), (.8, .71), (1.1, .63), (1.4, .55), (1.65, .46), (2.3, .16), (2.7, .06)], lambda t: ease(.25, .65, t) * (1 - ease(2.55, 2.95, t)))),
                  [(0, -.12, .795), (.3, -.11, .79), (.7, .06, .69), (1.1, .31, .41), (1.5, .43, .20), (2.0, .45, .01), (2.5, .46, -.30), (2.95, .47, -.46)])


STROKES = {"PoolSitIn": "sitting on the edge", "PoolPullOut": "climbing out", "PoolLadderOut": "up the ladder", "PoolLadderIn": "down the ladder"}   # Pools.cpp
MOVES = {"PoolSitIn": sit_in, "PoolPullOut": climb_out, "PoolLadderOut": ladder_up, "PoolLadderIn": ladder_down}


def rules(done, file):
    """What the game needs to know of each move: how long, where the hips are at its ends, and every tenth of a second where
    hands and feet belong (firmness, wrist, the fingers' way, the palm's way; firmness, ankle), out from the pool's edge."""
    rows = []
    metres = np.ones(28)
    for at in (1, 11, 21, 25):
        metres[at:at + 3] = GROWN
    for name, (P, touches) in done.items():
        into = name in ("PoolSitIn", "PoolLadderIn")
        hips = P[:, 0]
        out = 1 if name == "PoolSitIn" else -1                 # the clip's way to the stones
        sway = hips[:, 1] * out
        far = np.abs(sway - sway[0]) / abs(sway[-1] - sway[0])
        row = {"defName": name, "stroke": STROKES[name], "seconds": round((len(P) - 1) / FPS, 3), "into": into, "ladder": "Ladder" in name,
               "startOutM": round(float(sway[0]) * GROWN, 3), "endOutM": round(float(sway[-1]) * GROWN, 3), "hipsM": round(float(hips[0, 2]), 4),
               "from": round(float(np.argmax(far > .04)) / FPS, 2), "to": round(float(np.argmax(far > .96)) / FPS, 2), "every": .1,
               "contacts": [round(float(v), 3) + 0.0 for t in touches[::3] for v in t * metres]}
        rows.append("  " + json.dumps(row))
    with open(file, "w", newline="\n") as f:
        f.write("[\n" + ",\n".join(rows) + "\n]\n")


def write(s, name, frames, out):
    """Onto the game's skeleton, beside its mesh, as every clip needs."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=f"{s.folder}/EdgeSitKick/EdgeSitKick.fbx")
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    bpy.context.scene.render.fps = FPS
    arm.animation_data_clear()
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    arm.animation_data_create()
    arm.animation_data.action = bpy.data.actions.new(name)
    w = np.array(arm.matrix_world.to_3x3().normalized())
    back = arm.matrix_world.inverted()
    last = {}
    for f, (turns, hips) in enumerate(frames):
        for i, p in enumerate(arm.pose.bones):
            rest = np.array(p.bone.matrix_local.to_3x3().normalized())
            world = turns[i] @ s.R0[i]
            above = turns[s.parent[i]] @ s.R0[i] if s.parent[i] >= 0 else w @ rest
            basis = Matrix((above.T @ world).tolist()).to_quaternion()
            if i in last and basis.dot(last[i]) < 0:
                basis.negate()
            last[i] = basis
            p.rotation_mode = "QUATERNION"
            p.rotation_quaternion = basis
            p.keyframe_insert("rotation_quaternion", frame=f)
            if s.names[i] == "Hips":
                p.location = p.bone.matrix_local.inverted() @ (back @ Vector(hips))
                p.keyframe_insert("location", frame=f)
    bpy.context.scene.frame_start, bpy.context.scene.frame_end = 0, len(frames) - 1
    os.makedirs(f"{out}/{name}", exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(filepath=f"{out}/{name}/{name}.fbx", use_selection=True, add_leaf_bones=False, bake_anim=True,
                             bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False, bake_anim_simplify_factor=0.0, path_mode="STRIP")


def main():
    folder, out = sys.argv[1:3]
    s = Skeleton(folder)
    os.makedirs(out, exist_ok=True)
    s.clip("EdgeSitKick")
    done = {}
    for name in sys.argv[3:] or MOVES:
        s.touches = []
        frames = soften(s, MOVES[name](s))
        P = np.array([s.joints(p) for p in frames])
        R = np.array([p[0] @ s.R0 for p in frames])
        np.savez(f"{out}/{name}.npz", names=s.names, P=P.astype("f4"), R=R.astype("f4"), R0=s.R0, H0=s.H0, touches=np.array(s.touches))
        done[name] = P, np.array(s.touches)
        jump = np.linalg.norm(np.diff(P, 2, axis=0), axis=2)
        worst = np.unravel_index(jump.argmax(), jump.shape)
        print(name, "seconds", round((len(frames) - 1) / FPS, 3), "largest jerk", round(float(jump.max()), 3), "at", worst[0], s.names[worst[1]], flush=True)
        if not os.environ.get("POOL_NO_FBX"):
            write(s, name, frames, out)
    if len(done) == len(MOVES):
        os.makedirs("data/defs/PoolMoves", exist_ok=True)
        rules(done, "data/defs/PoolMoves/PoolMoves.json")


main()
