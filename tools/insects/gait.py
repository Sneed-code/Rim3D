"""Walks a rigged creature in Blender with the game's own foot solver (legbridge.cpp), over any ground."""
import ctypes
import hashlib
import json
import math
import os
import subprocess
import tempfile

import mathutils

HERE = os.path.dirname(os.path.abspath(__file__))
SIM = os.path.join(HERE, "../../game/Plugins/ColonySim/Source/ColonySim")
V = mathutils.Vector


def library():
    src = [os.path.join(HERE, "legbridge.cpp"), os.path.join(SIM, "Private/LegGait.cpp"), os.path.join(SIM, "Private/ClimbOut.cpp"), os.path.join(SIM, "Private/StrikeDrive.cpp")]
    dep = src + [os.path.join(SIM, "Public/ColonySim", h) for h in ("LegGait.h", "ClimbOut.h", "StrikeDrive.h")]
    was = hashlib.sha1(b"".join(open(p, "rb").read() for p in dep)).hexdigest()[:12]
    out = os.path.join(tempfile.gettempdir(), f"rim3d_legbridge_{was}.so")
    if not os.path.exists(out):                                            # (put in place whole: several may want it at once)
        own = f"{out}.{os.getpid()}"
        subprocess.run(["g++", "-std=c++20", "-O2", "-shared", "-fPIC", "-I", os.path.join(SIM, "Public"), *src, "-o", own], check=True)
        os.replace(own, out)
    lib = ctypes.CDLL(out)
    lib.leg_new.restype = ctypes.c_void_p
    lib.leg_rough.restype = lib.leg_size.restype = ctypes.c_float
    return lib


GROUND = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float))


def floats(vs):
    flat = [c for v in vs for c in v]
    return (ctypes.c_float * len(flat))(*flat)


