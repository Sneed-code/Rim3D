"""What has happened to one animal and not to the next: four kinds of marks on one sheet, T_<who>_Marks.png, one kind in each channel (white: scar at its deepest). The game shows each animal its own mix of them
(`vary.marks` in assets/animal_art.json), so one sheet makes a crowd.

  python3 tools/monsters/marks.py <who> <folder with Body.npz> [--brushes rake,cut,burn,hole] [--many 5,6,3,10] [--sheet 2048] [--seed 1] [--tall 3.0] [--slot 1]

Brushes: rake (three or four claws at once), cut (one long one, sewn), burn (a puckered patch), hole (old shots), chip (broken stone), moss (what lies on top of it), soot (what rises from below); for those two the number is how much of the body: 1 a third of it, 2 over half.
`--tall`: how high the body is, if marks should be measured by another height than its own; they are as big as on a body of three metres and shrink with it.
`--slot 1`: on the hard sheet instead of the skin, for what is mostly box or robe (HARD_MARKS in pack.py)."""
import os
import sys

import numpy as np
from PIL import Image, ImageFilter
from scipy.spatial import cKDTree

WHO, FOLDER = sys.argv[1:3]


def option(name, other):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else other


BRUSHES, MANY, N = option("--brushes", "rake,cut,burn,hole").split(","), [int(q) for q in option("--many", "7,8,4,14").split(",")], int(option("--sheet", "2048"))
R = np.random.default_rng(int(option("--seed", "1")))
d = np.load(FOLDER + "/Body.npz")
SLOT = int(option("--slot", "0"))
P, F, UV, names = d["P"].astype(np.float32), d["F"][d["slot"] == SLOT], d["UV"].astype(np.float32), [str(n) for n in d["names"]]
# Nothing on eyes, mouths and, where the skin takes the marks, on what it wears.
bare = np.array([n.startswith(("Eye", "Lid", "Tongue", "Jaw", "Lip", "Cloth", "Hang", "Hair", "Mane") if SLOT == 0 else ("Eye", "Tongue", "Teeth", "Jaw", "Lip")) for n in names])
if SLOT:
    F = F[~bare[d["I"][F[:, 0], d["W"][F[:, 0]].argmax(1)]]]
BIG = float(option("--tall", str(np.ptp(P[:, 2])))) / 3.0
normal = np.zeros_like(P)
for k in range(3):
    np.add.at(normal, F[:, k], np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]]))
normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-9)


def spread():
    """Where on the body each point of the sheet is, and which way it looks."""
    at, look, full = np.zeros((N, N, 3), np.float32), np.zeros((N, N, 3), np.float32), np.zeros((N, N), bool)
    T = UV[F] * (N, -N) + (0, N) - 0.5
    low, high = np.maximum(np.floor(T.min(1)).astype(int), 0), np.minimum(np.ceil(T.max(1)).astype(int), N - 1)
    for f, t, (x0, y0), (x1, y1) in zip(F, T, low, high):
        a, b, c = t
        area = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(area) < 1e-9 or x1 < x0 or y1 < y0:
            continue
        x, y = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
        v = ((x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])) / area
        w = ((b[0] - a[0]) * (y - a[1]) - (x - a[0]) * (b[1] - a[1])) / area
        on = (v > -0.02) & (w > -0.02) & (v + w < 1.02)
        if on.any():
            x, y, v, w = x[on], y[on], v[on, None], w[on, None]
            at[y, x] = P[f[0]] * (1 - v - w) + P[f[1]] * v + P[f[2]] * w
            look[y, x] = normal[f[0]] * (1 - v - w) + normal[f[1]] * v + normal[f[2]] * w
            full[y, x] = True
    return at, look, full


AT, LOOK, FULL = spread()
where = np.argwhere(FULL)
X, L = AT[FULL], LOOK[FULL]
TREE = cKDTree(X)
skin = np.unique(F)
skin = skin[~bare[d["I"][skin, d["W"][skin].argmax(1)]] & (np.linalg.norm(normal[skin], axis=1) > 0.5)]
used = []


def noise(p, size, seed):
    """Soft lumps, -1 to 1, `size` metres across."""
    q = np.random.default_rng(seed)
    k = q.normal(size=(18, 3)) * 4.2 / size / np.sqrt(3)
    return (np.sin(p @ k.T.astype(np.float32) + q.random(18).astype(np.float32) * 6.3)).mean(1) * 2.6


def spot(apart):
    """A place on it where nothing is yet."""
    for _ in range(200):
        i = skin[R.integers(len(skin))]
        if all(np.linalg.norm(P[i] - u) > apart * BIG for u in used):
            break
    used.append(P[i])
    return P[i], normal[i]


def along(p, n, way, long, bend):
    """A line over the skin from p, as points on it."""
    out, step = [], 0.012 * BIG
    way = way - n * (way @ n)
    for _ in range(int(long / step)):
        out.append(p)
        way = way / max(np.linalg.norm(way), 1e-9) + np.cross(n, way) * bend * step
        i = TREE.query(p + way / np.linalg.norm(way) * step)[1]
        p, n = X[i], L[i] / max(np.linalg.norm(L[i]), 1e-9)
        way = way - n * (way @ n)
    return np.array(out)


