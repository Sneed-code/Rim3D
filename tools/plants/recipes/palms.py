"""Palms and tree ferns, with real leaflets along every frond."""
import math
import random

import numpy as np

import kit
from kit import UP, polar, spin, trunk_path, unit, v3
from recipes.common import GOLD, recipe, rosette

LEAFLETS = [("sdjbtvh2", k) for k in range(27)]
LEAFLETS_OLD = [("sdjcqfh2", k) for k in (2, 4, 6, 8, 9, 14, 16, 17, 18, 19, 20)]
LEAFLETS_DEAD = [("sdjdz0h2", k) for k in (0, 1, 7, 8, 9, 12, 13)] + [("sdvdbbuh2", k) for k in (7, 8, 9, 10)]


def frond(b, r, foot, d, L, leaflet, pairs, droop, state="", vee=0.45, limp=0.5, stalk=0.15, thick=0.02, forward=0.75):
    """A feather frond: a bending rib with real leaflets down both sides. Far away it becomes one scanned frond."""
    d, p, n = unit(np.asarray(d, float)), np.asarray(foot, float).copy(), 12
    path, dirs = [p.copy()], [d]
    for i in range(n):
        p = p + d * L / n
        ax = np.cross(d, UP)
        ax = unit(ax) if np.linalg.norm(ax) > 0.05 else v3(1, 0, 0)
        d = unit(spin(d, ax, -droop / n * (0.5 + i / n)))
        path.append(p.copy())
        dirs.append(d)
    path, dirs = np.array(path), np.array(dirs)
    rib = ("sdjg0jh2", 0) if state != "dead" else ("sdvdbbuh2", 4)
    rr = random.Random(r.random())
    if b.lod.n < 3:
        b.tube(path, np.linspace(thick, thick * 0.18, n + 1), "leaf:" + rib[0], 6, piece=rib)
    if b.lod.n >= 2:
        lay = [int(round(x)) for x in np.linspace(int(stalk * n), n, 6 if b.lod.n == 2 else 4)]
        q, e = kit.ATLAS.piece("rkqjj", 0), np.linspace(0, 1, len(lay))
        pts, uv = [], []
        for j, i in enumerate(lay):
            side = unit(np.cross(dirs[i], UP))
            up = np.cross(side, dirs[i])
            w, k = leaflet * 0.85 * math.sin(math.pi * (0.12 + 0.80 * e[j])) ** 0.6, min(23, int(e[j] * 24))
            pts.append([path[i] + side * w * s + up * w * abs(s) * vee * (1 if state != "dead" else -1.6) for s in (-1, 0, 1)])
            uv.append([np.array(q["base"]) + np.array(q["axis"]) * q["len"] * e[j] + np.array(q["side"]) * s for s in (q["lo"][k], 0, q["hi"][k])])
        b.grid(np.array(pts), np.array(uv), "leaf:rkqjj" + (":" + state if state else ""))
        return
    pool = LEAFLETS_DEAD if state == "dead" else LEAFLETS_OLD if state == "dying" else LEAFLETS
    for i in range(pairs):
        f = stalk + (1 - stalk) * (i + 0.5) / pairs
        j = min(n - 1, int(f * n))
        q, t = path[j] + (path[j + 1] - path[j]) * (f * n - j), dirs[j]
        side = unit(np.cross(t, UP))
        up = np.cross(side, t)
        ln = leaflet * math.sin(math.pi * (0.10 + 0.82 * (f - stalk) / (1 - stalk))) ** 0.55
        for s in (-1, 1):
            skip, lift = rr.random() < 0.25, rr.uniform(0.7, 1.3)
            if state == "dead" and skip:
                continue
            dd = unit(side * s + t * (forward + 0.9 * f * f) + up * (vee * lift if state != "dead" else -lift))
            b.leaf(*rr.choice(pool), q, dd, ln * rr.uniform(0.9, 1.08), droop=limp * rr.uniform(0.7, 1.4), fold=0.35, rows=4, tint=state, facing=up)