class Walker:
    """`arm`: the armature, whose object matrix this moves. `chains`: from legs.py. `ground(x, y, z) -> (height)` or None.
    The model faces its own -Y; `scale` as the armature's."""

    def __init__(self, arm, chains, ground, scale=1.0, arms=()):
        self.arm, self.scale, self.lib = arm, scale, library()
        self.chains = [c["bones"] for c in chains]
        self.base = arm.matrix_world.copy()  # the import's own turn
        arm.data.pose_position = "REST"
        rest = []
        self.tips = []
        pairs = {}
        sides, order = [], []
        for c in chains:
            pts = [self.base @ arm.data.bones[b].head_local for b in c["bones"]]
            tip = V(c["foot"])
            self.tips.append(arm.data.bones[c["bones"][-1]].matrix_local.inverted() @ (self.base.inverted() @ tip))
            for p in pts + [tip]:
                rest.append(self.to_body(p) * scale)
            side = 1 if tip.x > 0 else 0
            sides.append(side)
            order.append(pairs.get(side, 0))
            pairs[side] = order[-1] + 1
        self.arms = []  # other limbs that keep off the ground: (bones, tip in the last one's space)
        for c in arms:
            pts = [self.base @ arm.data.bones[b].head_local for b in c["bones"]]
            out = (pts[-1] - pts[0]) * V((1, 1, 0))
            tip = pts[-1] + out.normalized() * c["tip"][0] * scale + V((0, 0, c["tip"][1] * scale))
            self.arms.append((c["bones"], arm.data.bones[c["bones"][-1]].matrix_local.inverted() @ (self.base.inverted() @ tip)))
        arm.data.pose_position = "POSE"
        self.count = len(chains[0]["bones"]) + 1
        self.fn = GROUND(lambda n, o: self.on_ground(ground, n, o))
        n = len(chains)
        self.h = ctypes.c_void_p(self.lib.leg_new(n, self.count, floats(rest), (ctypes.c_int * n)(*sides), (ctypes.c_int * n)(*order), self.fn))
        self.landed = []
        self.skip = set()  # legs the clip keeps for itself (a strike with the front pair)

    @staticmethod
    def to_body(p):  # model space (faces -Y) to the solver's body space (x ahead, y left)
        return V((-p.y, p.x, p.z))

    @staticmethod
    def on_ground(ground, n, o):
        z = ground(n[0], n[1], n[2])
        if z is None:
            return 0
        o[0], o[1], o[2] = n[0], n[1], z
        return 1

    @staticmethod
    def frame(at, yaw):
        f = V((math.cos(yaw), math.sin(yaw), 0))
        return floats([V(at), f, V((-f.y, f.x, 0)), V((0, 0, 1))])

    def reset(self, at, yaw):
        self.lib.leg_reset(self.h, self.frame(at, yaw))

    def step(self, seconds, at, yaw, hold=False):
        """Moves the solver on and returns the matrix to draw the body with (body space x ahead)."""
        out = (ctypes.c_float * 12)()
        self.lib.leg_step(self.h, ctypes.c_float(seconds), self.frame(at, yaw), int(hold), out)
        o, f, l, u = (V(out[i * 3:i * 3 + 3]) for i in range(4))
        self.landed = []
        at3 = (ctypes.c_float * 3)()
        for i in range(len(self.chains)):
            if self.lib.leg_foot(self.h, i, at3) == 1:
                self.landed.append(V(at3))
        m = mathutils.Matrix.Identity(4)
        s = self.scale
        for r in range(3):  # model x is left, model -y is ahead
            m[r][0], m[r][1], m[r][2], m[r][3] = l[r] * s, -f[r] * s, u[r] * s, o[r]
        self.drawn = m
        return m

    def pose(self, view_layer, extra=None, strike=None):
        """Draws the body where the solver has it (`extra`: a matrix in model space on top: a rear, a lunge) and bends every
        leg of the pose the armature has now to reach its foot. `strike`: the ground's height; a leg the clip lifts well over it
        stays the clip's own (as LegPlant.cpp does in the game). Keys nothing."""
        arm = self.arm
        arm.matrix_world = self.drawn @ (extra or mathutils.Matrix.Identity(4)) @ self.base
        view_layer.update()
        world = arm.matrix_world.copy()
        back = world.inverted()
        want = {}
        for i, bones in enumerate(self.chains):
            if i in self.skip:
                continue
            mats = [arm.pose.bones[b].matrix.copy() for b in bones]
            pts = [world @ m.translation for m in mats] + [world @ (mats[-1] @ self.tips[i])]
            buf = floats(pts)
            self.lib.leg_bend(self.h, i, self.count, buf)
            new = [V(buf[j * 3:j * 3 + 3]) for j in range(self.count)]
            if strike is not None:
                t = min(max((pts[-1].z - strike - 0.08) / 0.14, 0), 1)
                t = t * t * (3 - 2 * t)
                bent = list(new)
                for j in range(self.count - 1):
                    clip = pts[j + 1] - pts[j]
                    new[j + 1] = new[j] + (bent[j + 1] - bent[j]).lerp(clip, t).normalized() * clip.length
            self.turned(bones, mats, pts, new, back, want)
        for bones, tip in self.arms:
            mats = [arm.pose.bones[b].matrix.copy() for b in bones]
            pts = [world @ m.translation for m in mats] + [world @ (mats[-1] @ tip)]
            buf = floats(pts)
            self.lib.leg_keep_up(self.h, len(pts), buf)
            new = [V(buf[j * 3:j * 3 + 3]) for j in range(len(pts))]
            if max((a - b).length for a, b in zip(new, pts)) > 1e-4:
                self.turned(bones, mats, pts, new, back, want)
        for i, bones in enumerate(self.chains):  # parents first
            if i in self.skip:
                continue
            for b in bones:
                arm.pose.bones[b].matrix = want[b]
                view_layer.update()
        for bones, _ in self.arms:
            for b in bones:
                if b in want:
                    arm.pose.bones[b].matrix = want[b]
                    view_layer.update()

    @staticmethod
    def turned(bones, mats, pts, new, back, want):
        """The matrices of a limb's bones that take its joints from `pts` to `new`."""
        for j, b in enumerate(bones):
            old_dir = (back.to_3x3() @ (pts[j + 1] - pts[j])).normalized()
            new_dir = (back.to_3x3() @ (new[j + 1] - new[j])).normalized()
            turn = old_dir.rotation_difference(new_dir).to_matrix()
            m = (turn @ mats[j].to_3x3()).to_4x4()
            m.translation = back @ new[j]
            want[b] = m

    def drive(self, t, hit_at, room, kg):
        """The body's weight in a blow, as the game lays it on (StrikeDrive.h): pass to `pose` as `extra`."""
        out = (ctypes.c_float * 3)()
        self.lib.strike_body(*(ctypes.c_float(v) for v in (t, hit_at, self.lib.leg_size(self.h), room, kg)), out)
        return mathutils.Matrix.Translation((0, -out[0] / self.scale, out[1] / self.scale)) @ mathutils.Matrix.Rotation(-math.radians(out[2]), 4, "X")

    def roughness(self):
        return self.lib.leg_rough(self.h)

    def slips(self):
        return self.lib.leg_slips(self.h)

    def bones(self):
        return [b for c in self.chains for b in c]


def chains_of(path, model):
    return json.load(open(path))[model]
