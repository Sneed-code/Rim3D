"""The skin of Marl Longnoon's head as sheets of its own (longnoon.py): the lizard-kin's colouring worked out as the game's material does it
(tools/kin/gameview.py), the scales as bumps, then what happened to this one: age, a scar with corners and a slit, blood at the neck.

    python3 tools/story/longnoon_skin.py <out> <raw kin folder> <makehuman folder>              before longnoon.py
    python3 tools/story/longnoon_skin.py <out> <raw kin folder> <makehuman folder> marks        once it has found the scar, then run it again"""
import os
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "kin"))
import eyes  # noqa: E402

out, raw, mh = sys.argv[1:4]
OPEN = 0.0      # the mouth stays shut: the file has only the kin's share of an open one, not the body's own
SIZE = 4096
# the bronze colouring (tools/kin/body.py has them all, but needs the shaping tools to load), and its iris
K = dict(base=(.225, .125, .040), spot=(.095, .048, .016), warm=(.33, .185, .052), pale=(.50, .335, .135), mark=(.070, .034, .012),
         skin=(.16, .10, .06), nose=(.10, .06, .035))
IRIS = ((.80, .50, .06), (.50, .23, .022))
Z = np.load(f"{raw}/kin_lizard_CreatorMale.npz")
ss = lambda a, b, x: (lambda q: q * q * (3 - 2 * q))(np.clip((x - a) / (b - a), 0, 1))
lin = lambda x: np.where(x < .0031308, x * 12.92, 1.055 * np.clip(x, 1e-9, None) ** (1 / 2.4) - .055)
col = lambda n: np.array(K.get(n, K["spot"]), "f4")
mix = lambda a, b, w: a + (b - a) * np.asarray(w)[..., None]


def coat(masks, t):
    c = np.ones(masks.shape[:-1] + (3,), "f4") * col("base")
    c = mix(c, col("pale"), masks[..., 2])
    c = mix(c, col("warm"), masks[..., 1])
    c = mix(c, col("spot"), ss(t - .12, t + .12, masks[..., 0]) * .85)
    return mix(c, col("mark"), masks[..., 3] * .5)


# ---- the body's faces: the base mesh less the points the builder leaves out (twelve in the mouth's back, seven at the hips)
v, vt, F, FT, g = [], [], [], [], None
for line in open(f"{mh}/base.obj"):
    p = line.split()
    if p and p[0] == "vt":
        vt.append([float(a) for a in p[1:3]])
    elif p and p[0] == "g":
        g = p[1]
    elif p and p[0] == "f" and g == "body":
        F.append([int(a.split("/")[0]) - 1 for a in p[1:]])
        FT.append([int(a.split("/")[1]) - 1 for a in p[1:]])
F, FT, vt = np.array(F), np.array(FT), np.array(vt)
at, i = np.full(13380, -1), np.arange(13380)
at[i < 4310] = i[i < 4310]
q = (i >= 4390) & (i < 10930)
at[q] = i[q] - 12
q = i >= 11010
at[q] = i[q] - 19
B = Z["body"].astype(float)
P = B.copy()
P[Z["KinHead_i"]] += Z["KinHead_d"]
P[Z["Face_jawOpen_i"]] += OPEN * Z["Face_jawOpen_d"]
P[Z["Face_eyeBlinkLeft_i"]] += .30 * Z["Face_eyeBlinkLeft_d"]     # the left one is a little late
P[Z["Face_eyeBlinkRight_i"]] += .10 * Z["Face_eyeBlinkRight_d"]
G = at[F]
keep = (G >= 0).all(1) & (B[np.maximum(G, 0)][..., 2].mean(1) > 1.45) & (np.abs(B[np.maximum(G, 0)][..., 0]).max(1) < .17)
G, T = G[keep], FT[keep]
UV = vt[T]
low, high = UV.reshape(-1, 2).min(0), UV.reshape(-1, 2).max(0)
# the head's own part of the sheet: the island that holds most of its faces above the neck
top = P[G][..., 2].mean(1) > 1.53
low, high = np.percentile(UV[top].reshape(-1, 2), 0, axis=0), np.percentile(UV[top].reshape(-1, 2), 100, axis=0)
side = float((high - low).max()) * 1.01
low = (low + high) / 2 - side / 2
inside = ((UV >= low) & (UV <= low + side)).all((1, 2))
print("sheet", low.round(3), round(side, 3), "faces left out", int((~inside).sum()))
G, UV = G[inside], (UV[inside] - low) / side
np.savez(f"{out}/skin.npz", P=P, F=G, UV=UV, open=OPEN, horn=coat(Z["horn_c"].astype("f4"), np.full(len(Z["horn_c"]), .5)) * .9)

