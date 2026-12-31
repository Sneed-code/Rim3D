"""Whoever dies goes limp (sneed 2026-12-25: "weighted ragdoll physics and relaxed arms, joints, so it's not rigid"): from the moment of death the body is a
chain of weighted parts that falls and settles by itself, on the ground. In the game Unreal's own physics does this from the clip's `kill`; here MuJoCo
(pip install mujoco) stands in for it in the films, with a real body's weights and joints that give way like a sleeper's.

    fall(body, frames_before, seconds, off=False, push=None) -> ([(D, X)] at FPS, the head's way or None), D and X as pose.fk has them

frames_before: the last two (D, X), a frame apart, so that it goes on moving the way it moved. off: the head is off (its bones follow the neck and are not to be drawn)."""
import os, sys
import numpy as np
import mujoco
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from blow import *
from apart import Rods
from man import unit
from pose import fk

# part: (its bones' first, where it ends, whom it hangs on, share of the weight, joint)
PARTS = dict(pelvis=("pelvis", "spine_01", None, .14), waist=("spine_01", "spine_03", "pelvis", .13), chest=("spine_03", "neck_01", "waist", .19), neck=("neck_01", "head", "chest", .02), head=("head", None, "neck", .06))
for d in "lr":
    PARTS |= {f"clav_{d}": (f"clavicle_{d}", f"upperarm_{d}", "chest", .01), f"upperarm_{d}": (f"upperarm_{d}", f"lowerarm_{d}", f"clav_{d}", .028), f"lowerarm_{d}": (f"lowerarm_{d}", f"hand_{d}", f"upperarm_{d}", .018), f"hand_{d}": (f"hand_{d}", f"middle_01_{d}", f"lowerarm_{d}", .007),
              f"thigh_{d}": (f"thigh_{d}", f"calf_{d}", "pelvis", .105), f"calf_{d}": (f"calf_{d}", f"foot_{d}", f"thigh_{d}", .046), f"foot_{d}": (f"foot_{d}", f"ball_{d}", f"calf_{d}", .015)}
# How far each joint gives, degrees about (bend, aside, about itself); how it resists: the flesh of a sleeper, no muscle.
GIVES = dict(waist=((-18, 40), (-22, 22), (-18, 18), 9.), chest=((-15, 32), (-18, 18), (-18, 18), 8.), neck=((-32, 38), (-28, 28), (-35, 35), 1.2), head=((-22, 26), (-18, 18), (-25, 25), .9), clav=((-8, 8), (-10, 14), (-8, 8), 2.5),
             lowerarm=((0, 142), (-3, 3), (-75, 75), .5), hand=((-70, 65), (-22, 22), (-4, 4), .12), thigh=((-118, 14), (-24, 48), (-38, 38), 1.6), calf=((0, 138), (-3, 3), (-12, 12), 1.7), foot=((-38, 78), (-18, 18), (-8, 8), .5))
WEIGHT = 76.


def _axes(n, H):
    """The three axes of a joint at rest: about the first it bends (forward for hips and elbows, back for knees)."""
    a, c = PARTS[n][:2]; way = unit(H[I[c]] - H[I[a]]) if c else np.array([0, 0, 1.]); f = np.array([0, -1., 0]); f = f - way * (f @ way); k = n.split("_")[0]
    if k == "foot": way, f = np.array([0, -1., 0]), np.array([0, 0, 1.])
    if k in ("lowerarm", "hand"): x = unit(np.cross(way, f))
    elif k in ("thigh", "calf", "foot"): x = np.array([1., 0, 0])
    else: x = np.array([1., 0, 0])        # spine and neck: over +x they bend forward (they face -y)
    x = unit(x - way * (x @ way)); return x, unit(np.cross(way, x)), way


