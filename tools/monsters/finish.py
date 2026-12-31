"""The last touch on a body's painted sheets (docs/design/monster-making.md "Floating ones"): what the bake missed is filled from around it (a light
tooth lies further from the sculpted one than the bake looks, which leaves black slots), every iris gets a dark rim and the shade of its lid, spit is
clear rather than white, an eyeball is round enough to turn under its lids, and the shadow map knows that a wet dome doesn't shade the eye under it.

  python3 tools/monsters/finish.py <who> <folder with Shape.npz, Body.npz and T_*.png> <out folder> [sheet ...]     sheets like Skin_BaseColor, bog_Hard_BaseColor"""
import glob
import os
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy.spatial import cKDTree

WHO, FOLDER, OUT, *ONLY = sys.argv[1:]
Image.MAX_IMAGE_PIXELS = None
LEAST = 0.2                                                # light left in the deepest fold of the shadow map: it is seen when it moves
IRIS = 34.0                                                # degrees from the middle of the eye to the edge of its iris, measured on the sheet
z = np.load(f"{FOLDER}/Body.npz")
EYED = "eye_at" in z and len(z["eye_at"]) > 0              # eyes with nothing said of them were painted as they should be
P, UV, F, SLOT = z["P"], z["UV"], z["F"], z["slot"]


def drawn(faces, side, values=None):
    """Which spots of the sheet these triangles cover, or a number for each corner spread over them."""
    im = Image.new("L", (side, side), 0)
    pen = ImageDraw.Draw(im)
    uv = (UV[faces] * (1, -1) + (0, 1)) * side
    for i, q in enumerate(uv):
        pen.polygon([tuple(c) for c in q], fill=255 if values is None else int(values[i]))
    return np.asarray(im)


def spread(faces, side, values):
    """A number for each point of the body, smoothly over the sheet: float map, nan elsewhere."""
    out = np.full((side, side), np.nan, np.float32)
    uv = (UV[faces] * (1, -1) + (0, 1)) * side - 0.5
    for q, v in zip(uv, values[faces]):
        x0, y0 = np.floor(q.min(0)).astype(int) - 1
        x1, y1 = np.ceil(q.max(0)).astype(int) + 2
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, side), min(y1, side)
        a, b, c = q
        d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(d) < 1e-9:
            continue
        X, Y = np.meshgrid(np.arange(x0, x1), np.arange(y0, y1))
        u = ((b[1] - c[1]) * (X - c[0]) + (c[0] - b[0]) * (Y - c[1])) / d
        w = ((c[1] - a[1]) * (X - c[0]) + (a[0] - c[0]) * (Y - c[1])) / d
        near = 1.5 / max(np.sqrt(abs(d)), 1.0)
        inside = (u > -near) & (w > -near) & (u + w < 1 + near)
        part = out[y0:y1, x0:x1]
        part[inside] = (u * v[0] + w * v[1] + (1 - u - w) * v[2])[inside]
    return out


def fill(a, known):
    """Everything unknown from what is known around it, near things first."""
    if a.shape[0] <= 4 or known.all():
        return np.where(known[..., None], a, 0)
    h = a.shape[0] // 2
    k = known.astype(np.float32)
    many = k.reshape(h, 2, h, 2).sum((1, 3))
    small = (a * k[..., None]).reshape(h, 2, h, 2, -1).sum((1, 3)) / np.maximum(many, 1)[..., None]
    small = fill(small, many > 0)
    big = np.asarray([np.asarray(Image.fromarray(small[..., c]).resize((2 * h, 2 * h), Image.BILINEAR)) for c in range(a.shape[2])]).transpose(1, 2, 0)
    return np.where(known[..., None], a, big)


def eyes(side):
    """Degrees from the middle of its look and how far under the upper lid, for every spot of an eyeball."""
    away, up = np.full((side, side), np.nan, np.float32), np.full((side, side), np.nan, np.float32)
    faces = F[SLOT == 1]
    for at, way, size in zip(z["eye_at"], z["eye_look"], z["eye_size"]):
        d = P - at
        far = np.linalg.norm(d, axis=1)
        mine = faces[(far[faces] < 1.12 * size).all(1)]
        way = way / np.linalg.norm(way)
        cos = d @ way / np.maximum(far, 1e-6)
        high = np.array((0, 0, 1.0)) - way * way[2]
        a = spread(mine, side, np.degrees(np.arccos(np.clip(cos, -1, 1))))
        u = spread(mine, side, d @ (high / np.linalg.norm(high)) / size)
        away, up = np.where(np.isnan(a), away, a), np.where(np.isnan(u), up, u)
    return away, up


