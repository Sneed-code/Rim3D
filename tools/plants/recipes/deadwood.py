"""Snags, fallen logs, stumps, fungi, lichen, hanging vines and loose roots."""
import math

import numpy as np

import kit
from kit import UP, Builder, polar, trunk_path, unit, v3
from recipes.common import GOLD, recipe, rosette

MOSSY = ("bark_brown_02m", "japanese_camphor_barkm", "bark_platanusm", "eucalyptus_barkm")
ROTTEN = "bark:ue4gfiuga"
SEEDLING = [("olzl62", 0), ("olzl62", 1)]


def splinters(b, r, at, d, R, bark):
    """Where a trunk snapped."""
    u = unit(np.cross(d, v3(0.2, 1, 0.3)))
    w = np.cross(d, u)
    for i in range(16):
        q = at + (u * math.cos(i * 0.41) + w * math.sin(i * 0.41)) * R * r.uniform(0.35, 0.9)
        L = R * r.uniform(0.5, 2.2)
        b.tube([q - d * R * 0.6, q + d * L * 0.5, q + d * L], (R * 0.26, R * 0.15, 0.004), bark, 5)


# Middles of the clean cap tops on the mushroom scan, in texture space.
CAPS = [(0.18, 0.86), (0.47, 0.88), (0.79, 0.86), (0.16, 0.30), (0.45, 0.25), (0.78, 0.55)]


def shelf(b, r, at, out, s):
    """One bracket fungus, growing toward out."""
    side, c, n = np.cross(UP, out), np.array(r.choice(CAPS)), 9
    top, uv = [], []
    for f in np.linspace(0, 1, 4):
        a = [(j / (n - 1) - 0.5) * math.pi * 1.05 for j in range(n)]
        w = [f * (1 + 0.06 * math.sin(j * 2.3)) for j in range(n)]
        top.append([at + (out * math.cos(t) + side * math.sin(t) * 1.25) * q * s + UP * s * (0.24 - 0.22 * f * f) for t, q in zip(a, w)])
        uv.append([c + np.array([math.sin(t), math.cos(t)]) * 0.10 * f for t in a])
    top, uv = np.array(top), np.array(uv)
    b.grid(top, uv, "bark:pdvv2")
    under = np.array([[at - UP * s * 0.12 + (p - at) * 0.1 for p in top[-1]], [p - UP * s * 0.05 for p in top[-1]], list(top[-1])])
    b.grid(under[::-1], uv[[1, 2, 3]][::-1], "bark:pdvv2")


def ring(b, c, d, r0, r1, mat, n=20):
    """The sawn or rotten face of a log's end."""
    u = unit(np.cross(d, v3(0.13, 0.2, 1)))
    w = np.cross(d, u)
    a, rr = np.linspace(0, 2 * math.pi, n + 1), (r0, (r0 + r1) / 2, r1)
    b.grid(np.array([[c + (u * math.cos(t) + w * math.sin(t)) * q for t in a] for q in rr]),
           np.array([[(0.5 + math.cos(t) * q / 1.5, 0.5 + math.sin(t) * q / 1.5) for t in a] for q in rr]), mat)


@recipe("Snag", "dead", 4)
def snag(b, r, age):
    h, R, bark = r.uniform(5, 13), r.uniform(0.22, 0.5), "bark:" + r.choice(MOSSY)
    path = trunk_path(r, h, 0.08, 14)
    b.tube(path, R * (1 + 0.5 * np.exp(-np.clip(path[:, 2], 0, 99) / 0.6)) * np.linspace(1, 0.72, 14), bark, 18, 1.4, bump=0.07, rnd=r)
    splinters(b, r, path[-1], UP, R * 0.72, bark)
    for _ in range(r.randrange(3, 8)):
        q, d, L = path[r.randrange(5, 13)], polar(r.uniform(0, 6.28), r.uniform(0.0, 0.8)), r.uniform(0.4, 2.2)
        b.tube([q, q + d * L * 0.5, q + d * L + UP * 0.12 * L], (R * 0.3, R * 0.2, R * 0.08), bark, 8, bump=0.06, rnd=r)
    for _ in range(9):
        z, out = r.uniform(0.5, h * 0.6), polar(r.uniform(0, 6.28), 0)
        shelf(b, r, v3(*(np.interp(z, path[:, 2], path[:, k]) for k in (0, 1)), z) + out * R * 0.86, out, r.uniform(0.07, 0.2))


