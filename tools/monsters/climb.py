"""How a monster climbs out of a hole in the ground (docs/design/void-rift.md "Climbing out"): its own model, posed by the game's
own rule (ClimbOut.h, LegGait::climb, through tools/insects/legbridge.cpp). Fails if anything shows before it starts, a hand
misses what it holds, or it doesn't end as it stands. One plain clay sheet to look at, no scene, no Blender.

  climb.py <out.jpg> <model.glb> ... [hole=2.0]"""
import ctypes
import json
import os
import sys

import bpy  # noqa: F401  mathutils comes with it
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/../insects"]
import gait  # noqa: E402
import limp  # noqa: E402

A12, A14 = ctypes.c_float * 12, ctypes.c_float * 14
SECONDS = 2.3


def floats(a):
    a = np.ravel(a)
    return (ctypes.c_float * len(a))(*map(float, a))


def between(a, b):
    a, b = a / max(np.linalg.norm(a), 1e-9), b / max(np.linalg.norm(b), 1e-9)
    v, c = np.cross(a, b), float(a @ b)
    if c < -0.9999:
        return np.diag((1.0, -1.0, -1.0))
    k = np.array(((0, -v[2], v[1]), (v[2], 0, -v[0]), (-v[1], v[0], 0)))
    return np.eye(3) + k + k @ k / (1 + c)


def solid(R, t):
    m = np.eye(4)
    m[:3, :3], m[:3, 3] = R, t
    return m