def palm(b, r, h, R, n, L, leaflet, pairs, droop, el=(-0.35, 1.35), bark="palm_bark", dead=0, dying=0, foot=1.35, curve=0.0, shaft=0.0, wobble=0.012, **kw):
    path = trunk_path(r, h, wobble, 18)
    z = np.clip(path[:, 2] / h, 0, 1)
    if curve:  # coconuts lean out, then turn up to the light
        a = r.uniform(0, 6.28)
        path[:, :2] += np.array([[math.cos(a), math.sin(a)]]) * (curve * h * np.sin(z * math.pi * 0.5) ** 1.5)[:, None]
    b.tube(path, R * (1 + (foot - 1) * np.exp(-z * h / 0.55)) * (1 - 0.28 * z), "bark:" + bark, 14, uv_m=0.9, bump=0.025, rnd=r)
    top, turn = path[-1], r.uniform(0, 6.28)
    if shaft:  # the smooth green sleeve some palms wear under the fronds
        b.tube([top - UP * 0.1, top + UP * shaft * 0.5, top + UP * shaft], (R * 0.85, R * 0.8, R * 0.4), "leaf:sdjg0jh2", 12, piece=("sdjg0jh2", 2))
        top = top + UP * shaft * 0.85
    for i in range(dead):
        frond(b, r, top - UP * 0.15, polar(turn + i * GOLD + 1, r.uniform(-1.35, -0.85)), L * r.uniform(0.7, 0.95), leaflet, int(pairs * 0.7), 0.5, "dead", **kw)
    for i in range(n):
        f = i / max(1, n - 1)
        frond(b, r, top, polar(turn + i * GOLD, el[0] + (el[1] - el[0]) * f ** 0.8), L * (0.85 + 0.25 * math.sin(math.pi * min(1, f + 0.2))) * r.uniform(0.92, 1.06), leaflet,
              pairs, droop * r.uniform(0.8, 1.25), "dying" if i < dying else "", **kw)


@recipe("CoconutPalm", "young grown old dying dead", 2)
def coconut(b, r, age):
    if age == "dead":
        return palm(b, r, 9, 0.17, 0, 3, 0.7, 40, 1, curve=0.2, dead=3, foot=2)
    h, n, L, dead, dying = {"young": (0.5, 9, 2.4, 0, 1), "grown": (9.5, 21, 4.4, 2, 1), "old": (16, 19, 4.2, 4, 3), "dying": (12, 8, 3.8, 7, 5)}[age]
    palm(b, r, h, 0.17, n, L, 0.85, 52, 1.35, el=(0.5, 1.4) if age == "young" else (-0.5, 1.35), curve=0.22 if h > 3 else 0, foot=2.1, dead=dead, dying=dying, limp=0.9, thick=0.035, wobble=0.03)


@recipe("FeatherPalm", "young grown old dead", 2)
def feather_palm(b, r, age):
    """Slim and very tall, the kind that stands over the canopy."""
    if age == "dead":
        return palm(b, r, 11, 0.13, 0, 2.6, 0.6, 34, 1, dead=2)
    h, n, L = {"young": (1.4, 7, 1.9), "grown": (13, 13, 3.0), "old": (21, 13, 3.1)}[age]
    palm(b, r, h, 0.06 + 0.005 * h, n, L, 0.72, 40, 1.1, el=(-0.1, 1.4), shaft=0.35 + 0.04 * h, bark="palm_tree_bark", dead=1 if h > 5 else 0, vee=0.3, limp=0.8, thick=0.026)


@recipe("OilPalm", "young grown old", 1)
def oil_palm(b, r, age):
    h, n, L, dead = {"young": (0.25, 14, 2.6, 0), "grown": (4.0, 30, 4.3, 5), "old": (9.0, 32, 4.4, 8)}[age]
    palm(b, r, h, 0.27, n, L, 0.75, 54, 1.25, el=(-0.55, 1.4), dead=dead, dying=3 if h > 1 else 0, limp=0.7, thick=0.04, vee=0.7)
    for i in range(int(h * 16) if h > 1 else 0):  # broken-off frond bases up the trunk
        a = i * GOLD
        f = polar(a, 0) * 0.23 + UP * (0.2 + i / 16)
        b.tube([f, f + polar(a, 0.9) * 0.16, f + polar(a, 1.1) * 0.3], (0.05, 0.035, 0.018), "bark:palm_tree_bark", 5)


@recipe("NipaPalm", "young grown old dying", 1)
def nipa(b, r, age):
    """Trunkless mangrove palm: huge fronds straight out of the mud."""
    n, L, gone = {"young": (6, 2.0, 0), "grown": (12, 5.0, 0), "old": (17, 6.2, 0.12), "dying": (10, 4.6, 0.6)}[age]
    turn = r.uniform(0, 6.28)
    for i in range(n):
        f, a = i / (n - 1), turn + i * GOLD
        frond(b, r, polar(a, 0) * 0.35 * (1 - f) - UP * 0.1, polar(a, 0.95 + 0.5 * f), L * r.uniform(0.8, 1.05), 0.95 * L / 5.5, 46, 0.55, "dead" if f < gone else "",
              vee=0.35, limp=0.45, thick=0.05, stalk=0.2)


@recipe("Rattan", "young grown old", 2)
def rattan(b, r, age):
    """A climbing palm: whippy canes that arch out of the undergrowth."""
    n, h = {"young": (2, 1.3), "grown": (4, 4.0), "old": (6, 7.0)}[age]
    for _ in range(n):
        a = r.uniform(0, 6.28)
        d, p, path, hh = polar(a, 1.35), polar(a, 0) * 0.15 - UP * 0.1, [], h * r.uniform(0.6, 1.05)
        for i in range(12):
            path.append(p.copy())
            p = p + d * hh / 11
            d = unit(d + polar(a + r.uniform(-1, 1), 0) * 0.09 - UP * 0.012 * i)
        b.tube(path, np.linspace(0.018, 0.009, 12), "leaf:sdjg0jh2", 7, piece=("sdjg0jh2", 1))
        for i in range(2, 12):
            for _ in range(1 if i < 6 else 2):
                frond(b, r, path[i], polar(r.uniform(0, 6.28), r.uniform(0.1, 0.8)), r.uniform(0.9, 1.35) * (0.7 + 0.05 * h), 0.30, 16, 1.0, vee=0.15, thick=0.007)


