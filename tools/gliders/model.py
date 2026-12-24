"""Shapes the gliders and parachutes (docs/design/gliders.md section 7). Everything is worked out: the sails are grids of points, the
frames tubes along lines, so a coarser copy is the same sums with fewer points.

    blender -b --python tools/gliders/model.py -- <folder of textures.py's pictures> <out folder> [name...]

For each kind: <Name>_Frame.glb (poles, lines, handles), <Name>_Sail.glb (the cloth at rest) and <Name>.glb (packed up, as it lies on
the ground), with their pictures inside; and <Name>_Sail.json, the sail's grid for the game, which moves it in the wind (PawnGlider.cpp):
copy it to data/gliders/<Name>.json. And for Unreal <Part>/<Part>_Game.fbx, which goes to assets/raw/codex/ (assets/codex_art.json).
Metres, z up, the nose towards -Y. The origin is between the hands that hold it.
"""
import json
import math
import os
import sys

import numpy as np

TILE = {"GL_Pole": (0.25, 0.5), "GL_Branch": (0.25, 0.5), "GL_Rope": (0.08, 0.08), "GL_Tube": (0.3, 0.3), "GL_Carbon": (0.2, 0.2), "GL_Web": (0.048, 0.192),
        "GL_Pack": (0.8, 0.8), "GL_Leather": (0.25, 0.25)}
RNG = np.random.default_rng(7)


def V(*a):
    return np.array(a, float)


def norm(a):
    return a / np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-9)