def model(b, off=False, loose=False):
    H, r = b["head"], Rods(b, 1.).r; size = b["h"]; kids = {n: [m for m, p in PARTS.items() if p[2] == n] for n in PARTS}; out = []; col = {"pelvis": 1, "waist": 1, "chest": 1}
    thick = lambda n: {"pelvis": r["belly"] * .95, "waist": r["belly"] * .92, "chest": r["chest"] * .95, "neck": .052 * size, "head": .088 * size}.get(n) or (r[n] if n in r else .03)
    def go(n, at):
        a, c, p, w = PARTS[n]; h = H[I[a]]; k, d = n.split("_")[0], n[-1]; t = thick(n)
        out.append('<body name="%s" pos="%f %f %f">' % (n, *(h - at)))
        if p is None: out.append('<freejoint/>')
        elif k == "upperarm": out.append('<joint name="%s" type="ball" damping="1.1" range="0 %f" limited="true" stiffness=".4" springdamper="0 0" armature=".012"/>' % (n, np.radians(112)))
        else:
            sg = 1 if d == "l" else -1; lim = GIVES[k]
            for q, (ax, (lo, hi)) in enumerate(zip(_axes(n, H), lim)):
                if k in ("thigh", "clav") and q == 1 and d == "l": lo, hi = -hi, -lo      # aside is outward on both sides
                out.append('<joint name="%s_%d" type="hinge" axis="%f %f %f" range="%f %f" limited="true" damping="%f" stiffness="%f" armature="%f"/>' % (n, q, *ax, lo, hi, lim[3] * (1. if q < 2 else .7), lim[3] * .12, .004 + lim[3] * .003))
        mass = WEIGHT * size ** 2 / 3.2 * 3.2 * w; g = 'mass="%f" friction=".95 .02 .002" condim="4"' % (.001 if off and n == "head" else mass)
        if off and n == "head": g += ' contype="0" conaffinity="0"'
        if n in ("pelvis", "chest", "waist"):   # broad, not round: two rods side by side
            e = (H[I[c]] - h) if c else np.array([0, 0, .1]); s = abs(H[I["thigh_l"]][0]) * (1.02 if n == "pelvis" else .8) if n != "chest" else abs(H[I["upperarm_l"]][0]) * .50; t2 = t * .88
            lo, hi = (np.array([0, 0, -.03]), e * .9) if n == "pelvis" else (e * .1, e * .95) if n == "waist" else (np.zeros(3), e * .72)
            for x in (-s, s): out.append('<geom type="capsule" fromto="%f %f %f %f %f %f" size="%f" %s/>' % (*(lo + [x, 0, 0]), *(hi + [x, 0, 0]), t2, g.replace('mass="%f"' % mass, 'mass="%f"' % (mass / 2))))
        elif n == "head": out.append('<geom type="ellipsoid" pos="0 %f %f" size="%f %f %f" %s/>' % (-.018 * size, .075 * size, .074 * size, .098 * size, .118 * size, g))
        elif k == "hand": e = H[I[f"middle_03_{d}"]] - h; out.append('<geom type="capsule" fromto="0 0 0 %f %f %f" size="%f" %s/>' % (*e * .9, max(.016, t * .7), g))
        elif k == "foot": e = H[I[c]] - h; out.append('<geom type="capsule" fromto="%f %f %f %f %f %f" size="%f" %s/>' % (0, .03, e[2] * .45, e[0] * 1.35, e[1] * 1.35, e[2] * .75, t * .85, g.replace("friction=\".95", "priority=\"1\" friction=\".35")))      # a sole that carries nothing slides: bent legs fall aside
        elif k == "clav": out.append('<geom type="sphere" size=".03" contype="0" conaffinity="0" mass="%f"/>' % mass)
        else: e = H[I[c]] - h; u = unit(e) * t * .5; out.append('<geom type="capsule" fromto="%f %f %f %f %f %f" size="%f" %s/>' % (*u, *(e - u), t * .92, g))
        if k == "calf": out.append('<geom type="sphere" pos="0 %f 0" size="%f" mass=".05" friction=".95 .02 .002" condim="4" contype="2" conaffinity="0"/>' % (-.048 * size, .078 * size))      # the kneecap in its cloth, for the ground only
        for m in kids[n]: go(m, h)
        out.append("</body>")
    go("pelvis", np.zeros(3))
    if loose: out.append('<body name="loose" pos="%f %f %f"><freejoint/>%s</body>' % (*H[I["head"]], _head(size)))
    skip = [(p[2], n) for n, p in PARTS.items() if p[2]] + [("pelvis", "chest"), ("chest", "head"), ("waist", "neck"), ("thigh_l", "thigh_r")] + [(x, f"thigh_{d}") for d in "lr" for x in ("waist",)] + [(x, f"upperarm_{d}") for d in "lr" for x in ("chest", "waist", "neck")]
    return mujoco.MjModel.from_xml_string('<mujoco><compiler angle="degree" autolimits="true"/><option timestep="0.002" integrator="implicitfast" iterations="40"/><default><geom solref=".012 1" solimp=".9 .97 .004"/><joint solreflimit=".03 1"/></default><worldbody><geom name="floor" type="plane" size="30 30 1" contype="1" conaffinity="3" friction=".95 .02 .002"/>%s</worldbody><contact>%s</contact></mujoco>'
        % ("".join(out), "".join('<exclude body1="%s" body2="%s"/>' % s for s in skip)))