@recipe("FallenLog", "dead", 5)
def fallen_log(b, r, age):
    L, R, bark, n = r.uniform(3.5, 8), r.uniform(0.22, 0.48), "bark:" + r.choice(MOSSY), 14
    path = np.array([v3(x, 0.12 * math.sin(x * 0.7), R * 0.72 + 0.05 * math.sin(x)) for x in np.linspace(-L / 2, L / 2, n)])
    rad = R * np.linspace(1.1, 0.72, n)
    b.tube(path, rad, bark, 20, 1.4, bump=0.08, rnd=r)
    hollow = r.random() < 0.6
    if hollow:  # an inner wall you can look into
        b.tube(path[::-1], rad[::-1] * -0.76, ROTTEN, 16, 1.2)
    for e, o in ((0, v3(-1, 0, 0)), (n - 1, v3(1, 0, 0))):
        ring(b, path[e], o, rad[e] * 0.74 if hollow else 0.0, rad[e] * 1.02, ROTTEN)
        if not hollow:
            splinters(b, r, path[e], o, rad[e] * 0.9, ROTTEN)
    for _ in range(r.randrange(1, 4)):
        q, d, l = path[r.randrange(2, n - 2)], unit(v3(r.uniform(-0.6, 0.6), r.choice((-1, 1)), r.uniform(0.1, 1))), r.uniform(0.4, 1.2)
        b.tube([q, q + d * l * 0.6, q + d * l], (R * 0.34, R * 0.25, R * 0.16), bark, 9, bump=0.08, rnd=r)
    for _ in range(12):
        x, s = r.uniform(-L / 2, L / 2), r.choice((-1, 1))
        shelf(b, r, v3(x, s * R * 0.80, r.uniform(0.6, 1.2) * R * 0.8), v3(0, s, 0), r.uniform(0.05, 0.14))
    for _ in range(9):  # ferns and seedlings feed on it
        rosette(b, r, v3(r.uniform(-L / 2, L / 2), r.uniform(-0.1, 0.1), R * 1.5), 7, SEEDLING if r.random() < 0.7 else [("rbtpo", 1), ("rbtpo", 2)], r.uniform(0.15, 0.38), 0.05, (0.2, 1.3),
                droop=1.0, rows=6, pet_r=0.003, always=False)


@recipe("RootPlateStump", "dead", 2)
def root_plate(b, r, age):
    """A blown-over giant's foot: jagged hollow stump and a skirt of torn roots."""
    R, n = 0.62, 26
    a = np.linspace(0, 2 * math.pi, n + 1)
    jag = [0.55 + 0.5 * abs(math.sin(i * 1.3 + 0.4)) + r.uniform(-0.12, 0.35) for i in range(n)]
    jag.append(jag[0])
    outer, inner, uv = [], [], []
    for f in np.linspace(0, 1, 7):
        rr = R * (1 + 0.7 * math.exp(-f * 4)) * (1 + 0.09 * np.sin(5 * a) + 0.05 * np.sin(11 * a + 1))
        outer.append([v3(math.cos(t) * q, math.sin(t) * q, -0.15 + f * (j + 0.25)) for t, q, j in zip(a, rr, jag)])
        inner.append([v3(math.cos(t) * R * 0.74, math.sin(t) * R * 0.74, -0.1 + f * (j + 0.2)) for t, j in zip(a, jag)])
        uv.append([(t / 6.2832 * 3, f * 0.8) for t in a])
    outer, inner, uv = np.array(outer), np.array(inner), np.array(uv)
    b.grid(outer, uv, "bark:bark_brown_02m")
    b.grid(inner[:, ::-1], uv[:, ::-1], ROTTEN)
    b.grid(np.array([outer[-1], inner[-1]]), uv[[6, 5]], ROTTEN)
    for i in range(17):
        L, p, d, pts = r.uniform(0.8, 1.7), polar(i * GOLD, 0) * R + UP * r.uniform(0.0, 0.3), polar(i * GOLD, r.uniform(-0.1, 0.5)), []
        for _ in range(9):
            pts.append(p.copy())
            p = p + d * L / 8
            d = unit(d + v3(r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 0.5)) * 0.3)
        b.tube(pts, np.linspace(0.12, 0.012, 9), "bark:tfhjaejum", 8, bump=0.1, rnd=r)
    for _ in range(6):
        rosette(b, r, polar(r.uniform(0, 6.28), 0) * R * 0.8 + UP * 0.8, 7, SEEDLING, 0.4, 0.04, (0.1, 1.3), droop=1, rows=6, pet_r=0.003, always=False)