class Mesh:
    def __init__(self):
        self.v, self.uv, self.f, self.slot, self.n = [], [], [], [], 0

    def grid(self, p, uv, slot, flip=False, wrap=False):
        """A sheet of points p[i, j] with their picture places."""
        a, b = p.shape[:2]
        k = np.arange(a * b).reshape(a, b) + self.n
        q = np.stack([k[:-1, :-1], k[1:, :-1], k[1:, 1:], k[:-1, 1:]], -1).reshape(-1, 4)
        if flip:
            q = q[:, ::-1]
        self.v.append(p.reshape(-1, 3))
        self.uv.append(uv.reshape(-1, 2))
        self.f += q.tolist()
        self.slot += [slot] * len(q)
        self.n += a * b

    def sheet(self, p, uv, slot, thick=0.0015):
        """Cloth: two skins, back to back."""
        nrm = norm(np.cross(np.gradient(p, axis=0), np.gradient(p, axis=1)))
        self.grid(p + nrm * thick / 2, uv, slot)
        self.grid(p - nrm * thick / 2, uv, slot, flip=True)

    def tube(self, pts, r, slot, sides=10, caps=True, squash=1.0, spin=0.0):
        """Round stock along points, r one radius or one a point."""
        pts = np.asarray(pts, float)
        n = len(pts)
        r = np.broadcast_to(np.asarray(r, float), (n,))
        t = norm(np.gradient(pts, axis=0))
        up = V(0, 0, 1) if abs(t[0][2]) < 0.9 else V(1, 0, 0)
        side = norm(np.cross(t[0], up))
        frames = []
        for i in range(n):  # carried along, so it never twists
            side = norm(side - t[i] * np.dot(side, t[i]))
            frames.append((side, np.cross(t[i], side)))
        s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
        a = np.linspace(0, 2 * math.pi, sides + 1) + spin
        tw, th = TILE.get(slot, (1, 1))
        shift = RNG.random(2)
        p = np.zeros((n, sides + 1, 3))
        uv = np.zeros((n, sides + 1, 2))
        for i in range(n):
            p[i] = pts[i] + r[i] * (np.cos(a)[:, None] * frames[i][0] + squash * np.sin(a)[:, None] * frames[i][1])
            uv[i, :, 0] = shift[0] + a / (2 * math.pi) * (max(0.25, round(2 * math.pi * r.mean() / tw * 4) / 4))
            uv[i, :, 1] = shift[1] + s[i] / th
        if slot == "GL_Rope":
            uv[..., 0] = shift[0] + np.linspace(0, 1, sides + 1) * 0.5
            uv[..., 1] = shift[1] + s[:, None] / (max(0.004, r.mean()) * 10)
        self.grid(p, uv, slot, flip=True)
        if caps:
            for end, back in ((0, False), (n - 1, True)):
                rim = p[end]
                mid = np.repeat(pts[end][None], sides + 1, 0)
                d = (rim - mid) @ np.stack([frames[end][0], frames[end][1]], 1)
                q = np.stack([mid, rim * 0.9 + mid * 0.1 + 0 * mid, rim])
                puff = t[end] * (r[end] * 0.18) * (1 if back else -1)
                q[0] += puff
                q[1] += puff * 0.8
                self.grid(q, shift + np.stack([d * 0, d * 0.9, d]) / tw, slot, flip=not back)

    def branch(self, pts, r, slot, sides=12):
        """A pole as it grew: a little crooked, knots where twigs were cut off, never quite round."""
        pts = np.asarray(pts, float)
        n = max(26, int(np.linalg.norm(np.diff(pts, axis=0), axis=1).sum() / 0.028))
        q, t = np.linspace(0, 1, n), np.linspace(0, 1, len(pts))
        rr = np.interp(q, np.linspace(0, 1, len(np.atleast_1d(r))), np.atleast_1d(r)) if np.ndim(r) else np.full(n, float(r))
        p = np.stack([np.interp(q, t, pts[:, i]) for i in range(3)], 1)
        ph = RNG.random(6) * 6.28
        ease = np.sin(math.pi * q) ** 0.5  # its ends stay where they are tied
        p[:, 2] += rr * 0.55 * ease * (np.sin(q * 9 + ph[0]) + 0.6 * np.sin(q * 21 + ph[1]))
        p[:, 1] += rr * 0.45 * ease * (np.sin(q * 7 + ph[2]) + 0.6 * np.sin(q * 17 + ph[3]))
        knots = RNG.random(max(2, n // 12))
        rr = rr * (1 + 0.05 * np.sin(q * 31 + ph[4]) + sum(0.20 * np.exp(-((q - k) * n / 1.1) ** 2) for k in knots))
        self.tube(p, rr, slot, sides)
        d = norm(np.gradient(p, axis=0))
        for k in knots:
            i = min(n - 2, max(1, int(k * n)))
            a = norm(np.cross(d[i], RNG.normal(size=3)))
            self.tube([p[i], p[i] + (a + 0.35 * d[i]) * rr[i] * 1.45], np.array([0.5, 0.38]) * rr[i], slot, 8)

    def web(self, pts, across, wide=0.024, thick=0.0025, slot="GL_Web"):
        """A strap: flat webbing along points, `across` the way it is wide."""
        pts = np.asarray(pts, float)
        t = norm(np.gradient(pts, axis=0))
        across = norm(np.broadcast_to(np.asarray(across, float), pts.shape) + 0)
        across = norm(across - t * np.sum(across * t, -1, keepdims=True))
        up = np.cross(t, across)
        s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
        prof = [(-1, 0.35), (-0.92, 1), (0.92, 1), (1, 0.35), (1, -0.35), (0.92, -1), (-0.92, -1), (-1, -0.35), (-1, 0.35)]
        p = np.stack([pts + across * wide / 2 * a + up * thick / 2 * b for a, b in prof], 1)
        u = np.array([0.02, 0.05, 0.95, 0.98, 0.98, 0.95, 0.05, 0.02, 0.02])
        uv = np.stack([np.tile(u, (len(pts), 1)), np.tile((s / 0.192)[:, None], (1, len(prof)))], -1)
        self.grid(p, uv, slot, flip=True)

    def lash(self, at, axis, r, turns=6, rope=0.0035, tail=True, spread=1.0):
        """Rope wound round a joint, its end hanging."""
        axis = norm(np.asarray(axis, float))
        a = norm(np.cross(axis, V(0.3, 0.5, 0.81)))
        b = np.cross(axis, a)
        k = np.linspace(0, turns * 2 * math.pi, turns * 14)
        wob = 0.0012 * np.sin(k * 0.37 + at[0] * 9)
        pts = np.asarray(at) + (np.cos(k)[:, None] * a + np.sin(k)[:, None] * b) * (r + rope * 0.8 + wob)[:, None] + \
            axis * ((k / k[-1] - 0.5) * turns * rope * 2.05 * spread)[:, None]
        self.tube(pts, rope, "GL_Rope", 7)
        c = np.linspace(-0.6, 3.7, 14)  # a crossing turn over the top
        self.tube(np.asarray(at) + (np.cos(c)[:, None] * a + np.sin(c)[:, None] * b) * (r + rope * 2.4) +
                  axis * (np.linspace(-1, 1, 14) * turns * rope * 0.9)[:, None], rope, "GL_Rope", 7)
        if tail:
            q = np.linspace(0, 1, 9)
            long = 0.07 + 0.05 * RNG.random()
            self.tube(pts[-1] + np.stack([0.012 * np.sin(q * 5), 0.03 * q + 0.008 * np.sin(q * 7), -long * q], 1), rope * np.linspace(1, 0.7, 9), "GL_Rope", 6)

    def box(self, at, size, slot, axes=None, bevel=0.15):
        """A block with rounded edges."""
        axes = np.eye(3) if axes is None else np.asarray(axes, float)
        size = np.asarray(size, float) / 2
        k = 13
        a = np.linspace(-math.pi / 2, math.pi / 2, k)
        b = np.linspace(-math.pi, math.pi, 2 * k + 1)
        e = bevel * 2
        pw = lambda c: np.sign(c) * np.abs(c) ** e
        x = pw(np.cos(a))[:, None] * pw(np.cos(b))[None]
        y = pw(np.cos(a))[:, None] * pw(np.sin(b))[None]
        z = np.repeat(pw(np.sin(a))[:, None], len(b), 1)
        p = np.stack([x * size[0], y * size[1], z * size[2]], -1)
        tw, th = TILE.get(slot, (1, 1))
        face = np.stack([(p[..., 0] + p[..., 1]) / tw, (p[..., 2] + 0.4 * p[..., 1]) / th], -1)
        self.grid(np.asarray(at) + p @ axes, face, slot, flip=True)

    def bolt(self, at, axis, r=0.006, slot="GL_Tube"):
        axis = norm(np.asarray(axis, float))
        at = np.asarray(at, float)
        self.tube([at, at + axis * r * 0.25], r * 1.7, slot, 14)
        self.tube([at + axis * r * 0.2, at + axis * r * 1.1], r, slot, 6)
        self.tube([at + axis * r, at + axis * r * 1.7], r * 0.55, slot, 8)


def line(a, b, n=2, sag=0.0):
    t = np.linspace(0, 1, n)[:, None]
    p = np.asarray(a, float) * (1 - t) + np.asarray(b, float) * t
    p[:, 2] -= sag * np.sin(math.pi * t[:, 0])
    return p


def smooth(pts, n):
    """A soft curve through points."""
    pts = np.asarray(pts, float)
    k = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
    q = np.linspace(0, k[-1], n)
    out = np.stack([np.interp(q, k, pts[:, i]) for i in range(3)], 1)
    for _ in range(max(1, n // 6)):
        out[1:-1] = (out[:-2] + 2 * out[1:-1] + out[2:]) / 4
    return out


# ---- The cloth glider: bamboo poles, hand-woven strips, rope -----------------------------------------------------------

SAIL_SLOT = ("GL_ClothSail", "GL_ScrapSail")
POLE_SLOT = ("GL_Pole", "GL_Branch")
SCRAP = False  # the patched glider: the same build from what was at hand


def cloth_edges(t):
    a = np.abs(t)
    front = -0.86 + 1.02 * a ** 1.12
    back = 0.80 - 0.18 * a - 0.10 * np.abs(np.sin(math.pi * a * 2.0)) ** 0.8 * (1 - 0.4 * a)
    if SCRAP:  # every scrap ends where it ends
        k = (np.asarray(t, float) + 1) * 3.4
        back = back + 0.035 * np.sin(k * 2.7 + 1.0) + 0.028 * np.sin(k * 6.1) + 0.022 * np.sign(np.sin(k * 4.3 + 0.6)) - 0.05 * np.exp(-((np.asarray(t, float) - 0.37) / 0.05) ** 2)
    return front, back


def cloth_sail(q):
    nu, nv = int(112 * q) // 8 * 8 + 1, int(34 * q) + 2
    u, v = np.meshgrid(np.linspace(-1, 1, nu), np.linspace(0, 1, nv), indexing="ij")
    f, b = cloth_edges(u)
    x = 1.88 * u
    y = f + (b - f) * v
    rib = np.abs(np.sin(math.pi * np.abs(u) * 2.0))          # nought at the poles, one between them
    z = 0.52 + 0.17 * np.abs(u) ** 1.4 + np.sin(math.pi * np.clip(v, 0, 1) ** 0.75) * (0.055 + 0.10 * rib) * (1 - 0.35 * np.abs(u))
    z += 0.035 * v * rib * np.abs(u)
    # pulls that run out from where it is tied
    for ax, ay, k in ((0, 0.0, 9), (0.5, 0.0, 7), (-0.5, 0.0, 7), (0, 1.0, 9), (1.0, 0.5, 8), (-1.0, 0.5, 8), (0.5, 1.0, 7), (-0.5, 1.0, 7)):
        dx, dy = (u - ax) * 1.9, (v - ay) * 1.6
        r = np.hypot(dx, dy)
        z += 0.007 * np.exp(-r / 0.35) * np.sin(np.arctan2(dy, dx) * k + ax * 5) * np.clip(r / 0.1, 0, 1)
    if SCRAP:  # no two scraps give alike: it bags here and pulls there
        w = np.sin(math.pi * v) * rib
        z += w * (0.045 * np.sin(u * 7.3 + 1.1) * np.sin(v * 5.1 + u * 3) + 0.030 * np.sin(u * 13.7 + v * 4) + 0.016 * np.sin(u * 23 - v * 9))
        z += 0.022 * v ** 3 * np.sin(u * 19 + 2 * np.sin(u * 5)) * rib
    p = np.stack([x, y, z], -1)
    return p, np.stack([x / 3.9 + 0.5, 1 - np.clip((y - f) * 1.13, 0, 1.94) / 1.95], -1), SAIL_SLOT[SCRAP]


def on_sail(t, v, down=0.0):
    f, b = cloth_edges(np.asarray(t, float))
    p, _, _ = cloth_sail(1)
    nu, nv = p.shape[:2]
    i = np.clip(np.round((np.asarray(t) + 1) / 2 * (nu - 1)).astype(int), 0, nu - 1)
    j = np.clip(np.round(np.asarray(v) * (nv - 1)).astype(int), 0, nv - 1)
    out = p[i, j] + 0
    out[..., 2] -= down
    return out


def cloth_frame(m):
    s = np.linspace(0, 1, 22)
    pole = m.branch if SCRAP else m.tube
    for k in (-1, 1):
        p = on_sail(k * s, 0 * s, 0.012)
        p[:, 1] -= 0.004
        pole(np.concatenate([[p[0] + V(-0.05 * k, -0.045, -0.006)], p, [p[-1] + V(0.07 * k, 0.045, 0.004)]]), np.linspace(0.021, 0.011, 24), POLE_SLOT[SCRAP], 14)
        for t in (0.25, 0.5, 0.75):
            w = np.linspace(0.02, 0.985, 16)
            r = on_sail(np.full(16, k * t), w, 0.011)
            pole(r, np.linspace(0.0085, 0.005, 16), POLE_SLOT[SCRAP], 9)
            m.lash(r[0], r[3] - r[0], 0.010, 4, 0.0025, t == 0.5)
            m.lash(r[-1], r[-3] - r[-1], 0.007, 3, 0.0022, False)
        # the tip: a binding and a strip of cloth that streams
        m.lash(p[-1], p[-1] - p[-3], 0.012, 5, 0.003)
        # crosspole to the front pole
        end = on_sail(np.array([k * 0.62]), np.array([0.0]), 0.034)[0]
        pole(line(V(-0.05 * k, -0.10, 0.475), end, 8, -0.01), np.linspace(0.017, 0.013, 8), POLE_SLOT[SCRAP], 12)
        m.lash(end + V(0, 0, 0.012), V(k, 0.8, 0.1), 0.021, 6, 0.0035)
        # legs of the handle
        foot, head = V(0.345 * k, 0, 0.0), V(0.075 * k, -0.05, 0.47)
        pole(line(head + (head - foot) * 0.08, foot + (foot - head) * 0.11, 6), 0.0135, POLE_SLOT[SCRAP], 12)
        m.lash(foot, V(1, 0, 0), 0.018, 6, 0.0035)
        m.lash(foot, head - foot, 0.017, 4, 0.0035, False)
        m.lash(head, V(1, 0, 0), 0.026, 5, 0.0035)
        # the leather grips (no wrist loops: hands of every size would clip through them)
        m.tube(line(V(0.17 * k, 0, 0), V(0.315 * k, 0, 0), 8), 0.0185 + 0.0012 * np.cos(np.linspace(0, 6.28, 8)), "GL_Leather", 14)
        # stays: to the nose, the tail and the crosspole's end
        for to, sag in ((on_sail(np.array([0.0]), np.array([0.02]), 0.03)[0], 0.0), (V(0, 0.80, 0.50), 0.004), (end, 0.004), (on_sail(np.array([k * 1.0]), np.array([0.0]), 0.02)[0], 0.012)):
            m.tube(line(foot + V(0.01 * k, 0, 0.012), to, 12, sag), 0.0028, "GL_Rope", 6, False)
    pole(line(V(-0.40, 0, 0), V(0.40, 0, 0), 6), 0.0145, POLE_SLOT[SCRAP], 14)
    keel = np.array([[0, -0.97, 0.50], [0, -0.5, 0.505], [0, 0, 0.50], [0, 0.5, 0.505], [0, 0.93, 0.52]])
    pole(smooth(keel, 14), 0.0185, POLE_SLOT[SCRAP], 14)
    m.lash(V(0, -0.89, 0.508), V(0, 1, 0), 0.027, 9, 0.004)
    m.lash(V(0, -0.09, 0.49), V(0, 1, 0), 0.031, 8, 0.004)
    m.lash(V(0, 0.80, 0.512), V(0, 1, 0), 0.022, 5, 0.0035)
    if SCRAP:  # mends: a splint on the cracked front pole, a strip of cloth wound round the bar, odd cord
        a, b = on_sail(np.array([0.42, 0.56]), np.array([0.0, 0.0]), 0.016)
        side = V(0.004, -0.021, 0.004)
        m.branch(line(a + side, b + side, 6), 0.0085, "GL_Branch", 9)
        m.lash(a * 0.85 + b * 0.15, b - a, 0.026, 6, 0.003)
        m.lash(a * 0.15 + b * 0.85, b - a, 0.025, 5, 0.0035)
        a = on_sail(np.array([-0.70]), np.array([0.0]), 0.012)[0]
        m.lash(a, V(1, -0.6, 0), 0.018, 8, 0.0028)
        m.lash(V(0.02, 0, 0), V(1, 0, 0), 0.017, 9, 0.003)
        m.lash(V(0, 0.33, 0.505), V(0, 1, 0), 0.021, 7, 0.0032)
    # the hem: cloth rolled over a cord
    t = np.linspace(-1, 1, 113)
    m.tube(on_sail(t, 0 * t + 1), 0.0055, "GL_Rope", 7)


def streamers(m):
    """Strips that hang from the poles' ends."""
    for k in (-1, 1):
        a = on_sail(np.array([k * 1.0]), np.array([0.0]))[0] + V(0.05 * k, 0.04, -0.01)
        s, w = np.meshgrid(np.linspace(0, 1, 18), np.linspace(-1, 1, 4), indexing="ij")
        p = np.stack([a[0] + 0.02 * k * np.sin(s * 7) + 0 * w, a[1] + 0.42 * s, a[2] + w * 0.018 * (1 - 0.3 * s) - 0.10 * s ** 1.5 + 0.02 * np.sin(s * 9)], -1)
        if SCRAP:
            p[..., 1:] += np.stack([0.05 * s * (k > 0), -0.05 * s * s], -1)
        m.sheet(p, np.stack([0.22 + w * 0.006, 0.4 + s * 0.2], -1), SAIL_SLOT[SCRAP])


# ---- The delta glider: carbon tubes, tight sail, steel wires -----------------------------------------------------------

def delta_sail(q):
    nu, nv = int(132 * q) // 12 * 12 + 1, int(30 * q) + 2
    u, v = np.meshgrid(np.linspace(-1, 1, nu), np.linspace(0, 1, nv), indexing="ij")
    a = np.abs(u)
    f = -1.12 + 1.90 * a - 0.10 * np.sin(math.pi * a)
    b = 0.98 + 0.16 * a - 0.03 * np.abs(np.sin(math.pi * a * 5.7)) + 0.10 * np.sin(math.pi * a)
    x = 3.2 * u
    y = f + (b - f) * v
    z = 0.58 + 0.05 * a + np.sin(math.pi * v ** 0.62) * 0.125 * (1 - 0.55 * a) + 0.17 * a * a * v + 0.008 * np.abs(np.sin(math.pi * a * 5.7)) * v
    z += 0.004 * np.sin((v * 9 + a * 14)) * np.exp(-((a - 0.95) / 0.25) ** 2)
    p = np.stack([x, y, z], -1)
    return p, np.stack([x / 6.6 + 0.5, 1 - np.clip((y - f) * 1.11, 0, 2.46) / 2.475], -1), "GL_DeltaSail"


def delta_at(t, v, down=0.0):
    p, _, _ = delta_sail(1)
    i = int(round((t + 1) / 2 * (p.shape[0] - 1)))
    j = int(round(v * (p.shape[1] - 1)))
    return p[i, j] - V(0, 0, down)


def delta_frame(m):
    nose = delta_at(0, 0, 0.018)
    for k in (-1, 1):
        lead = np.array([delta_at(k * t, 0, 0.012) for t in np.linspace(0, 0.985, 22)])
        m.tube(lead, np.linspace(0.024, 0.017, 22), "GL_Carbon", 16)
        for t in (0.33, 0.66):  # sleeves where the tube comes apart
            i = int(t * 21)
            m.tube(line(lead[i] * 0.65 + lead[i - 1] * 0.35, lead[i] * 0.35 + lead[i + 1] * 0.65, 5), 0.0255, "GL_Tube", 16)
            m.bolt(lead[i] + V(0, 0, -0.024), V(0, 0, -1), 0.004)
        m.tube(line(lead[-1], lead[-1] + V(0.03 * k, 0.32, 0.05), 6), np.linspace(0.009, 0.006, 6), "GL_Carbon", 10)
        m.box(lead[-1], (0.05, 0.06, 0.045), "GL_Tube", bevel=0.3)
        cross = lead[13] + V(0, 0, -0.02)
        m.tube(line(V(0.03 * k, -0.12, 0.535), cross, 4), 0.020, "GL_Carbon", 14)
        m.box(cross, (0.06, 0.05, 0.05), "GL_Tube", bevel=0.25)
        m.bolt(cross + V(0, 0, -0.026), V(0, 0, -1), 0.006)
        foot, head = V(0.43 * k, 0.0, 0.0), V(0.06 * k, -0.06, 0.52)
        m.tube(line(head, foot, 5), 0.0125, "GL_Tube", 14, squash=1.9)
        m.box(foot, (0.052, 0.05, 0.05), "GL_Tube", bevel=0.3)
        m.bolt(foot + V(0, -0.026, 0), V(0, -1, 0), 0.006)
        m.bolt(foot + V(0, 0.026, 0), V(0, 1, 0), 0.006)
        m.tube(line(V(0.16 * k, 0, 0), V(0.35 * k, 0, 0), 9), 0.0185, "GL_Leather", 16)
        for x in (0.155, 0.355):
            m.tube(line(V(x * k - 0.004, 0, 0), V(x * k + 0.004, 0, 0), 2), 0.0205, "GL_Tube", 16)
        # wires with their eyes
        for to in (nose + V(0.02 * k, 0.05, -0.01), V(0.01 * k, 0.95, 0.53), cross + V(0, 0, -0.025), cross + V(0.01 * k, 0.02, -0.02)):
            a = foot + V(0.02 * k, 0, 0.028)
            m.tube(line(a, to, 2), 0.0019, "GL_Tube", 6, False)
            d = norm(to - a)
            m.tube(line(a + d * 0.01, a + d * 0.055, 2), 0.0042, "GL_Tube", 8)
            m.tube(line(to - d * 0.06, to - d * 0.015, 2), 0.0042, "GL_Tube", 8)
        c = np.linspace(0, 2 * math.pi, 34)
        m.web(np.stack([0.255 * k + 0 * c, 0.045 * np.sin(c) * (0.75 - 0.35 * np.cos(c)), -0.036 + 0.058 * np.cos(c)], 1), V(1, 0, 0), 0.022)
    m.tube(line(V(-0.43, 0, 0), V(0.43, 0, 0), 4), 0.0142, "GL_Tube", 16)
    m.tube(line(nose + V(0, -0.02, -0.02), V(0, 1.12, 0.60), 6), 0.0195, "GL_Tube", 16)
    m.box(nose + V(0, 0.035, -0.022), (0.16, 0.11, 0.012), "GL_Tube", bevel=0.18)
    for x, y in ((-0.05, 0.02), (0.05, 0.02), (0, -0.005), (0, 0.07)):
        m.bolt(nose + V(x, y + 0.02, -0.029), V(0, 0, -1), 0.005)
    m.box(V(0, -0.09, 0.535), (0.17, 0.09, 0.05), "GL_Tube", bevel=0.2)
    for x in (-0.06, 0.06):
        m.bolt(V(x, -0.135, 0.535), V(0, -1, 0), 0.006)
    # the hang strap, looped round the keel, and a coil of spare line
    c = np.linspace(0, 2 * math.pi, 24)
    m.web(np.stack([0.026 * np.cos(c), 0 * c + 0.06, 0.55 + 0.026 * np.sin(c)], 1), V(0, 1, 0), 0.03)
    m.web(smooth([[0, 0.06, 0.525], [0.012, 0.06, 0.40], [0.004, 0.065, 0.30], [-0.01, 0.06, 0.40], [0, 0.06, 0.525]], 20), V(0, 1, 0), 0.026)
    for i in range(4):
        m.tube(np.stack([0.03 * np.cos(c) + 0.024, 0.30 + 0.012 * i + 0 * c, 0.50 + 0.045 * np.sin(c)], 1), 0.0035, "GL_Rope", 7)
    # batten ends
    for k in range(-5, 6):
        t = k * 0.56 / 3.2
        e = delta_at(t, 1.0)
        m.tube(line(e + V(0, -0.03, 0.002), e + V(0, 0.022, 0.004), 3), 0.0065, "GL_Carbon", 8)
    # the trailing edge's cord
    m.tube(np.array([delta_at(t, 1.0) for t in np.linspace(-1, 1, 97)]), 0.003, "GL_Web", 6)


# ---- The wing canopy: two skins, cells, lines -------------------------------------------------------------------------

CELLS = 24


def wing_loop(q):
    """Round one rib, from the back edge over the top to the front and back along the belly: (chord part, height part)."""
    q = np.asarray(q, float)
    top = q < 0.49
    c = np.where(top, 1 - q / 0.49, (q - 0.49) / 0.51)
    c = np.clip(c, 0, 1)
    c2 = (1 - np.cos(c * math.pi)) / 2 * 0.65 + c * 0.35  # closer together at the front
    th = 5 * 0.175 * (0.2969 * np.sqrt(c2) - 0.1260 * c2 - 0.3516 * c2 ** 2 + 0.2843 * c2 ** 3 - 0.1036 * c2 ** 4)
    camber = 0.055 * np.sin(math.pi * c2 ** 0.8)
    return c2, np.where(top, camber + th, camber - 0.62 * th)


def wing_place(s, c, h, puff=0.0):
    """A point of the wing: s along it from -1 to 1, c front to back, h off its middle."""
    a = s * 1.02
    chord = 2.35 * np.sqrt(np.maximum(0.0, 1 - 0.80 * s * s))
    x = 3.55 * np.sin(a) / math.sin(1.02) * 0.96
    zc = 3.55 - 2.05 * (1 - np.cos(a)) / (1 - math.cos(1.02)) * 0.62
    up = np.stack([np.sin(a * 0.86), 0 * a, np.cos(a * 0.86)], -1)
    y = -0.72 + 0.20 * s * s + c * chord
    k = (h * chord + puff)[..., None]
    return np.stack([x, y, zc + 0 * y], -1) + up * k


def wing_sail(q):
    per = max(2, int(6 * q))
    nq = max(18, int(64 * q))
    s = np.linspace(-1, 1, CELLS * per + 1)
    t = np.linspace(0, 1, nq + 1)
    s2, t2 = np.meshgrid(s, t, indexing="ij")
    c, h = wing_loop(t2)
    frac = np.abs(np.sin(math.pi * (s2 + 1) / 2 * CELLS))
    top = t2 < 0.49
    bulge = 0.052 * frac ** 0.75 * np.sin(math.pi * np.clip(c, 0.02, 1)) ** 0.5 * np.where(top, 1, -0.75)
    # mouths at the front of the belly, that the air comes in by
    mouth = np.clip(1 - ((t2 - 0.525) / 0.022) ** 2, 0, 1) * np.clip((frac - 0.35) * 3, 0, 1) * (np.abs(s2) < 0.93)
    bulge = bulge + 0.085 * mouth
    wr = 0.004 * np.sin(c * 40 + 5 * np.sin(s2 * 30)) * np.exp(-frac / 0.25)
    h = h * np.clip((1 - np.abs(s2)) / 0.055, 0.0, 1) ** 0.5  # the tips are sewn shut
    p = wing_place(s2, c, h, (bulge + wr) * (np.abs(s2) < 0.999))
    return p, np.stack([(s2 + 1) / 2, 1 - t2], -1), "GL_WingCanopy"


def handles(m, risers):
    """Two grips on webbing loops, for the hands."""
    for k in (-1, 1):
        g = V(0.26 * k, 0, 0)
        m.tube(line(g + V(-0.07, 0, 0), g + V(0.07, 0, 0), 9), 0.0165 + 0.001 * np.cos(np.linspace(0, 6.28, 9)), "GL_Leather", 14)
        for e in (-1, 1):
            m.tube(line(g + V(0.066 * e, 0, 0), g + V(0.078 * e, 0, 0), 3), 0.021, "GL_Tube", 14)
        top = g + V(-0.015 * k, 0.0, 0.30)
        m.web(smooth([g + V(-0.072, 0, -0.018), g + V(-0.082, 0, 0.0), g + V(-0.070, 0, 0.09), top + V(-0.01, 0, -0.03), top], 18), V(0, 1, 0), 0.026)
        m.web(smooth([g + V(0.072, 0, -0.018), g + V(0.082, 0, 0.0), g + V(0.070, 0, 0.09), top + V(0.01, 0, -0.03), top], 18), V(0, 1, 0), 0.026)
        c = np.linspace(0, 2 * math.pi, 22)
        m.tube(np.stack([top[0] + 0.024 * np.cos(c), 0 * c, top[2] + 0.030 * np.sin(c) + 0.01], 1), 0.0048, "GL_Tube", 9, False)
        for r in risers:
            a = top + V(0, 0, 0.035)
            b = top + V(r[0] * k, r[1], r[2])
            m.web(line(a, b, 5), V(1, 0, 0) if abs(r[1]) < 0.02 else V(0.3, 1, 0), 0.022)
            c2 = np.linspace(0, 2 * math.pi, 14)
            m.tube(np.stack([b[0] + 0.010 * np.cos(c2), b[1] + 0 * c2, b[2] + 0.014 * np.sin(c2) + 0.008], 1), 0.003, "GL_Tube", 7, False)


def wing_frame(m):
    risers = [(0.03, -0.06, 0.26), (0.03, 0.0, 0.27), (0.03, 0.06, 0.26)]
    handles(m, risers)
    for k in (-1, 1):
        top = V(0.245 * k, 0, 0.30)
        for row, loop in enumerate((0.575, 0.70, 0.84)):
            base = top + V(risers[row][0] * k, risers[row][1], risers[row][2] + 0.02)
            groups = {}
            for i in range(1, CELLS // 2, 2):
                s = np.array([k * i / (CELLS / 2)])
                c, h = wing_loop(np.array([loop]))
                groups.setdefault((i - 1) // 4, []).append(wing_place(s, c, h, np.array([0.0]))[0])
            for g in groups.values():
                join = base * 0.42 + np.mean(g, 0) * 0.58
                m.tube(line(base, join, 4, 0.004), 0.0020, "GL_Rope", 5, False)
                m.tube(line(join - V(0, 0, 0.02), join + V(0, 0, 0.02), 2), 0.0036, "GL_Rope", 6)
                for e in g:
                    m.tube(line(join, e, 3, 0.004), 0.0016, "GL_Rope", 5, False)
                    m.web(line(e - V(0, 0, 0.022), e + V(0, 0, 0.02), 3), V(1, 0, 0), 0.016, 0.002)
        # the brake lines to the back edge
        hand = V(0.342 * k, 0.0, 0.012)
        for i in (3, 6, 9):
            c, h = wing_loop(np.array([0.995]))
            e = wing_place(np.array([k * i / (CELLS / 2)]), c, h, np.array([0.0]))[0]
            join = hand * 0.35 + wing_place(np.array([k * 0.5]), c, h, np.array([0.0]))[0] * 0.65
            m.tube(line(join, e, 4, 0.01), 0.0015, "GL_Rope", 5, False)
        m.tube(line(hand, join, 5, 0.01), 0.0019, "GL_Rope", 5, False)


# ---- The round parachute ----------------------------------------------------------------------------------------------

GORES = 28


def round_profile(r):
    """From the vent (0) to the skirt (1): radius and height."""
    a = 0.085 + r * 1.62
    return 2.78 * np.sin(a) ** 0.92, 3.55 + 2.02 * np.cos(a) + 0.12


def round_sail(q):
    per = max(2, int(6 * q))
    nr = max(8, int(40 * q))
    g, r = np.meshgrid(np.linspace(0, 1, GORES * per + 1), np.linspace(0, 1, nr + 1), indexing="ij")
    rad, z = round_profile(r)
    f = np.abs(np.sin(math.pi * g * GORES)) ** 0.8
    out = 0.115 * f * r ** 0.9 * (1 - 0.35 * r ** 6)
    a = g * 2 * math.pi
    rad = rad + out
    z = z + 0.05 * f * (1 - r) * r * 2 + 0.075 * f * r ** 8 + 0.012 * np.sin(a * 3) * r
    rad = rad * (1 + 0.012 * np.sin(a * 2 + 1))
    p = np.stack([rad * np.cos(a), rad * np.sin(a), z], -1)
    flat = 0.26 + r * (3.40 - 0.26)
    return p, np.stack([(flat * np.cos(a) + 3.45) / 6.9, 1 - (flat * np.sin(a) + 3.45) / 6.9], -1), "GL_RoundCanopy"


def round_frame(m):
    risers = [(0.05, -0.10, 0.30), (0.05, 0.10, 0.30)]
    handles(m, risers)
    p, _, _ = round_sail(1)
    per = (p.shape[0] - 1) // GORES
    for i in range(GORES):
        e = p[i * per, -1]
        k = 1 if e[0] > 0 or (abs(e[0]) < 1e-6 and i > GORES // 2) else -1
        r = risers[0] if e[1] < 0 else risers[1]
        base = V(0.245 * k + r[0] * k, r[1], 0.30 + r[2] + 0.02)
        m.tube(line(base + V(0.004 * (i % 7 - 3), 0, 0), e, 7, 0.02), 0.0021, "GL_Rope", 5, False)
        m.web(line(e - V(0, 0, 0.05), e + V(0, 0, 0.02), 3), V(-e[1], e[0], 0), 0.018, 0.002)
        # the lines cross the open vent
        if i < GORES // 2:
            m.tube(line(p[i * per, 0], p[i * per + GORES // 2 * per, 0], 3, -0.02), 0.0018, "GL_Rope", 5, False)


# ---- Packed up ---------------------------------------------------------------------------------------------------------

def bundle(m, length, r, slot, uv_scale, seed, lumps=0.05, end=True, sq=0.92, at=(0, 0, 0)):
    """Cloth rolled up round poles, lying along x, drawn in where it is tied."""
    rng = np.random.default_rng(seed)
    n, k = 120, 72
    s, a = np.meshgrid(np.linspace(-1, 1, n), np.linspace(0, 2 * math.pi, k + 1), indexing="ij")
    ph = rng.random(8) * 6.28
    rr = r * (1 + lumps * (np.sin(a * 3 + ph[0] + 2 * s) + 0.7 * np.sin(a * 5 + ph[1] - 5 * s) + 0.5 * np.sin(a * 9 + ph[2] + 9 * s) + 0.35 * np.sin(a * 16 + 13 * s + ph[3])))
    ties = np.array([-0.62, 0.0, 0.62])
    for t in ties:
        rr *= 1 - 0.20 * np.exp(-((s - t) / 0.045) ** 2) * (1 + 0.25 * np.sin(a * 11 + t * 9))
        rr *= 1 + 0.03 * np.exp(-((np.abs(s - t) - 0.09) / 0.05) ** 2) * np.sin(a * 13 + ph[4])
    rr *= 1 - 0.25 * np.clip((np.abs(s) - 0.93) / 0.07, 0, 1) ** 2
    x = s * length / 2
    p = np.stack([x + 0.004 * np.sin(a * 7), rr * np.cos(a), rr * np.sin(a) * sq], -1) + V(*at)
    m.grid(p, np.stack([0.02 + (s + 1) / 2 * uv_scale[0], 0.3 + a / 6.28 * uv_scale[1]], -1), slot, flip=True)
    if end:
        for e, i in ((-1, 0), (1, n - 1)):  # the roll seen from its end: a spiral
            q, a2 = np.meshgrid(np.linspace(0, 1, 26), np.linspace(0, 2 * math.pi, k + 1), indexing="ij")
            turn = np.mod(q * 5 + a2 / 6.28, 1)
            c = np.array([p[i, :, 0].mean(), *at[1:]])
            ring = c + (p[i] - c) * q[..., None]
            ring[..., 0] -= e * (0.006 + 0.012 * (1 - q) - 0.006 * np.sin(turn * math.pi)) * (q < 0.99)
            m.grid(ring, np.stack([0.02 + q * 0.03, 0.3 + a2 / 6.28 * uv_scale[1]], -1), slot, flip=e < 0)
    return ties * length / 2


def cloth_packed(m):
    z = 0.082
    ties = bundle(m, 1.06, 0.080, SAIL_SLOT[SCRAP], (0.27, 0.26), 8 if SCRAP else 3, 0.075 if SCRAP else 0.05, at=(0, 0, z))
    for i, (y, h) in enumerate(((0.0, 0.0), (0.030, 0.012), (-0.028, 0.016), (0.008, -0.034), (-0.012, 0.040))):
        e = 0.60 + 0.035 * math.sin(i * 2.4)
        (m.branch if SCRAP else m.tube)(line(V(-e, y, z + h), V(e - 0.03 * (i % 3), y, z + h), 10), np.linspace(0.0165, 0.012, 10), POLE_SLOT[SCRAP], 14)
    for i, x in enumerate(ties):
        m.lash(V(x, 0, z), V(1, 0.05 * (i - 1), 0), 0.066, 4, 0.0045, False, 1.1)
        for s in (-1, 1):  # a bow
            q = np.linspace(0, math.pi, 12)
            m.tube(np.stack([x + s * 0.045 * np.sin(q), -0.052 - 0.012 * np.sin(q), z + 0.056 + 0.018 * np.sin(q * 2)], 1), 0.0038, "GL_Rope", 7)
            m.tube(smooth([[x, -0.055, z + 0.055], [x + s * 0.02, -0.082, z + 0.02], [x + s * 0.045, -0.092, 0.008], [x + s * 0.075, -0.12, 0.005]], 14), 0.0036, "GL_Rope", 7)
    m.web(smooth([[ties[0], 0.02, z + 0.07], [-0.2, 0.05, z + 0.12], [0.2, 0.045, z + 0.12], [ties[2], 0.02, z + 0.07]], 24), V(0, 1, 0), 0.04, 0.004, "GL_Leather")


def buckle(m, at, across, up, wide=0.03):
    across, up = norm(np.asarray(across, float)), norm(np.asarray(up, float))
    along = np.cross(across, up)
    at = np.asarray(at, float) + up * 0.004
    w, h = wide / 2 + 0.005, 0.016
    pts = [at + across * w + along * h, at + across * w - along * h, at - across * w - along * h, at - across * w + along * h, at + across * w + along * h]
    m.tube(smooth(np.concatenate([line(pts[i], pts[i + 1], 6)[:-1] for i in range(4)] + [[pts[0]]]), 30), 0.0026, "GL_Tube", 8)
    m.tube(line(at + across * w, at - across * w, 2), 0.0024, "GL_Tube", 8)


def strap_round(m, x, ry, rz, z, wide=0.032, pad=0.006, y0=0.0):
    c = np.linspace(0, 2 * math.pi, 40)
    m.web(np.stack([0 * c + x, y0 + (ry + pad) * np.cos(c), z + (rz + pad) * np.sin(c)], 1), V(1, 0, 0), wide, 0.003)


def delta_packed(m):
    z = 0.098
    ties = bundle(m, 1.18, 0.098, "GL_Pack", (1.4, 0.8), 9, 0.022, True, 0.98, at=(0, 0, z))
    for i, x in enumerate(ties):
        strap_round(m, x, 0.082, 0.080, z)
        buckle(m, V(x, -0.066, z + 0.062), V(1, 0, 0), V(0, -0.72, 0.69))
        m.web(smooth([[x, -0.075, z + 0.045], [x + 0.004, -0.092, z + 0.0], [x + 0.01, -0.094, 0.03], [x + 0.02, -0.125, 0.004]], 12), V(1, 0, 0), 0.030)
    m.web(smooth([[-0.17, -0.02, z + 0.094], [-0.14, -0.03, z + 0.135], [0.14, -0.03, z + 0.135], [0.17, -0.02, z + 0.094]], 22), V(0, 1, 0), 0.036, 0.005)
    m.tube(line(V(-0.07, -0.03, z + 0.140), V(0.07, -0.03, z + 0.140), 8), 0.013, "GL_Leather", 12)
    for i in range(5):
        y, h = 0.035 * math.cos(i * 1.257), 0.035 * math.sin(i * 1.257)
        m.tube(line(V(0.54, y, z + h), V(0.625 + 0.01 * (i % 2), y, z + h), 3), 0.0165, "GL_Carbon" if i % 2 else "GL_Tube", 14)
    t = np.linspace(-0.54, 0.54, 150)  # the zip: a tape and its teeth
    m.web(np.stack([t, 0 * t + 0.058, 0 * t + z + 0.079], 1), V(0, 0.8, -0.6), 0.022, 0.003)
    for x in np.linspace(-0.53, 0.53, 110):
        m.box(V(x, 0.0595, z + 0.081), (0.0045, 0.006, 0.0035), "GL_Tube", bevel=0.3)


def pack(m, size, z, seed, squarish):
    rng = np.random.default_rng(seed)
    n = 46
    a, b = np.meshgrid(np.linspace(-math.pi / 2, math.pi / 2, n), np.linspace(-math.pi, math.pi, 2 * n + 1), indexing="ij")
    pw = lambda c, e: np.sign(c) * np.abs(c) ** e
    d = np.stack([pw(np.cos(a), squarish) * pw(np.cos(b), squarish), pw(np.cos(a), squarish) * pw(np.sin(b), squarish), pw(np.sin(a), squarish)], -1)
    ph = rng.random(6) * 6.28
    k = 1 + 0.018 * np.sin(d[..., 0] * 9 + ph[0]) * np.sin(d[..., 1] * 7 + ph[1]) + 0.012 * np.sin(d[..., 0] * 21 + d[..., 1] * 17 + ph[2]) + 0.008 * np.sin(d[..., 2] * 30 + d[..., 0] * 13)
    p = d * k[..., None] * np.asarray(size) / 2 + V(0, 0, z)
    uv = np.stack([(p[..., 0] + 0.7 * p[..., 1]) / 0.8, (p[..., 1] - 0.5 * p[..., 0] + p[..., 2] * 1.3) / 0.8], -1)
    m.grid(p, uv, "GL_Pack", flip=True)


def on_pack(size, z, squarish, d, out=0.004):
    """Where a pack's skin is in the directions d, and a little outside it."""
    d = np.asarray(d, float)
    r = np.sum(np.abs(d / (np.asarray(size) / 2)) ** (2 / squarish), -1) ** (-squarish / 2)
    return d * (r * 1.032)[..., None] + norm(d) * out + V(0, 0, z)


def belt(m, size, z, squarish, plane, off, wide):
    """A strap round a pack: across x at x = off, or level round it at a height."""
    c = np.linspace(0, 2 * math.pi, 90)
    h = np.asarray(size) / 2
    if plane == "x":
        d = np.stack([0 * c + off / h[0], np.cos(c), np.sin(c)], 1) * h
        d[:, 0] = off
    else:
        d = np.stack([np.cos(c) * h[0], np.sin(c) * h[1], 0 * c + off], 1)
    p = on_pack(size, z, squarish, d)
    p[:, 0 if plane == "x" else 2] = off if plane == "x" else z + off
    m.web(p, V(1, 0, 0) if plane == "x" else V(0, 0, 1), wide, 0.003)
    return p


def canopy_packed(m):
    z = 0.145
    pack(m, (0.56, 0.42, 0.29), z, 4, 0.55)
    # the red cloth that would not quite go in: it shows along the open zip
    s, a = np.meshgrid(np.linspace(0, 1, 60), np.linspace(-1, 1, 16), indexing="ij")
    gape = np.sin(math.pi * s) ** 0.6
    d = np.stack([-0.15 + 0.30 * s, -0.21 + 0 * s, 0.052 + a * 0.030 * gape + 0.004 * np.sin(s * 9)], -1)
    puff = (1 - a * a) * gape * (0.020 + 0.009 * np.sin(s * 46 + 2 * np.sin(s * 13) + a)) - 0.012 * (1 - gape * (1 - a ** 4))
    p = on_pack((0.56, 0.42, 0.29), z, 0.55, d, 0) + norm(d) * puff[..., None]
    m.sheet(p, np.stack([0.2 + s * 0.12, 0.72 + a * 0.02], -1), "GL_WingCanopy", 0.003)
    for e in (-1, 1):  # the zip's two sides
        q = on_pack((0.56, 0.42, 0.29), z, 0.55, d[:, 0 if e < 0 else -1] + V(0, 0, 0.006 * e), 0.002)
        m.web(q, V(0, 0, 1), 0.014, 0.003)
        for i in range(2, 58):
            m.box(q[i] - V(0, 0.002, 0.007 * e), (0.0035, 0.004, 0.005), "GL_Tube", bevel=0.3)
    for x in (-0.19, 0.19):
        p = belt(m, (0.56, 0.42, 0.29), z, 0.55, "x", x, 0.034)
        i = int(np.argmin(np.abs(p[:, 1] + 0.13) + (p[:, 2] < z)))
        buckle(m, p[i], V(1, 0, 0), norm(p[i] - V(x, 0, z)) * V(1, 0.5, 1), 0.034)
    belt(m, (0.56, 0.42, 0.29), z, 0.55, "z", -0.03, 0.034)
    for k in (-1, 1):  # shoulder straps
        m.web(smooth([[0.10 * k, 0.18, z + 0.09], [0.11 * k, 0.26, z + 0.07], [0.13 * k, 0.29, 0.06], [0.14 * k, 0.24, 0.012], [0.14 * k, 0.19, 0.05]], 26), V(1, 0, 0), 0.055, 0.010, "GL_Pack")
        m.web(smooth([[0.10 * k, 0.18, z + 0.098], [0.11 * k, 0.27, z + 0.075], [0.13 * k, 0.302, 0.06], [0.14 * k, 0.25, 0.008]], 24), V(1, 0, 0), 0.026)
    for i in range(3):
        c = np.linspace(0, 2 * math.pi, 26)
        m.tube(np.stack([-0.05 + 0.055 * np.cos(c), -0.03 + 0.045 * np.sin(c) + 0.004 * i, z + 0.158 + 0.006 * i + 0.004 * np.sin(c * 3)], 1), 0.0032, "GL_Rope", 7)


def round_packed(m):
    z = 0.12
    pack(m, (0.50, 0.38, 0.24), z, 8, 0.36)
    for k in (-1, 1):  # four flaps folded over the top
        s, t = np.meshgrid(np.linspace(-1, 1, 20), np.linspace(0, 1, 14), indexing="ij")
        w = 0.17 * (1 - 0.62 * t)
        p = np.stack([s * w, k * (0.183 - 0.160 * t), z + 0.124 + 0.006 * np.sin(t * 3.1) - 0.045 * (1 - t) ** 6], -1)
        m.sheet(p, np.stack([p[..., 0] / 0.8, p[..., 1] / 0.8 + 0.3 * k], -1), "GL_Pack", 0.006)
        p = np.stack([k * (0.240 - 0.205 * t), s * w * 0.8, z + 0.130 + 0.007 * np.sin(t * 3.1) - 0.045 * (1 - t) ** 6], -1)
        m.sheet(p[::-1] if k > 0 else p, np.stack([p[..., 0] / 0.8 + 0.4, p[..., 1] / 0.8 + 0.3 * k], -1), "GL_Pack", 0.006)
        m.web(smooth([[0.12 * k, 0.16, z + 0.10], [0.13 * k, 0.225, z + 0.07], [0.14 * k, 0.245, 0.05], [0.15 * k, 0.215, 0.008], [0.16 * k, 0.12, 0.004]], 26), V(1, 0, 0), 0.044, 0.004)
        buckle(m, V(0.13 * k, 0.232, z + 0.035), V(1, 0, 0), V(0, 1, 0.1), 0.044)
    c = np.linspace(0, 2 * math.pi, 34)  # the ripcord's ring and its cable
    at = V(0.08, -0.208, z + 0.045)
    m.tube(np.stack([at[0] + 0.034 * np.cos(c), at[1] - 0.012 + 0 * c, at[2] + 0.040 * np.sin(c)], 1), 0.0052, "GL_Tube", 10, False)
    m.tube(smooth([at + V(0, 0, 0.04), at + V(-0.02, 0.05, 0.085), V(0.05, -0.05, z + 0.142), V(0, 0, z + 0.140)], 18), 0.0026, "GL_Tube", 7)
    for x in (-0.05, 0.0, 0.05):
        m.bolt(V(x, 0.0, z + 0.137), V(0, 0, 1), 0.007)
    belt(m, (0.50, 0.38, 0.24), z, 0.36, "z", 0.0, 0.044)
    for x in (-0.17, 0.17):
        buckle(m, on_pack((0.50, 0.38, 0.24), z, 0.36, V(x, -0.19, 0), 0.006), V(0, 0, 1), V(0, -1, 0), 0.044)


KINDS = {
    "Glider_Cloth": (cloth_sail, cloth_frame, cloth_packed),
    "Glider_Patched": (cloth_sail, cloth_frame, cloth_packed),
    "Glider_Delta": (delta_sail, delta_frame, delta_packed),
    "Glider_Canopy": (wing_sail, wing_frame, canopy_packed),
    "Parachute_Round": (round_sail, round_frame, round_packed),
}


def to_blender(m, name, tex):
    import bpy
    v, uv = np.concatenate(m.v), np.concatenate(m.uv)
    me = bpy.data.meshes.new(name)
    f = np.asarray(m.f)
    me.from_pydata(v.tolist(), [], f.tolist())
    slots = sorted(set(m.slot))
    for s in slots:
        me.materials.append(material(s, tex))
    me.polygons.foreach_set("material_index", [slots.index(s) for s in m.slot])
    layer = me.uv_layers.new(name="UVMap")
    loops = np.zeros(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", loops)
    layer.data.foreach_set("uv", uv[loops].ravel().astype(np.float32))
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.validate()
    ob = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(ob)
    return ob


def material(slot, tex):
    import bpy
    if slot in bpy.data.materials:
        return bpy.data.materials[slot]
    mat = bpy.data.materials.new(slot)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    bsdf = nodes["Principled BSDF"]

    def pic(kind, colour):
        n = nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(tex, f"T_{slot}_{kind}.png"), check_existing=True)
        n.image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
        return n
    links.new(pic("BaseColor", True).outputs[0], bsdf.inputs["Base Color"])
    split = nodes.new("ShaderNodeSeparateColor")
    links.new(pic("ORM", False).outputs[0], split.inputs[0])
    links.new(split.outputs[1], bsdf.inputs["Roughness"])
    links.new(split.outputs[2], bsdf.inputs["Metallic"])
    bump = nodes.new("ShaderNodeNormalMap")
    links.new(pic("Normal", False).outputs[0], bump.inputs["Color"])
    links.new(bump.outputs[0], bsdf.inputs["Normal"])
    return mat


def build(name, part):
    global SCRAP
    SCRAP = name == "Glider_Patched"
    sail, frame, packed = KINDS[name]
    m = Mesh()
    if part == "Sail":
        p, uv, slot = sail(1)
        m.sheet(p, uv, slot)
    elif part == "Frame":
        frame(m)
        if name in ("Glider_Cloth", "Glider_Patched"):
            streamers(m)
    else:
        packed(m)
    return m


# What the game's cloth has to know of each (GlideCloth.h): how it is held, of which fabric (ClothRules.json), where its battens tie it down.
CLOTH = {
    "Glider_Cloth": ("Poled", "linen", [(t + 1) / 2 for t in (-1, -0.75, -0.5, -0.25, 0, 0.25, 0.5, 0.75, 1)]),
    "Glider_Patched": ("Poled", "linen", [(t + 1) / 2 for t in (-1, -0.75, -0.5, -0.25, 0, 0.25, 0.5, 0.75, 1)]),
    "Glider_Delta": ("Poled", "sail", [round((k * 0.56 / 3.2 + 1) / 2, 4) for k in range(-5, 6)]),
    "Glider_Canopy": ("Wing", "parachute", []),
    "Parachute_Round": ("Round", "parachute", []),
}


def grid_file(name, path):
    """The sail for the game: enough points to fold and billow, few enough to move every frame."""
    p, uv, slot = KINDS[name][0](0.5)
    with open(path, "w") as f:
        kind, fabric, battens = CLOTH[name]
        json.dump({"slot": slot, "kind": kind, "fabric": fabric, "battens": battens, "rows": p.shape[0], "columns": p.shape[1], "points": [round(float(x), 4) for x in p.ravel()],
                   "uv": [round(float(x), 4) for x in uv.ravel()]}, f, separators=(",", ":"))


if __name__ == "__main__":
    import bpy
    args = sys.argv[sys.argv.index("--") + 1:]
    tex, out = args[0], args[1]
    os.makedirs(out, exist_ok=True)
    for name in args[2:] or list(KINDS):
        RNG = np.random.default_rng(7)  # each kind comes out the same whichever others are made with it
        for part in ("Sail", "Frame", ""):
            bpy.ops.wm.read_factory_settings(use_empty=True)
            m = build(name, part)
            ob = to_blender(m, name + ("_" + part if part else ""), tex)
            path = os.path.join(out, ob.name + ".glb")
            bpy.ops.export_scene.gltf(filepath=path, export_image_format="JPEG", export_image_quality=92, export_yup=True)
            os.makedirs(os.path.join(out, ob.name), exist_ok=True)
            bpy.ops.object.select_all(action="DESELECT")
            ob.select_set(True)
            bpy.ops.export_scene.fbx(filepath=os.path.join(out, ob.name, ob.name + "_Game.fbx"), use_selection=True, object_types={"MESH"},
                                     mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False, path_mode="STRIP", use_tspace=True)
            tris = 2 * len(m.f)
            print(ob.name, tris, "triangles", round(os.path.getsize(path) / 1e6, 1), "MB", flush=True)
        grid_file(name, os.path.join(out, name + "_Sail.json"))