def _quat(R): q = np.empty(4); mujoco.mju_mat2Quat(q, np.asarray(R, float).ravel()); return q


def _angles(R, A):
    """R as turns about the three axes one after the other."""
    F = np.array(A).T; M = F.T @ R @ F; s = np.linalg.det(F)
    b = np.arcsin(np.clip(M[0, 2], -1, 1)); return np.array([np.arctan2(-M[1, 2], M[2, 2]), b, np.arctan2(-M[0, 1], M[0, 0])]) * [1, 1, 1] if s > 0 else None


def state(m, b, D, X):
    q = np.zeros(m.nq); H = b["head"]
    for n, (a, c, p, w) in PARTS.items():
        R = D[I[a]]
        if p is None: q[:3], q[3:7] = X[I[a]], _quat(R); continue
        L = D[I[PARTS[p][0]]].T @ R
        if n.startswith("upperarm"): j = m.jnt_qposadr[m.joint(n).id]; q[j:j + 4] = _quat(L)
        else: q[[m.jnt_qposadr[m.joint(f"{n}_{k}").id] for k in range(3)]] = _angles(L, _axes(n, H))
    return q


def fall(b, before, seconds, off=False, push=None, head=None, fps=FPS, jolt=0.):
    """push: {part: (velocity, where on the body in the world)}: what the blow gives it. head: how fast the
    cut-off head leaves; then the answer is (body, [(turn, place) of the head's bone])."""
    m = model(b, off, head is not None); d = mujoco.MjData(m); (D0, X0), (D, X) = before; q0, q1 = state(m, b, D0, X0), state(m, b, D, X); v = np.zeros(m.nv); mujoco.mj_differentiatePos(m, v, 1 / fps, q0, q1); lim = np.full(m.nv, 12.); lim[:3] = 4.; d.qpos[:], d.qvel[:] = q1, np.clip(v, -lim, lim)
    if head is not None: a, w = m.nq - 7, m.nv - 6; d.qpos[a:a + 3], d.qpos[a + 3:] = X[I["head"]], _quat(D[I["head"]]); d.qvel[w:w + 3] = head; d.qvel[w + 3:] = D[I["head"]].T @ np.cross([0, 0, 1.], head) * 2.2
    H = b["head"]; bones = {I[p[0]]: m.body(n).id for n, p in PARTS.items()}; rest = [k for k in range(N) if k not in bones and PAR[k] >= 0]; loc = {k: D[PAR[k]].T @ D[k] for k in rest}; out, fly = [], []; steps = round(1 / fps / m.opt.timestep); sub = 1 / fps / steps; m.opt.timestep = sub
    mujoco.mj_forward(m, d)
    for part, (vel, at) in (push or {}).items(): i = m.body(part).id; J, K = np.zeros((3, m.nv)), np.zeros((3, m.nv)); mujoco.mj_jac(m, d, J, K, np.asarray(at, float), i); f = np.asarray(vel, float) * m.body_mass[i]; mujoco.mj_solveM(m, d, (g := np.zeros((1, m.nv))), (J.T @ f)[None]); d.qvel[:] += g[0]
    rng, pull = np.random.default_rng(8), np.zeros(m.nv)
    for f in range(int(round(seconds * fps)) + 1):
        if f:
            if jolt:      # a shocking weapon: every muscle pulls at once, a few times, weaker and weaker
                u = f / fps; k = jolt * max(0., 1 - u / 1.1) * (np.sin(2 * np.pi * 7 * u) > -.2); d.qfrc_applied[:] = 0
                if f % 4 == 1: pull = rng.normal(size=m.nv) * 14.
                d.qfrc_applied[6:] = (pull * k)[6:]
            for _ in range(steps): mujoco.mj_step(m, d)
        E = np.tile(np.eye(3), (N, 1, 1)); w = min(1., f / fps / .7); w = w * w * (3 - 2 * w)
        for k in range(N):
            if k in bones: E[k] = d.xmat[bones[k]].reshape(3, 3)
            elif PAR[k] >= 0:
                L = loc[k]; free = "thumb" in BONES[k] or any(z in BONES[k] for z in ("index", "middle", "ring", "pinky")); E[k] = E[PAR[k]] @ (blend(L, w) if free else L)
        if head is not None: i = m.body("loose").id; fly.append((d.xmat[i].reshape(3, 3).copy(), d.xpos[i].copy()))
        out.append((E, fk(b, E, d.xpos[m.body("pelvis").id].copy())))
    return (out, fly) if head is not None else (out, None)


