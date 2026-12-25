"""The game's own stretching-skin rule (SkinStretch.cpp, built as api.cpp says) for the preview scripts, and how a stretched skin
moves its scales apart (the same sum as SkinStretch.hlsl)."""
import ctypes
import json
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
F = ctypes.POINTER(ctypes.c_float)
FIELDS = ("spread", "keep", "push", "hertz", "damping", "ripple", "squeeze", "drag")


def skins():
    with open(os.path.join(HERE, "skins.json"), encoding="utf-8") as f:
        return json.load(f)


def flat(a):
    a = np.ascontiguousarray(a, dtype=np.float32)
    return a, a.ctypes.data_as(F)


class Rule:
    def __init__(self, library, kind):
        self.lib = ctypes.CDLL(library)
        for name, gives in (("tubeNew", ctypes.c_void_p), ("tubeStep", ctypes.c_int), ("pathLength", ctypes.c_float), ("pushOut", ctypes.c_int)):
            getattr(self.lib, name).restype = gives
        self.kind = skins()[kind]
        self.skin = np.array([self.kind[k] for k in FIELDS], "f4")
        self.tube = None

    def length(self, knots):
        k, kp = flat(knots)
        return self.lib.pathLength(kp, len(k))

    def at(self, knots, s):
        """Place and way at `s` metres."""
        k, kp = flat(knots)
        out, op = flat(np.zeros(6))
        self.lib.pathAt(kp, len(k), ctypes.c_float(s), op)
        return out[:3].astype(float), out[3:].astype(float)

    def start(self, length, nodes=48):
        self.nodes = nodes
        self.tube = ctypes.c_void_p(self.lib.tubeNew(ctypes.c_float(length), nodes))

    def step(self, seconds, load):
        q, qp = flat(load if load is not None else np.zeros(5))
        k, kp = flat(self.skin)
        return bool(self.lib.tubeStep(self.tube, ctypes.c_float(seconds), qp, 0 if load is None else 1, kp))

    def swells(self):
        out, op = flat(np.zeros(self.nodes))
        self.lib.tubeRead(self.tube, op)
        return out

    def move(self, p, soft, knots):
        """Points after the rule, and the stretch it gives itself: round, along, way."""
        q, qp = flat(p.copy())
        w, wp = flat(soft)
        k, kp = flat(knots)
        s, sp = flat(self.skin)
        out, op = flat(np.zeros((len(q), 5)))
        self.lib.tubeMove(self.tube, qp, wp, len(q), kp, len(k), sp, op)
        return q.astype(float), out

    def out_of(self, p, load, knots, skin):
        q, qp = flat(p.copy())
        k, kp = flat(knots)
        a, ap = flat(load)
        n = self.lib.pushOut(qp, len(q), ap, kp, len(k), ctypes.c_float(skin))
        return q.astype(float), n


def spread(rest, now, uv, tri, most):
    """How a stretched skin moves a scale's own points, for each corner of each triangle: a 2x2 matrix in the sheet's terms (what a
    texel's way from the middle of its scale was before the stretch), and the area's stretch. A scale keeps its size, so its rim is
    reached sooner and what lies beyond is skin. Last: how much each triangle counts."""
    def edges(p):
        return np.stack([p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]]], 2)
    e = np.stack([uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]], 2)     # sheet, 2x2
    bad = np.abs(np.linalg.det(e)) < 1e-12
    e[bad] = np.eye(2)
    back = np.linalg.inv(e)
    before, after = edges(rest) @ back, edges(now) @ back            # metres for a step on the sheet, 3x2
    g, h = before.transpose(0, 2, 1) @ before, after.transpose(0, 2, 1) @ after
    g[bad] = h[bad] = np.eye(2)
    v, w = np.linalg.eigh(g)
    bad |= v[:, 1] > 60 * np.maximum(v[:, 0], 1e-12)        # a sliver at a seam says nothing about the skin
    v = np.maximum(v, 1e-9)
    half = (w * np.sqrt(v)[:, None]) @ w.transpose(0, 2, 1)
    less = (w / np.sqrt(v)[:, None]) @ w.transpose(0, 2, 1)
    v, w = np.linalg.eigh(less @ h @ less)
    s = np.clip(np.sqrt(np.maximum(v, 0)), 1.0, most)
    m = (w * s[:, None]) @ w.transpose(0, 2, 1)
    return less @ m @ half, s.prod(1), np.where(bad, 0.0, np.abs(np.linalg.det(e)))