n = SIZE
y, x = np.meshgrid((np.arange(n) + .5) / n, (np.arange(n) + .5) / n, indexing="ij")
u, w = low[0] + x * side, 1 - (low[1] + (1 - y) * side)       # pictures count from the top


def sheet(name, order=1):
    a = np.asarray(Image.open(f"{raw}/{name}"))
    h, wide = a.shape[:2]
    return np.stack([map_coordinates(a[..., k].astype("f4") / 255, [w * h - .5, u * wide - .5], order=order, mode="nearest") for k in range(a.shape[2])], -1)


own = sheet("T_KinLizardFur_CreatorMale.png")
scale = sheet("T_KinLizardScales_CreatorMale.png")
t, hi, tu = scale[..., 0], scale[..., 1], scale[..., 2]
masks = sheet("T_KinLizardCoat.png")
c = coat(masks, t)
c *= (tu / .62 * (1 + (t - .5) * (.44 - .26 * masks[..., 2])))[..., None]
bare, a = ss(.30, .70, own[..., 2]), own[..., 3]
sk = np.array(K["skin"], "f4") * 1.3
bc = mix(mix(np.zeros_like(c) + .002, col("nose"), np.clip(a * 2, 0, 1)), sk, np.clip(a * 2 - 1, 0, 1))
c = mix(c, bc, bare)
height = hi * (1 - bare) * .0011                              # metres
rough = .52 + .16 * (t - .5) + .10 * (1 - hi) + .12 * gaussian_filter(np.random.default_rng(3).normal(size=(n, n)).astype("f4"), 3) * 6
rough = np.where(bare > .5, .42, rough)
grey = c @ np.array([.30, .59, .11], "f4")
c = mix(c, np.stack([grey * 1.04, grey, grey * .93], -1), np.full(grey.shape, .24)) * .92     # no blood in it any more
if "marks" in sys.argv and os.path.exists(f"{out}/position.npy"):
    pos = np.load(f"{out}/position.npy").astype("f4")
    pos = np.stack([map_coordinates(pos[..., k], [y * pos.shape[0] - .5, x * pos.shape[1] - .5], order=1, mode="nearest") for k in range(3)], -1)
    S = np.load(f"{out}/scar.npz")
    d = pos - S["at"].astype("f4")
    X, Y, N = d @ S["along"].astype("f4"), d @ S["up"].astype("f4"), d @ S["n"].astype("f4")
    near = np.abs(N) < .03
    hh, hw = S["slit"]
    box = np.maximum(np.abs(X) / .0085, np.abs(Y) / .0160)      # a patch somebody lifted and laid back, with corners
    ring = np.exp(-(((np.maximum(np.abs(X) - .0072, np.abs(Y) - .0145)) / .0011) ** 2)) * near
    inner = ss(1.0, .85, box) * near
    height = height * (1 - .75 * inner) + ring * .0011 + inner * .00015
    for k in range(-3, 4):                                       # its stitches, long gone
        for s_ in (-1, 1):
            st = np.exp(-((Y - k * .0042) / .00045) ** 2) * np.exp(-((X - s_ * .0074) / .0021) ** 4) * near
            height += st * .0006
            ring = np.maximum(ring, st * .8)
    c = mix(c, np.array([.34, .235, .165], "f4"), np.clip(ring, 0, 1) * .72)
    c = mix(c, c * .8 + np.array([.05, .03, .02], "f4"), inner * .6)
    slit = np.exp(-(X / hw) ** 6) * np.exp(-(Y / hh) ** 8) * near
    lip = np.exp(-((np.abs(X) - hw * 1.25) / .0008) ** 2) * np.exp(-(Y / hh) ** 8) * near
    c = mix(c, np.array([.004, .002, .002], "f4"), slit)
    c = mix(c, np.array([.20, .075, .055], "f4"), lip * .7)
    height += lip * .0006 - slit * .0022
    rough = np.where(inner > .5, .46, rough)
    # blood at the cut: dried, thick at the edge, thinner drops and runs above it
    rng = np.random.default_rng(7)
    cloud = gaussian_filter(rng.normal(size=(n // 8, n // 8)), 6)
    cloud = map_coordinates(cloud / cloud.std(), [y * (n // 8), x * (n // 8)], order=1)
    fine = gaussian_filter(rng.normal(size=(n // 2, n // 2)), 3)
    fine = map_coordinates(fine / fine.std(), [y * (n // 2), x * (n // 2)], order=1)
    over = pos[..., 2] - (1.522 + .30 * (pos[..., 1] + .03))
    b = ss(.016, .0, over + .008 * cloud + .003 * fine) * (over < .06)
    b = np.maximum(b, ss(1.9, 2.3, fine + .8 * cloud) * ss(.075, .02, over) * .8)
    c = mix(c, np.array([.045, .009, .007], "f4") * (1 + .25 * np.clip(fine, -1, 1))[..., None], b * .9)
    rough = rough * (1 - b) + .50 * b
    height += b * .0002 * (1 + .5 * fine)
metre = float(S0) if (S0 := os.environ.get("SHEET_METRES")) else 0
if not metre:                                                     # how wide the sheet is on the body
    e0, e1 = P[G[:, 0]] - P[G[:, 1]], UV[:, 0] - UV[:, 1]
    metre = float(np.median(np.linalg.norm(e0, axis=1) / np.maximum(np.linalg.norm(e1, axis=1), 1e-6)))
print("the sheet is", round(metre, 3), "m wide")
gy, gx = np.gradient(gaussian_filter(height, .7), metre / n)
nn = np.stack([-gx, gy, np.ones_like(gx)], -1)
nn /= np.linalg.norm(nn, axis=-1, keepdims=True)
save = lambda a, name: Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype("u1")).save(f"{out}/{name}.png", compress_level=1)
save(lin(c), "T_LongnoonSkin_Color")
save(rough, "T_LongnoonSkin_Rough")
save(nn * .5 + .5, "T_LongnoonSkin_Normal")

# ---- the eyes, clouded a little
size, m = 1.95, 1024
U, V = np.meshgrid((np.arange(m) + .5) / m, (np.arange(m) + .5) / m)
L = U < .5
dx, dy = (U - np.where(L, .293, .707)) / (.111 * size), (V - np.where(L, .713, .297)) / (.111 * size)
le = np.where(L, .10, -.10)
q = np.stack([dx * np.cos(le) + dy * np.sin(le), dx * np.sin(le) - dy * np.cos(le)], -1)
r = np.hypot(dx, dy)
e = eyes.iris(q, *IRIS, eyes.EYES["lizard"]["pupil"])
w_ = ss(1., 1.6, r)[..., None]
w_ = np.array([.02, .013, .009]) * (1 - w_) + np.array([.13, .075, .055]) * w_
k = ss(1.02, .985, r)[..., None]
e = w_ * (1 - k) + e * k
save(lin(e * .86 + .035), "T_LongnoonEye_Color")