def thrown(size, D, x, way, turning, seconds, fps=FPS):
    """A cut-off head let go of: [(turn, place) of its bone] from where the hand opens."""
    m = mujoco.MjModel.from_xml_string('<mujoco><option timestep="0.002"/><worldbody><geom type="plane" size="30 30 1" friction=".95 .02 .002"/><body name="loose" pos="0 0 1"><freejoint/>%s</body></worldbody></mujoco>' % _head(size)); d = mujoco.MjData(m); d.qpos[:3], d.qpos[3:7] = x, _quat(D); d.qvel[:3], d.qvel[3:] = way, D.T @ np.asarray(turning, float); out = []; mujoco.mj_forward(m, d)
    for f in range(int(seconds * fps) + 1): out.append((d.xmat[1].reshape(3, 3).copy(), d.xpos[1].copy())); [mujoco.mj_step(m, d) for _ in range(round(1 / fps / .002))]
    return out


def _head(size): return '<geom type="ellipsoid" pos="0 %f %f" size="%f %f %f" mass="4.6" friction=".9 .02 .006" condim="6"/><geom type="sphere" pos="0 %f %f" size="%f" mass=".1" friction=".9 .02 .006" condim="6"/>' % (-.018 * size, .075 * size, .074 * size, .098 * size, .118 * size, -.115 * size, .05 * size, .022 * size)


def blend(L, w):
    """A finger lets go: from how it was held to how it hangs, a little curled (the rest pose of the body)."""
    c = np.clip((np.trace(L) - 1) / 2, -1, 1); a = np.degrees(np.arccos(c))
    if a < .5: return L
    v = np.array([L[2, 1] - L[1, 2], L[0, 2] - L[2, 0], L[1, 0] - L[0, 1]]); from_ = a * (1 - .72 * w); return about_(v, from_)


def about_(v, deg): v = v / np.linalg.norm(v); K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]); q = np.radians(deg); return np.eye(3) + np.sin(q) * K + (1 - np.cos(q)) * K @ K