def line(sheet, pts, n, wide, deep=1.0, rough=0.35):
    """One furrow: deepest in the middle, thin at its ends, never a ruler's line."""
    if len(pts) < 2:
        return
    near = np.unique(np.concatenate([np.asarray(q, int) for q in TREE.query_ball_point(pts, wide * 2.2)]))
    if not len(near):
        return
    far, k = cKDTree(pts).query(X[near])
    t = k / (len(pts) - 1)
    w = wide * np.clip(np.minimum(t, 1 - t) * 5, 0.12, 1) * (1 + rough * noise(X[near], 0.05 * BIG, int(R.integers(1 << 30))))
    v = np.clip(1.15 - far / np.maximum(w, 1e-5), 0, 1) * deep * (L[near] @ n > -0.2)
    sheet[near] = np.maximum(sheet[near], v * v * (3 - 2 * v))


def turned(n):
    a = np.cross(n, R.normal(size=3))
    return a / np.linalg.norm(a)


def rake(s, p, n):
    way = turned(n)
    side, long, bend = np.cross(n, way), R.uniform(0.28, 0.6) * BIG, R.uniform(-1.5, 1.5) / BIG
    for k in range(int(R.integers(3, 5))):
        i = TREE.query(p + side * (k * 0.085 + R.uniform(-0.008, 0.008)) * BIG + way * R.uniform(-0.05, 0.05) * BIG)[1]
        line(s, along(X[i], L[i], way, long * (1 - 0.14 * abs(k - 1.3)), bend), n, R.uniform(0.016, 0.027) * BIG)


def cut(s, p, n):
    pts = along(p, n, turned(n), R.uniform(0.22, 0.5) * BIG, R.uniform(-3, 3) / BIG)
    line(s, pts, n, 0.018 * BIG)
    if R.random() < 0.65:                                        # somebody sewed it, badly
        for q in range(4, len(pts) - 4, int(R.integers(3, 5))):
            over = np.cross(n, pts[q + 1] - pts[q - 1])
            over = over / max(np.linalg.norm(over), 1e-9) * R.uniform(0.028, 0.042) * BIG + (pts[q + 1] - pts[q]) * R.uniform(-1, 1)
            line(s, np.linspace(pts[q] - over, pts[q] + over, 9), n, 0.009 * BIG, 0.8, 0.2)


def patch(s, p, n, wide, inside):
    near = np.asarray(TREE.query_ball_point(p, wide * 1.7), int)
    q = X[near]
    far = np.linalg.norm(q - p, axis=1) / wide * (1 + 0.45 * noise(q, wide * 0.7, int(R.integers(1 << 30))))
    v = np.clip((1.05 - far) / 0.22, 0, 1) * (L[near] @ n > -0.1) * inside(q, far)
    s[near] = np.maximum(s[near], v)


def burn(s, p, n):
    a, b = R.integers(1 << 30, size=2)
    patch(s, p, n, R.uniform(0.16, 0.30) * BIG, lambda q, far: np.clip(0.42 + 0.5 * np.abs(noise(q, 0.045 * BIG, int(a))) + 0.3 * noise(q, 0.018 * BIG, int(b)), 0.12, 1))


def hole(s, p, n):
    for _ in range(int(R.integers(1, 5))):
        i = TREE.query(p + turned(n) * R.uniform(0, 0.16) * BIG)[1]
        patch(s, X[i], L[i], R.uniform(0.024, 0.036) * BIG, lambda q, far: np.clip(0.45 + 0.55 * (np.abs(far - 0.25) < 0.35), 0, 1))


def chip(s, p, n):
    a = int(R.integers(1 << 30))
    patch(s, p, n, R.uniform(0.05, 0.16) * BIG, lambda q, far: np.clip(0.8 + 0.4 * np.round(noise(q, 0.05 * BIG, a) * 2) / 2, 0.3, 1))


def cover(s, way, part, seed):
    v = L @ np.asarray(way, np.float32) * 0.9 + 0.55 * noise(X, 0.35 * BIG, seed) + 0.35 * noise(X, 0.07 * BIG, seed + 1)
    s[:] = np.maximum(s, np.clip((v - part) / 0.35, 0, 1) * np.clip(0.7 + 0.4 * noise(X, 0.02 * BIG, seed + 2), 0.2, 1))


sheets = []
for brush, many in zip(BRUSHES, MANY):
    s = np.zeros(len(X), np.float32)
    if brush in ("moss", "soot"):
        cover(s, (0, 0, 1) if brush == "moss" else (0, 0, -1), 0.45 - 0.25 * (many - 1), int(R.integers(1 << 30)))
    else:
        used.clear()
        for _ in range(many):
            globals()[brush](s, *spot({"rake": 0.6, "cut": 0.5, "burn": 0.8, "hole": 0.35, "chip": 0.25}[brush]))
    full = np.zeros((N, N), np.float32)
    full[FULL] = s
    im = Image.fromarray((full * 255).astype(np.uint8))
    for _ in range(4):                                           # past the edge of the painted islands, or a seam shows
        wide = im.filter(ImageFilter.MaxFilter(3))
        im = Image.composite(im, wide, Image.fromarray((FULL * 255).astype(np.uint8)))
    sheets.append(im)
    print(f"{brush}: {many}, on {100 * (s > 0.2).mean():.1f}% of the skin")
while len(sheets) < 4:
    sheets.append(Image.new("L", (N, N)))
Image.merge("RGBA", sheets).save(os.path.join(FOLDER, f"T_{WHO}_Marks.png"))