FANS = [("semhdjrh2", 0), ("semhfc3h2", 0), ("qgrhh2", 0)]
FANS_DEAD = [("sdbej0h2", 0), ("qgwk32", 0), ("qgwk72", 0), ("khcix2", 0), ("khchy2", 0), ("qfahu2", 0)]


def along(path, z):
    return np.array([np.interp(z, path[:, 2], path[:, k]) for k in range(3)])


@recipe("FountainFanPalm", "young grown old dying dead", 2)
def fan_palm(b, r, age):
    h, n, L, skirt = {"young": (0.2, 9, 0.75, 0), "grown": (6.5, 24, 1.15, 14), "old": (12, 26, 1.2, 34), "dying": (8, 9, 1.0, 26), "dead": (7, 0, 1.0, 12)}[age]
    path = trunk_path(r, h, 0.02, 14, lean=0.03)
    b.tube(path, np.linspace(0.19, 0.14, 14) if h > 1 else 0.08, "bark:palm_tree_bark", 14, bump=0.03, rnd=r)
    turn = r.uniform(0, 6.28)
    for i in range(skirt):  # last years' leaves hang down round the trunk
        z = h - 0.1 - r.random() ** 1.5 * (0.6 + skirt * 0.045)
        b.leaf(*r.choice(FANS_DEAD), along(path, z), polar(turn + i * GOLD, r.uniform(-1.3, -0.6)), L * r.uniform(0.7, 0.95), droop=0.5, fold=0.5,
               petiole=0.5, rows=5, always=b.lod.n < 2)
    if n:
        rosette(b, r, path[-1], n, FANS, L, L * 1.05, (-0.35, 1.4), droop=0.8, fold=0.35, rows=6, pet_r=0.014, size_new=0.7, sag=0.35, always=b.lod.n < 2)


TFERN = [("pjah72", k) for k in range(4)] + [("pjaho2", k) for k in (0, 1, 3, 4)]


@recipe("TreeFern", "young grown old dying dead", 2)
def tree_fern(b, r, age):
    h, n, L, dead = {"young": (0.25, 9, 1.1, 0), "grown": (2.6, 19, 1.9, 7), "old": (5.0, 22, 2.1, 14), "dying": (3.4, 8, 1.5, 15), "dead": (3.2, 0, 1.2, 8)}[age]
    path, R = trunk_path(r, h, 0.03, 12, lean=0.08), 0.07 + 0.012 * h
    b.tube(path, R * (1 + 1.1 * np.exp(-np.clip(path[:, 2], 0, 9) / 0.35)), "bark:palm_tree_bark", 14, uv_m=0.5, bump=0.14, rnd=r)
    top, turn = path[-1], r.uniform(0, 6.28)
    for i in range(int(h * 34)):  # stubs of old stalks
        q, a = along(path, r.uniform(0.2, max(0.21, h))), r.uniform(0, 6.28)
        if b.lod.n == 0:
            b.tube([q + polar(a, 0) * R * 0.8, q + polar(a, 0.7) * (R + 0.09)], (0.016, 0.007), "bark:palm_tree_bark", 4)
    for i in range(dead):
        b.leaf(*r.choice(TFERN), top - UP * 0.08, polar(turn + i * GOLD, r.uniform(-1.25, -0.5)), L * r.uniform(0.6, 0.95), droop=0.8, fold=0.5, rows=7, tint="dead",
               petiole=0.15, pet_r=0.011, always=b.lod.n < 2)
    for i in range(n):
        f = i / max(1, n - 1)
        b.leaf(*r.choice(TFERN), top, polar(turn + i * GOLD, 0.12 + 1.05 * f), L * r.uniform(0.85, 1.1) * (1 - 0.3 * f), droop=r.uniform(1.0, 1.5), fold=0.18, rows=11,
               petiole=0.22, pet_r=0.014, tint="young" if f > 0.85 else "", always=b.lod.n < 2, sag=0.1)
    for i in range(3 if n else 0):  # curled new fronds
        p, d, pts = top.copy(), polar(turn + i * 2.1, 1.35), []
        axis = unit(np.cross(d, UP))
        for j in range(12):
            pts.append(p.copy())
            p = p + d * (0.055 if j < 6 else 0.03)
            if j > 5:
                d = spin(d, axis, -0.75)
        b.tube(pts, np.linspace(0.013, 0.006, 12), "bark:palm_tree_bark", 6)
