"""The game's own rule for chained bodies (Bound.cpp) for the tools here: on a recording's skeleton (clips.py) and on the preview's people (film.py)."""
import ctypes, os, subprocess, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.dirname(os.path.dirname(HERE)); sys.path[:0] = [REPO + "/tools/mocap/pair", REPO + "/tools/executions"]
from paths import WORK

SIM = REPO + "/game/Plugins/ColonySim/Source/ColonySim"; SO = WORK + "/bound.so"; SRC = [f"{SIM}/Private/{n}.cpp" for n in ("Bound", "PairFit", "ArmPose", "WireRope")] + [HERE + "/api.cpp"]
if not os.path.exists(SO) or os.path.getmtime(SO) < max(map(os.path.getmtime, SRC + [SIM + "/Public/ColonySim/Bound.h"])):
    subprocess.check_call(["g++", "-std=c++20", "-O2", "-shared", "-fPIC", "-I" + SIM + "/Public", "-isystem", SIM + "/../../ThirdParty/entt", "-isystem", SIM + "/../../ThirdParty", *SRC, "-o", SO])
L = ctypes.CDLL(SO); A = np.ctypeslib.ndpointer; L.cb_solve.argtypes = [A("f8", flags="C"), A("i4", flags="C"), ctypes.c_int, ctypes.c_double, A("f8", flags="C")]
DP = A("f8", flags="C"); D_, I_ = ctypes.c_double, ctypes.c_int; L.cb_sag.argtypes = [DP, DP, D_, D_, I_, DP]; L.cb_rope.restype = ctypes.c_void_p; L.cb_swing.argtypes = [ctypes.c_void_p, DP, DP, D_, D_, D_, I_, DP]
FREE, FRONT, BEHIND, SPREAD = range(4)


def how(wrists=FREE, ankles=False, hogtied=False, rope=False): return np.array([wrists, ankles, hogtied, rope], "i4")


def solve(joints, size, girth, front, ankles, toes, holds, rings=None, weight=1.):
    """joints: the 16 of pairfit::Body. Returns hands [weight, wrist, fingers, palm, pole] x2 and feet [weight, ankle, knee] x2."""
    a = np.concatenate([np.ravel(joints), [size, girth], front, np.ravel(ankles), np.ravel(toes), np.ravel(rings) if rings is not None else np.zeros(12)]).astype("f8"); o = np.zeros(40)
    L.cb_solve(a, holds, int(rings is not None), weight, o); return o[:26].reshape(2, 13), o[26:].reshape(2, 7)


def sag(a, b, length, pitch, turned=True): o = np.zeros(9 * 401); n = L.cb_sag(np.asarray(a, "f8"), np.asarray(b, "f8"), length, pitch, int(turned), o); return o[:9 * n].reshape(n, 3, 3)
class Swing:
    def __init__(s, length, pitch): s.r, s.l, s.p, s.fresh = L.cb_rope(), length, pitch, 1
    def step(s, a, b, seconds): o = np.zeros(9 * 401); n = L.cb_swing(s.r, np.asarray(a, "f8"), np.asarray(b, "f8"), s.l, s.p, seconds, s.fresh, o); s.fresh = 0; return o[:9 * n].reshape(n, 3, 3)