class Climber:
    """Model space: metres, z up, it faces -Y and its left is +X. A pose is what moves each bone's skin (limp.Model.pose)."""

    def __init__(self, path, hole=2.0, scale=1.0, floor=lambda x, y: 0.0):
        self.m = m = limp.Model(path)
        self.name = os.path.basename(path).split(".")[0]
        art = next(e for e in json.load(open(HERE + "/../../assets/animal_art.json"))["imports"] if e.get("model") == self.name)
        self.scale, self.floor, self.lib = scale, floor, gait.library()
        self.id = {n: i for i, n in enumerate(m.names)}
        carry = art["rig"].get("carry", {})
        self.close = (carry.get("fingerNear", 0), carry.get("fingerFar", 0))
        for k, v in art["rig"].get("gait", {}).items():
            assert self.lib.leg_rule(k.encode(), ctypes.c_float(float(v))), k
        self.legs, sides, pairs, count = [], [], [], {}
        self.lib.leg_new.restype = ctypes.c_void_p
        for leg in art["rig"]["legs"]:
            b = [self.id[n] for n in leg["bones"]]
            t = leg["tip"]
            if len(t) == 3:
                tip = m.at[b[-1]] + np.array((t[1], -t[0], t[2]))
            else:  # the insects' way: outward from the leg's root, and up
                out = (m.at[b[-1]] - m.at[b[0]]) * (1, 1, 0)
                tip = m.at[b[-1]] + out / max(np.linalg.norm(out), 1e-9) * t[0] + np.array((0, 0, t[1]))
            fingers = []
            for n, f in leg.get("fingers", []):
                w = m.at[self.id[f]] - m.at[self.id[n]]
                ax = np.cross(w, (0, 0, 1))
                fingers.append((self.id[n], self.id[f], ax / np.linalg.norm(ax)))
            left = int(tip[0] > 0)
            sides.append(left), pairs.append(count.get(left, 0))
            count[left] = pairs[-1] + 1
            self.legs.append((b, tip, fingers))
        self.fn = gait.GROUND(self._ground)
        wide = max((len(b) for b, _, _ in self.legs), default=0) + 1
        flat = []
        for b, tip, _ in self.legs:
            p = [m.at[k] for k in b] + [tip]
            assert len(p) == wide
            flat += [(-q[1] * scale, q[0] * scale, q[2] * scale) for q in p]
        self.h = ctypes.c_void_p(self.lib.leg_new(len(self.legs), wide, floats(flat or [0]), (ctypes.c_int * 8)(*sides), (ctypes.c_int * 8)(*pairs), self.fn))
        # What the game reads off the model's box (AnimalActor): how high its middle is, and how deep it must hang to be out of sight.
        lo, hi = np.percentile(m.P, 0.2, 0) * scale, np.percentile(m.P, 99.8, 0) * scale
        self.middle = float(lo[2] + hi[2]) / 2
        self.depth = self.middle + 0.87 * min(0.5 * float(hi[1] - lo[1]), 1.4 * self.middle) + 0.5 * (float(hi[2]) - self.middle) + 0.25
        back = float(max([t[1] for _, t, _ in self.legs], default=0.0)) * scale
        self.hole, self.away = hole, hole + max(back, 0.0) + 0.35     # how far from the middle of the hole it stands
        self.way = self.away - (max(0.0, hole - 0.5 * float(hi[2] - lo[2])) if self.legs else 0.0)
        self.miss = 0.0

    def clip(self, name, share=0.0):
        """A clip's pose, facing the way the model does (some files turn their skeleton a quarter on its own node)."""
        M = self.m.pose(name, share)
        quarter = round(np.degrees(np.arctan2(M[0][1, 0] - M[0][0, 1], M[0][0, 0] + M[0][1, 1])) / 90) * np.pi / 2
        c, s = np.cos(quarter), np.sin(quarter)
        return solid(np.array(((c, s, 0), (-s, c, 0), (0, 0, 1))), (0, 0, 0)) @ M

    def _ground(self, n, o):
        o[0], o[1], o[2] = n[0], n[1], self.floor(n[0], n[1])
        return 1

    def pose(self, share, at, yaw, M):
        """`at`: where it will stand. Gives every bone's matrix in the world."""
        lib = self.lib
        c, n = np.cos(yaw), np.sin(yaw)
        stand = A12(*at, c, n, 0, -n, c, 0, 0, 0, 1)
        if not self.legs:                                 # it floats up, turning
            lib.climb_turn.restype = ctypes.c_float
            a = yaw + np.radians(lib.climb_turn(ctypes.c_float(share)))
            M = solid(np.array(((np.cos(a - yaw), -np.sin(a - yaw), 0), (np.sin(a - yaw), np.cos(a - yaw), 0), (0, 0, 1))), (0, 0, 0)) @ M
        out = A12()
        mid = (at[0] - c * self.away, at[1] - n * self.away)
        lib.leg_climb(self.h, ctypes.c_float(share), stand, floats((*mid, self.floor(*mid), self.hole, self.way, self.depth, self.middle)), out)
        return self._limbs(out, M)

    def walk(self, seconds, at, yaw, M):
        """And on from there, as LegGait::step has it."""
        c, n = np.cos(yaw), np.sin(yaw)
        out = A12()
        self.lib.leg_step(self.h, ctypes.c_float(seconds), A12(*at, c, n, 0, -n, c, 0, 0, 0, 1), 0, out)
        if not self.legs:
            out = A12(*at, c, n, 0, -n, c, 0, 0, 0, 1)
        return self._limbs(out, M)

    def _limbs(self, out, M):
        lib, m, s = self.lib, self.m, self.scale
        o, f, l, u = np.array(out, float).reshape(4, 3)
        B = np.stack([l, -f, u], 1)
        was = solid(B * s, o) @ M
        now = was.copy()
        self.feet = []
        fixed = {}
        for i, (b, tip, fingers) in enumerate(self.legs):
            ff = A14()
            lib.leg_foot_frame(self.h, i, ff)
            v = np.array(ff, float)
            fa, fo, fl, fu = v[:12].reshape(4, 3)
            H = np.stack([fl, -fo, fu], 1)
            wrist = fa + H @ (m.at[b[-1]] - tip) * s
            pts = np.array([(was[k] @ (*m.at[k], 1))[:3] for k in b])
            buf = floats(pts)
            lib.leg_bend_to(self.h, len(b), buf, floats(wrist))
            new = np.array(buf, float).reshape(-1, 3)
            for k in range(len(b) - 1):
                R = between(pts[k + 1] - pts[k], new[k + 1] - new[k]) @ was[b[k]][:3, :3]
                fixed[b[k]] = solid(R, new[k] - R @ m.at[b[k]])
            fixed[b[-1]] = solid(H * s, new[-1] - H @ m.at[b[-1]] * s)
            self.feet.append((v[13] > 0.5, float(np.linalg.norm(new[-1] - wrist)), fa, new))
            for near, far, ax in fingers:
                for k, deg in ((near, self.close[0]), (far, self.close[1])):
                    fixed[k] = (H @ ax, -v[12] * np.radians(deg))
        for k, p in enumerate(m.parents):                 # parents come first
            x = fixed.get(k)
            if isinstance(x, np.ndarray):
                now[k] = x
                continue
            if p >= 0:
                now[k] = now[p] @ np.linalg.inv(was[p]) @ was[k]
            if x is not None:
                ax, a = x
                K = np.array(((0, -ax[2], ax[1]), (ax[2], 0, -ax[0]), (-ax[1], ax[0], 0)))
                R = np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K
                j = (now[k] @ (*m.at[k], 1))[:3]
                now[k] = solid(R, j - R @ j) @ now[k]
        return now