@recipe("BracketFungi", "grown old", 3, "TrunkSide")
def brackets(b, r, age):
    for i in range(5 if age == "grown" else 11):
        x, turn = r.uniform(-0.13, 0.13), r.uniform(-0.3, 0.3)
        shelf(b, r, v3(x, -x * x * 1.5 - 0.02, i * 0.055 + r.uniform(-0.02, 0.02)), polar(math.pi / 2 + turn, 0), r.uniform(0.06, 0.13) * (1 if age == "grown" else 1.5))


@recipe("BeardLichen", "grown old", 2, "TrunkSide")
def lichen(b, r, age):
    for _ in range(14 if age == "grown" else 28):
        if r.random() < 0.4:
            b.leaf("rifshnp2", r.randrange(6), v3(r.uniform(-0.2, 0.2), 0.02, r.uniform(-0.1, 0.5)), v3(r.uniform(-1, 1), 0.5, 0.2), r.uniform(0.08, 0.2), droop=0.4, rows=3, facing=v3(0, 1, 0))
        else:
            b.leaf("shkckqo", r.choice((15, 22, 30, 35, 43)), v3(r.uniform(-0.25, 0.25), 0.03, r.uniform(0, 0.6)), v3(r.uniform(-0.2, 0.2), 0.15, -1), r.uniform(0.25, 0.65), droop=0.0, rows=3,
                   tint="lichen", facing=v3(0, 1, 0))


# ---------------------------------------------------------------- vines and roots that hang: origin at the top

@recipe("LianaHang", "grown old", 3, "CanopyHang")
def liana_hang(b, r, age):
    L = r.uniform(4, 7) if age == "grown" else r.uniform(8, 14)
    for k in range(1 if age == "grown" else 3):
        a, ph = r.uniform(0, 6.28), r.uniform(0, 6.28)
        pts = [v3(math.cos(ph + f * 9) * 0.07 + math.cos(a) * 0.3 * f, math.sin(ph + f * 9) * 0.07 + math.sin(a) * 0.3 * f, -L * f) for f in np.linspace(0, 1, 20)]
        b.tube(pts, np.linspace(0.04, 0.022, 20) * (0.6 if k else 1), "bark:palm_tree_bark", 8, uv_m=0.5, bump=0.18, rnd=r)
        for q in pts[3:]:
            if r.random() < 0.55:
                b.leaf(r.choice(("tf3payh", "tf3oz3h")), 1, q, polar(r.uniform(0, 6.28), -0.6), r.uniform(0.3, 0.55), droop=0.7, rows=4, facing=polar(r.uniform(0, 6.28), 0.6))


@recipe("LianaLoop", "grown old", 2, "CanopyHang")
def liana_loop(b, r, age):
    """A swag between two boughs: ends at the origin's height, 3.6 m apart along X."""
    for k in range(1 if age == "grown" else 3):
        w, sag = 1.8 * r.uniform(0.9, 1.1), r.uniform(1.4, 2.4)
        pts = [v3(x * w, 0.12 * math.sin(x * 5 + k) + 0.1 * k, -sag * (1 - x * x) + 0.05 * math.sin(x * 9)) for x in np.linspace(-1, 1, 22)]
        b.tube(pts, (0.045, 0.03, 0.022)[k] * (1 + 0.15 * np.sin(np.arange(22) * 1.3)), "bark:palm_tree_bark" if k else "bark:tfhjaejum", 9, uv_m=0.5, bump=0.16, rnd=r)
        for q in pts[2:20]:
            if r.random() < 0.45:
                b.leaf("tf3payh", r.choice((1, 5)), q, polar(r.uniform(0, 6.28), -0.9), r.uniform(0.25, 0.5), droop=0.5, rows=4, facing=polar(r.uniform(0, 6.28), 0.6))


@recipe("VineCurtain", "young grown old dying dead", 3, "CanopyHang")
def curtain(b, r, age):
    """Leafy vines pouring off a branch, a rock face or an old wall."""
    n, L, w = {"young": (5, 0.9, 0.35), "grown": (11, 2.4, 0.8), "old": (20, 4.2, 1.3), "dying": (10, 2.4, 0.8), "dead": (9, 2.2, 0.8)}[age]
    kinds = r.choice(([("tf2p30l", 0), ("tf3qwcl", 0)], [("tf3oz3h", 1), ("tf3payh", 1)], [("tfynwbh", 12), ("tfynwbh", 13), ("tfynwbh", 24)]))
    for i in range(n):
        x, y, l = r.uniform(-w, w), r.uniform(-0.12, 0.12), L * r.uniform(0.45, 1.05)
        pts = [v3(x + 0.05 * math.sin(f * 6 + i), y + 0.05 * math.cos(f * 7 + i), 0.05 - l * f) for f in np.linspace(0, 1, 9)]
        b.tube(pts, np.linspace(0.009, 0.004, 9), "bark:palm_tree_bark", 5)
        m = max(2, int(l / 0.28))
        for j in range(m):
            a = r.uniform(0, 6.28)
            b.leaf(*r.choice(kinds), pts[min(8, int((j + 0.5) / m * 9))], polar(a, 0) * 0.55 - UP, r.uniform(0.35, 0.6), droop=0.3, rows=4, facing=polar(a, 0.5),
                   tint=age if age in ("dying", "dead", "young") else "")


