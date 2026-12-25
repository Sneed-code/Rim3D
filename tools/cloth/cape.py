"""A plain cape for any preview body, to look at how capes move (docs/design/cloth.md "Capes"). It is no game item: a cape made for the game
needs nothing from here, only a mesh skinned to the trunk with "Cape", "Cloak" or "Mantle" in its name (or simply the shape of one).

    make(body) -> a part like the body's own garments; append it to body["parts"]"""
import os

import numpy as np
from PIL import Image

from body import BONES

GROUND = os.environ.get("RIM3D_GROUND", "/tmp/ph")
IX = {n: i for i, n in enumerate(BONES)}
HOLDS = [IX[n] for n in BONES if n.startswith(("spine", "clavicle")) or n == "neck_01"]


def painted(folder, colour, trim, size=2048):
    """Its picture: the scanned wool dyed, a woven border along the edges, faded and muddied at the hem."""
    os.makedirs(folder, exist_ok=True)
    wool = np.asarray(Image.open(f"{GROUND}/caban_diff_1k.jpg").convert("L").resize((size // 8, size // 8)), "f4")
    wool = np.tile(wool / wool.mean(), (8, 8))
    y, x = np.mgrid[0:size, 0:size].astype("f4") / size
    dice = np.random.default_rng(4)
    cloud = sum(np.asarray(Image.fromarray(dice.random((n, n)).astype("f4")).resize((size, size), 3)) * w for n, w in ((6, .5), (17, .3), (60, .2)))
    out = np.array(colour, "f4") * (0.55 + 0.45 * wool)[..., None] * (0.82 + 0.36 * cloud)[..., None]
    edge = np.minimum(np.minimum(x, 1 - x) * 1.7, (1 - y) * 1.25)  # metres, about
    woven = 0.78 + 0.22 * np.sign(np.sin((x * 1.7 + y * 1.25) * 420) * np.sin((x * 1.7 - y * 1.25) * 420))
    band = (edge > 0.018) & (edge < 0.05)
    out[band] = (np.array(trim, "f4") * (woven * (0.6 + 0.4 * wool) * (0.8 + 0.4 * cloud))[..., None])[band]
    out *= np.where(np.abs(edge - 0.012) < 0.0022, 0.6, 1.0)[..., None]
    mud = np.clip((y - 0.80 - 0.16 * cloud) / 0.16, 0, 1)[..., None] * 0.65
    out = out * (1 - mud) + np.array([92, 74, 55], "f4") * (0.6 + 0.4 * wool)[..., None] * mud
    Image.fromarray(np.dstack([np.clip(out, 0, 255), np.full((size, size), 255, "f4")]).astype("u1")).save(f"{folder}/Cape_diffuse.png", compress_level=1)
    Image.fromarray(np.tile(np.asarray(Image.open(f"{GROUND}/caban_nor_gl_1k.jpg").convert("RGB").resize((size // 8, size // 8))), (8, 8, 1))).save(f"{folder}/Cape_normal.png", compress_level=1)
    return folder + "/"


def make(body, long=0.80, wide=0.22, colour=(112, 26, 24), trim=(176, 128, 52), across=132, down=120, work="/tmp/cloth_people/clothes/cape"):
    """`long`: how far down it goes, of the way from the shoulders to the soles. `wide`: how much further out its hem is, metres."""
    head, skin = body["head"], body["parts"][0]
    trunk = skin["W"][:, [i for i, n in enumerate(BONES) if n.startswith(("spine", "clavicle", "upperarm", "neck", "breast"))]].sum(1) > 0.6
    worn = [p for p in body["parts"] if "/clothes/" in p.get("dir", "") and "shoes" not in p["name"]]
    v = np.concatenate([skin["v"][trunk]] + [p["v"] for p in worn])
    v = v[v[:, 2] > head[IX["spine_02"]][2]]
    shoulder, neck = head[IX["upperarm_l"]], head[IX["neck_01"]]
    k = shoulder[2] / 1.42
    axis = np.array([0.0, neck[1]])

    def over(p):
        """The top of what is worn under a place."""
        d = np.hypot(v[:, 0] - p[0], v[:, 1] - p[1])
        near = d < 0.028 * k
        return v[near, 2].max() if near.any() else -9.0

    u = np.linspace(0, 1, across)
    reach = abs(shoulder[0]) + 0.035 * k
    top = []
    slope = 26  # the rows over the shoulders
    for t0, t1 in np.radians(np.stack([-128 + 256 * u, -88 + 176 * u], 1)):  # 0 behind
        # Closed before the neck; its edges run back over the shoulders, and no part hangs before an arm.
        line = []
        for s in np.linspace(0, 1, slope):
            t = t0 + (t1 - t0) * s ** 0.8
            way = np.array([np.sin(t), np.cos(t)])
            # As far out as the shoulders at the sides, less behind and before.
            behind = v[(np.abs(v[:, 0] - axis[0]) < 0.12 * k) & (v[:, 2] < shoulder[2] + 0.02)]
            back = (behind[:, 1].max() - axis[1] + 0.02 * k) if way[1] > 0 else (axis[1] - behind[:, 1].min()) * 0.62
            r1 = 1 / np.sqrt((way[0] / reach) ** 2 + (way[1] / max(back, 0.05)) ** 2)
            at = axis + way * (0.072 * k + (r1 - 0.072 * k) * s)
            line.append([*at, over(at)])
        line = np.array(line)
        line[line[:, 2] < shoulder[2] - 0.10 * k, 2] = shoulder[2] - 0.05 * k
        line[:, 2] = np.minimum(line[:, 2], neck[2] + 0.045 * k)
        top.append(line)
    top = np.array(top)
    for _ in range(14):  # cloth spans hollows
        soft = top[:, :, 2].copy()
        soft[1:-1, 1:-1] = np.maximum(soft[1:-1, 1:-1], 0) * 0.4 + 0.15 * (soft[:-2, 1:-1] + soft[2:, 1:-1] + soft[1:-1, :-2] + soft[1:-1, 2:])
        top[:, :, 2] = np.maximum(soft, top[:, :, 2] * 0.5 + soft * 0.5)
    top[:, :, 2] += 0.014 * k
    # From the shoulders' edge it falls.
    hem = (1 - long) * shoulder[2]
    rows = []
    edge = top[:, -1]
    turn = np.radians(-88 + 176 * u)
    low = np.radians(-84 + 168 * u)
    out = np.hypot(edge[:, 0] - axis[0], edge[:, 1] - axis[1])
    for s in np.linspace(0, 1, down - slope + 1)[1:]:
        t = turn + (low - turn) * min(1.0, s / 0.22) ** 0.8
        r = np.maximum(out, 0.19 * k * min(1.0, s / 0.1)) + wide * k * s ** 0.8 + 0.020 * k * min(1, 2 * s) * np.sin(u * 2 * np.pi * 8.5 + 0.6 * np.sin(3 * s))
        rows.append(np.stack([axis[0] + r * np.sin(t), axis[1] + r * np.cos(t), edge[:, 2] * (1 - s) + hem * s], 1))
    grid = np.concatenate([top.transpose(1, 0, 2), np.array(rows)]).astype("f4")
    n = len(grid)
    # A low collar: the first rows turned up.
    collar = []
    for s in (1.0, 0.66, 0.33):
        ring = grid[0].copy()
        ring[:, :2] = axis + (ring[:, :2] - axis) * (1 + 0.20 * s)
        ring[:, 2] += 0.034 * k * np.sin(s * np.pi / 2)
        collar.append(ring)
    grid = np.concatenate([np.array(collar, "f4"), grid])
    rows_, points = len(grid), grid.reshape(-1, 3)
    j, i = np.mgrid[0:rows_ - 1, 0:across - 1]
    a = (j * across + i).ravel()
    faces = np.stack([a, a + across, a + across + 1, a + 1], 1)
    length = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(grid, axis=0), axis=2).mean(1))])
    tc = np.stack([np.tile(u, rows_), 1 - np.repeat(length / length[-1], across)], 1).astype("f4")
    # Carried by what it lies on; what hangs, by the chest.
    weights = np.zeros((len(points), len(BONES)), "f4")
    near = skin["v"][trunk]
    source = skin["W"][trunk][:, HOLDS]
    chest = HOLDS.index(IX["spine_03"])
    for at in range(0, len(points), 512):
        d = ((points[at:at + 512, None] - near[None]) ** 2).sum(2)
        best = np.argpartition(d, 12, axis=1)[:, :12]
        w = source[best].sum(1) + 1e-6
        weights[np.ix_(np.arange(at, min(at + 512, len(points))), HOLDS)] = w / w.sum(1, keepdims=True)
    hang = np.repeat(np.clip((np.arange(rows_) - 3 - slope) / 16, 0, 1), across)[:, None]
    only = np.zeros((1, len(BONES)), "f4")
    only[0, HOLDS[chest]] = 1
    weights = weights * (1 - hang) + only * hang
    return dict(name="Cape", dir=painted(work, colour, trim), v=points, W=weights.astype("f4"), f=faces, uv=faces.copy(), tc=tc, hue=None, tear=1, grid=(rows_, across), long=n)

