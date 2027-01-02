"""Karate and boxing takes of the free CMU motion library (huggingface codepawl/cmu-mocap-glb) as whole-body turns on the game's own skeleton.
read(take) gives D (turn of every bone from its rest pose, 60 a second) and the hips' path; kept in PAIR_WORK/cmu so a take is read once."""
import os, subprocess, sys, types
import numpy as np
from thrust import Rig

WORK = os.environ.get("PAIR_WORK", "/root/work/pair"); STORE = WORK + "/cmu"
URL = "https://huggingface.co/datasets/codepawl/cmu-mocap-glb/resolve/main/skeleton/{0}/{0}_skeleton.glb"
FPS = 60


def convert(path, B):
    for m, k in (("bpy", None), ("mathutils", "Matrix")):     # cmu_pair is written for Blender, but its reader needs none of it
        if m not in sys.modules: sys.modules[m] = types.ModuleType(m); k and setattr(sys.modules[m], k, None)
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mocap")); import cmu_pair as C
    C.FPS, C.CALM = FPS, 1.0; turns, p = C.read(path); H, i, fr, fw = B.H0, B.i, C.frame, np.array([0, -1., 0]); aim = {n: turns[s] for n, s in C.WHOLE.items()}
    for side, s, o in (("Left", "l", 1.), ("Right", "r", -1.)):
        h = lambda n: H[i[side + n]]; ac = np.array([o, 0, 0]); ap, ar = h("Hand") - h("ForeArm"), h("ForeArm") - h("Arm")
        aim[side + "Arm"] = turns[s + "humerus"] @ fr(ac, fw) @ fr(ar, ap).T; aim[side + "ForeArm"] = turns[s + "radius"] @ fr(ac, fw) @ fr(ap, -ar).T
        aim[side + "Hand"] = turns[s + "wrist"] @ fr(ac, fw) @ fr(h("HandMiddle1") - h("Hand"), h("HandThumb1") - h("Hand")).T
        for ours, a, b, bone in (("UpLeg", "femur", "tibia", h("Leg") - h("UpLeg")), ("Leg", "tibia", "foot", h("Foot") - h("Leg"))):
            al = turns[s + a][0].T @ (p[s + b][0] - p[s + a][0]); aim[side + ours] = turns[s + a] @ fr(al, -fw) @ fr(bone, -fw).T
    far = lambda a, b, c, X: np.linalg.norm(X(a) - X(b)) + np.linalg.norm(X(b) - X(c)); size = far("LeftUpLeg", "LeftLeg", "LeftFoot", lambda n: H[i[n]]) / far("lfemur", "ltibia", "lfoot", lambda n: p[n][0])
    off = .5 * (H[i["LeftUpLeg"]] + H[i["RightUpLeg"]]) - H[i["Hips"]]; hips = .5 * (p["lfemur"] + p["rfemur"]) * size - np.einsum("fij,j->fi", aim["Hips"], off); D = np.tile(np.eye(3), (len(hips), len(B.n), 1, 1))
    def turn(n):
        if n in aim: return aim[n]
        if n == "Hips": return aim["Hips"]
        try: return turn(B.up(n)) if B.up(n) in i else None
        except (ValueError, IndexError): return None
    for n in B.n:
        t = turn(n)
        if t is not None: D[:, i[n]] = t
    return D, hips


def read(take, B=None):
    B = B or Rig("Rig"); os.makedirs(STORE, exist_ok=True); f = f"{STORE}/{take}.npz"
    if not os.path.exists(f):
        g = f"{STORE}/{take}.glb"
        if not os.path.exists(g): subprocess.run(["curl", "-sfL", "-o", g, URL.format(take)], check=True)
        D, h = convert(g, B); np.savez(f, D=D.astype("f4"), hips=h.astype("f4"))
    z = np.load(f); return z["D"].astype(float), z["hips"].astype(float)