def main():
    args = [a for a in sys.argv[2:] if "=" not in a]
    hole = next((float(a[5:]) for a in sys.argv if a.startswith("hole=")), 2.0)
    rows, bad = [], []
    for path in args:
        c = Climber(path, hole)
        M = c.clip("Idle")
        at, yaw = (c.away, 0.0, 0.0), 0.0
        worst, before, jump = 0.0, None, 0.0
        for k in range(71):
            now = c.pose(k / 70, at, yaw, M)
            for stands, miss, foot, _ in c.feet:
                worst = max(worst, miss if stands else 0.0)
            J = np.array([(q @ (*a, 1))[:3] for q, a in zip(now, c.m.at)])
            if k == 0:
                top = limp.moved(c.m, now)[:, 2].max()
            if before is not None and (far := np.linalg.norm(J - before, axis=1)).max() > jump:
                jump, who = float(far.max()), f"{c.m.names[int(far.argmax())]} at {k / 70:.2f}"
            before = J
        size = np.ptp(c.m.P[:, 1])
        print(f"{c.name}: hangs {c.depth:.2f} m down, its highest point {top:.2f} m over the ground; hands miss by {worst * 100:.1f} cm at most; fastest joint {jump * 70 / SECONDS:.1f} m/s ({who})")
        bad += [f"{c.name}: {w}" for w, so in (("shows before it starts", top > 0.0), ("a hand misses its hold", worst > max(0.12, 0.06 * size))) if so]
        wide = c.away * 2.4
        row = []
        for u in (0.12, 0.2, 0.3, 0.38, 0.46, 0.56, 0.66, 0.76, 0.86, 1.0):
            v = limp.moved(c.m, c.pose(u, at, yaw, M))
            whole, c.m.F = c.m.F, c.m.F[(v[c.m.F][:, :, 2] > 0).all(1)]     # what is still under the ground isn't seen
            row.append(limp.clay(c.m, v, 0, wide, (c.away * 0.55, 0), 2.6))
            c.m.F = whole
        strip = Image.new("L", (sum(p.width for p in row[:5]), 2 * row[0].height + 14), 255)
        for i, p in enumerate(row):
            strip.paste(p, (i % 5 * p.width, 14 + i // 5 * p.height))
        ImageDraw.Draw(strip).text((4, 1), c.name, fill=0)
        rows.append(strip)
    sheet = Image.new("L", (max(r.width for r in rows), sum(r.height for r in rows)), 255)
    y = 0
    for r in rows:
        sheet.paste(r, (0, y))
        y += r.height
    sheet.save(sys.argv[1], quality=88)
    print("\n".join("WRONG " + b for b in bad) or "all well")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
