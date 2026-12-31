"""The game's own drool on a creature in a film (docs/design/drool.md): Wet(rig, places, size).step(seconds, G, J at that size and place, wet)."""
import ctypes
import os
import subprocess
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SIM = os.path.join(HERE, "../../game/Plugins/ColonySim/Source/ColonySim")


def library():
    out = os.path.join(tempfile.gettempdir(), "rim3d_droolbridge.so")
    src = [os.path.join(HERE, "droolbridge.cpp"), os.path.join(SIM, "Private/Drool.cpp")]
    if not os.path.exists(out) or os.path.getmtime(out) < max(map(os.path.getmtime, src + [os.path.join(SIM, "Public/ColonySim/Drool.h")])):
        own = f"{out}.{os.getpid()}"
        subprocess.run(["g++", "-std=c++20", "-O2", "-shared", "-fPIC", "-I", os.path.join(SIM, "Public"), *src, "-o", own], check=True)
        os.replace(own, out)
    lib = ctypes.CDLL(out)
    lib.drool_new.restype = ctypes.c_void_p
    lib.drool_points.restype, lib.drool_triangles.restype = ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_int)
    return lib


def floats(a):
    a = np.ascontiguousarray(a, np.float32)
    return a.ctypes.data_as(ctypes.POINTER(ctypes.c_float)), a


class Wet:
    def __init__(self, rig, places, size, seed=1):
        self.lib, self.n, self.size = library(), len(places), size
        model = lambda p: np.array((p[1], -p[0], p[2]), float)          # noqa: E731  (ahead, left, up) as the model has it
        self.bone = [rig.at[p["bone"]] for p in places]
        self.at, self.out = np.array([model(p["at"]) for p in places]), np.array([model(p["out"]) for p in places])
        _, w = wet = floats([p["wet"] for p in places])
        free = floats([p["free"] for p in places])
        ends = (ctypes.c_int * self.n)(*[p.get("with", -1) for p in places])
        self.h = ctypes.c_void_p(self.lib.drool_new(self.n, wet[0], free[0], ends, ctypes.c_float(size), seed))
        self.spots, self.now = [], 0.0

    def step(self, seconds, G, J, wet):
        at = J[self.bone] + np.einsum("nij,nj->ni", G[self.bone], self.at) * self.size
        out = np.einsum("nij,nj->ni", G[self.bone], self.out)
        a, o = floats(at), floats(out)
        self.lib.drool_step(self.h, ctypes.c_float(seconds), self.n, a[0], o[0], ctypes.c_float(wet))
        self.now += seconds
        buf = (ctypes.c_float * 256)()
        for k in range(self.lib.drool_landed(self.h, buf, 64)):
            self.spots.append((self.now, *buf[k * 4:k * 4 + 4]))

    def mesh(self, sides=8):
        n, m = ctypes.c_int(), ctypes.c_int()
        self.lib.drool_draw(self.h, sides, ctypes.byref(n), ctypes.byref(m))
        if not n.value:
            return np.zeros((0, 3), np.float32), np.zeros((0, 3), np.int32)
        return (np.ctypeslib.as_array(self.lib.drool_points(self.h), (n.value, 3)).copy(), np.ctypeslib.as_array(self.lib.drool_triangles(self.h), (m.value, 3)).copy())

    def count(self):
        c = (ctypes.c_int * 6)()
        self.lib.drool_count(self.h, c)
        return dict(zip(("hanging", "between", "falling", "broke", "fell", "thrown"), c))