def step(x, a, b):
    x = np.clip((x - a) / (b - a), 0, 1)
    return x * x * (3 - 2 * x)


def round_eyes():
    """The light body's eyeballs without the bulge of their wet dome, a touch smaller than their socket: then a lid slides over them wherever they look (lids.py)."""
    q = P.copy()
    hard = np.unique(F[SLOT == 1])
    for at, size in zip(z["eye_at"], z["eye_size"]):
        d = P[hard] - at
        r = np.linalg.norm(d, axis=1)
        on = (r < 1.12 * size) & (r > 0.9 * size)
        q[hard[on]] = at + d[on] / r[on, None] * (size * (0.985 + 0.15 * np.maximum(r[on] / size - 1, 0)) - 0.0025)[:, None]
    np.savez_compressed(f"{OUT}/Body.npz", **{k: z[k] if k != "P" else q.astype(np.float32) for k in z.files})


sheets = [os.path.basename(f)[len(WHO) + 3:-4] for f in sorted(glob.glob(f"{FOLDER}/T_{WHO}_*.png"))]
os.makedirs(OUT, exist_ok=True)
if EYED:
    round_eyes()
missed = {}
for tag, slot in (("Skin", 0), ("Hard", 1)):
    faces = F[SLOT == slot]
    raw = np.asarray(Image.open(f"{FOLDER}/T_{WHO}_{tag}_Rough.png").convert("L"))
    on = drawn(faces, raw.shape[0]) > 0
    lost = on & (raw < 4)                                  # nothing is as smooth as that
    grown = np.asarray(Image.fromarray(lost).convert("L").resize(raw.shape, 0))
    from scipy.ndimage import binary_dilation
    missed[tag] = binary_dilation(grown > 0, iterations=3)
    print(tag, f"missed {lost.sum() / on.sum():.2%} of its sheet", flush=True)
    away = None
    for sheet in sheets:
        if not sheet.endswith(tag + "_" + sheet.split("_")[-1]) or ONLY and sheet not in ONLY:
            continue
        what = sheet.split("_")[-1]
        a = np.asarray(Image.open(f"{FOLDER}/T_{WHO}_{sheet}.png").convert("RGB"))
        side = a.shape[0]
        gone = missed[tag] if side == raw.shape[0] else np.asarray(Image.fromarray(missed[tag]).convert("L").resize((side, side), Image.BOX)) > 0
        good = ~gone & (on if side == raw.shape[0] else np.asarray(Image.fromarray(on).convert("L").resize((side, side), Image.BOX)) > 250)
        full = fill(a.astype(np.float32), good)
        a = np.where(gone[..., None], full, a).astype(np.float32)
        if what == "AO":
            a = 255 * LEAST + (1 - LEAST) * a
        if slot == 1 and EYED:
            away, up = eyes(side)
            eye = ~np.isnan(away)
            if what == "BaseColor":
                rim = np.exp(-((away - IRIS) / 2.0) ** 2)
                shade = (1 - 0.72 * np.nan_to_num(rim)) * (1 - 0.45 * step(np.nan_to_num(up), 0.12, 0.62)) * (1 - 0.35 * step(np.nan_to_num(away), 48, 78))
                a = np.where(eye[..., None], a * shade[..., None], a)
                shape = np.load(f"{FOLDER}/Shape.npz")
                if "H_spit_P" in shape:
                    wet = cKDTree(shape["H_spit_P"]).query(P)[0] < 0.0012
                    a = np.where((drawn(faces[wet[faces].all(1)], side) > 0)[..., None], np.array((118, 92, 78), np.float32), a)
            elif what == "AO":
                a = np.where(eye[..., None], 255 * (1 - 0.65 * step(np.nan_to_num(away), 42, 80))[..., None], a)
        if what == "Normal":
            n = a / 127.5 - 1
            a = (n / np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-6) + 1) * 127.5
        Image.fromarray(np.clip(a, 0, 255).round().astype(np.uint8)).save(f"{OUT}/T_{WHO}_{sheet}.png", compress_level=3)
        print("finished", sheet, flush=True)
