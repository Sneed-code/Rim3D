"""What closes a forest's edge and covers its floor: leafy edge trees under vines, thickets, seedlings, meadow herbs."""
import math

import numpy as np

import kit
from kit import UP, polar, unit, v3
from recipes.common import GOLD, recipe
from recipes.leafy import twiggy
from recipes.trees import tree


def strand(b, r, pts, stem, sheet, leaf, gap, tint=""):
    """A leafy vine along points: single leaves left and right, hanging from their stalks."""
    pts = np.asarray(pts, float)
    b.tube(pts, np.linspace(stem, stem * 0.35, len(pts)), "bark:palm_tree_bark", 5, bump=0.1, rnd=r)
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
    s, i = gap, 0
    while s < run[-1]:
        at = np.array([np.interp(s, run, pts[:, k]) for k in range(3)])
        out = polar(i * 2.6 + r.uniform(-0.6, 0.6), r.uniform(-0.7, 0.3))
        b.leaf(sheet, 6 + r.randrange(8), at + out * leaf * 0.25, out, leaf * r.uniform(0.6, 1.2), droop=r.uniform(0.6, 1.5), fold=0.2, rows=2, cols=3, roll=r.uniform(-0.4, 0.4), tint=tint)
        s += gap * r.uniform(0.6, 1.4)
        i += 1


@recipe("EdgeTree", "young grown old dying", 3)
def edge_tree(b, r, age):
    """Light reaches the side of a forest, so trees there keep their leaves almost to the ground, and vines climb over them."""
    h, R, clear, rx, vines = {"young": (3.0, 0.035, 0.5, 1.1, 0), "grown": (7.5, 0.11, 0.9, 2.5, 9), "old": (10.5, 0.17, 1.1, 3.3, 16), "dying": (6.5, 0.10, 1.4, 2.0, 5)}[age]
    big, sick = h > 4, age == "dying"
    sheet = r.choice(("s_broad", "s_narrow", "s_hibiscus", "s_laurel"))
    tree(b, r, h, R, clear, rx, h * 0.47, "s_broaddead" if sick else sheet, 1.0 if big else 0.7, "japanese_camphor_bark" if sheet != "s_narrow" else "bark_brown_02", pads=26 if big else 9,
         points=900 if big else 200, step=0.34 if big else 0.2, wobble=0.22, lean=0.12, flat=-1.3, shell=0.35, up=0.2, thick_top=0.35, leafy=0.6 if sick else 1, near=2.4)
    for i in range(vines):  # over the crown's shoulder and down to the ground, bunched on one side as light and luck have it
        a = r.gauss(0, 1.1) + (0 if i % 4 else 3.1)
        top, out = h * r.uniform(0.55, 0.95), rx * r.uniform(0.85, 1.12)
        end = 0.02 if r.random() < 0.7 else h * r.uniform(0.1, 0.4)
        prof = lambda z: out * math.sqrt(max(0.05, 1 - ((z / h - 0.42) / 0.62) ** 2))
        pts = [polar(a + 0.12 * math.sin(f * 7 + i), 0) * prof(top + (end - top) * f) + UP * (top + (end - top) * f) for f in np.linspace(0, 1, 12)]
        strand(b, r, pts, 0.012, "s_hibiscus", 0.13, 0.085, "dying" if sick else "")


@recipe("ThicketShrub", "young grown old dying", 3)
def thicket_shrub(b, r, age):
    """A wall of leaves from the ground up."""
    n, h = {"young": (5, 0.8), "grown": (11, 1.7), "old": (16, 2.5), "dying": (9, 1.5)}[age]
    sick = age == "dying"
    twiggy(b, r, "s_broaddead" if sick else r.choice(("s_broad", "s_narrow", "s_laurel", "s_hibiscus")), n, h, 0.006 + 0.006 * h, r.random() < 0.4, 0.45 + 0.18 * h, "", 0.6, low=1, near=1 if sick else 2)


def seedling(b, r, foot, h, sheet, leaf):
    top = foot + v3(r.uniform(-0.25, 0.25) * h, r.uniform(-0.25, 0.25) * h, h)
    b.tube([foot - UP * 0.02, (foot + top) / 2 + v3(r.uniform(-1, 1), r.uniform(-1, 1), 0) * h * 0.06, top], (0.0028, 0.0022, 0.0014), "bark:bark_willow", 4)
    n = r.randrange(3, 7)
    for i in range(n):
        f = 0.45 + 0.55 * (i + 1) / n
        out = polar(i * GOLD + r.uniform(0, 0.6), r.uniform(0.0, 0.6))
        b.leaf(sheet, 6 + r.randrange(8), foot + (top - foot) * f, out, leaf * r.uniform(0.65, 1.1), droop=r.uniform(0.4, 1.1), fold=0.25, rows=3, cols=3, roll=r.uniform(-0.3, 0.3), tint="young" if r.random() < 0.15 else "")



@recipe("SeedlingCarpet", "grown old", 4)
def seedlings(b, r, age):
    """The deep forest's floor: tree seedlings and small herbs, ankle to shin high, with fallen leaves between them."""
    n, wide = (40, 0.5) if age == "grown" else (60, 0.62)
    kinds = r.sample((("s_broad", 0.10), ("s_narrow", 0.09), ("s_laurel", 0.07), ("s_hibiscus", 0.09), ("s_mangrove", 0.07)), 3)
    for i in range(n):
        sheet, leaf = r.choice(kinds)
        q = polar(i * GOLD, 0) * wide * math.sqrt((i + 0.5) / n) * r.uniform(0.7, 1.25)
        seedling(b, r, q, r.uniform(0.06, 0.26) if r.random() < 0.8 else r.uniform(0.26, 0.42), sheet, leaf)
    for _ in range(n // 3):
        q = polar(r.uniform(0, 6.28), 0) * wide * 1.15 * math.sqrt(r.random()) + UP * r.uniform(0.005, 0.02)
        b.leaf("s_broaddead", 6 + r.randrange(8), q, polar(r.uniform(0, 6.28), r.uniform(0.0, 0.2)), r.uniform(0.08, 0.15), droop=r.uniform(0.2, 0.9), fold=r.uniform(-0.2, 0.5), rows=3, cols=3)


BLADE = [("sdzxfgmh2", k) for k in (0, 1, 3, 4, 11, 12, 13)]


@recipe("MeadowHerbs", "grown old", 4)
def meadow(b, r, age):
    """Open ground in the wet tropics: blades of every length, broadleaf herbs under them, a few dry ones."""
    n, h, wide = (110, 0.26, 0.42) if age == "grown" else (150, 0.38, 0.5)
    for i in range(n):
        q = polar(i * GOLD, 0) * wide * math.sqrt((i + 0.5) / n) * r.uniform(0.75, 1.2) - UP * 0.01
        s = h * r.uniform(0.35, 1.15)
        b.leaf(*r.choice(BLADE), q, unit(polar(r.uniform(0, 6.28), r.uniform(0.7, 1.45))), s * 1.25, droop=r.uniform(0.3, 1.7), fold=0.5, rows=4, cols=3, width=0.75 + 0.2 / max(s, 0.1) * 0.1,
               tint=r.choices(("", "young", "yellow", "dead"), (0.62, 0.2, 0.1, 0.08))[0])
    for _ in range(n // 9):
        q = polar(r.uniform(0, 6.28), 0) * wide * math.sqrt(r.random())
        seedling(b, r, q, r.uniform(0.04, 0.16), r.choice(("s_laurel", "s_hibiscus", "s_mangrove")), 0.06)