@recipe("HangingRoots", "grown", 3, "CanopyHang")
def hanging_roots(b, r, age):
    for i in range(16):
        x, y, l = r.uniform(-0.6, 0.6), r.uniform(-0.2, 0.2), r.uniform(1.0, 4.5)
        b.tube([v3(x + 0.04 * math.sin(f * 8 + i), y + 0.04 * math.cos(f * 6 + i), -l * f) for f in np.linspace(0, 1, 9)], np.linspace(0.014, 0.003, 9) * r.uniform(0.6, 1.3), "bark:tfhjaeju", 5)


@recipe("ButtressFlange", "grown", 3, "TrunkBase")
def flange(b, r, age):
    """
    Surface roots: they leave the trunk knee high as a narrow ridge, snake off, fork and sink into the ground. Hung on trunks of
    any thickness, so the thick end starts well inside the bark; a tall plank root here stood off thin trunks like a shark's fin.
    """
    bark = ("japanese_camphor_barkm", "bark_brown_02m", "bark_platanusm")[r.randrange(3)]

    def root(start, turn, L, high, wide, sway, forks):
        q, pts, a = np.array(start, float), [], turn
        steps = 16
        for i in range(steps + 1):
            f = i / steps
            pts.append(q * v3(1, 1, 0) + UP * (high * (1 - f) ** 2.4 - 0.05 * f ** 2 + 0.02 * math.sin(f * 14 + turn) * (1 - f)))
            a += r.uniform(-sway, sway)
            q = q + polar(a, 0) * (L / steps)
        thick = [wide * (1 - i / steps) ** 0.8 + 0.012 for i in range(steps + 1)]
        # Two and three tubes over each other make the ridge: high and narrow at the trunk, round further out.
        b.tube(pts, thick, "bark:" + bark, 9, uv_m=0.8, bump=0.16, rnd=r)
        b.tube([p - UP * min(0.5 * w, 0.1) for p, w in zip(pts[:12], thick)], [w * 1.25 for w in thick[:12]], "bark:" + bark, 9, uv_m=0.8, bump=0.16, rnd=r)
        for _ in range(forks):
            i = r.randrange(4, 11)
            side = r.choice((-1, 1))
            root(pts[i], turn + side * r.uniform(0.5, 0.9), L * (1 - i / steps) * r.uniform(0.7, 1.0), pts[i][2], thick[i] * 0.72, sway, 0)

    for _ in range(r.randrange(1, 3)):
        root((r.uniform(-0.05, 0.05), -0.28, 0), math.pi / 2 + r.uniform(-0.25, 0.25), r.uniform(1.6, 2.8), r.uniform(0.16, 0.34), r.uniform(0.08, 0.13), 0.16, r.randrange(1, 4))


@recipe("MangroveArch", "grown", 3, "TrunkBase")
def arch(b, r, age):
    for _ in range(r.randrange(2, 5)):
        z, L, a = r.uniform(0.9, 1.5), r.uniform(0.9, 1.5), r.uniform(-0.6, 0.6) + math.pi / 2
        pts = [polar(a, 0) * L * t ** 0.75 + UP * (z * (1 - t ** 2.1) + 0.15 * z * math.sin(math.pi * t) - 0.18 * t ** 6) for t in np.linspace(0, 1, 13)]
        b.tube(pts, np.linspace(0.05, 0.032, 13), "bark:bark_willowm", 9, uv_m=0.6, bump=0.07, rnd=r)


@recipe("BreathingRoots", "grown old", 3)
def pegs(b, r, age):
    n, wide = (16, 0.30) if age == "grown" else (46, 0.7)
    for i in range(n):
        q, h = polar(i * GOLD, 0) * (0.05 + wide * math.sqrt(r.random())), r.uniform(0.1, 0.36)
        w = v3(r.uniform(-1, 1), r.uniform(-1, 1), 0) * 0.03
        b.tube([q - UP * 0.05, q + UP * h * 0.5 + w, q + UP * h + w], (0.011, 0.009, 0.004), "bark:bark_willowm", 6, uv_m=0.3, bump=0.12, rnd=r)
