#!/usr/bin/env python3
"""The shared texture sheets of the building parts ST_* (docs/design/structure-kit.md): pipes, beams, ceilings, ship skin.

  python tools/site_pieces/structure_sheets.py <out folder> [<folder the scans are kept in>]

Writes T_ST_<Sheet>_{BaseColor,Normal,ORM}.png, every sheet tiling, laid in metres by tools/site_pieces/structure.py (SHEETS
says how many metres one sheet covers). Six are Poly Haven scans (CC0) as they are; ST_Tile (an old lab's ceiling tiles) and
ST_Hull (a ship's scorched paint) are put together from scans by rule. Always the same pictures.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import atlas as T  # noqa: E402
from places import SHEETS  # noqa: E402

SCANS = {"ST_Concrete": "concrete_wall_008", "ST_Green": "green_metal_rust", "ST_Blue": "blue_metal_plate", "ST_Rust": "rusty_metal_04",
         "ST_Plate": "metal_plate_02", "ST_Stone": "rock_face_03"}


def scan(name, kind, size):
    """One map of a Poly Haven scan; `kind` as that site names it."""
    f = T.RAW / f"{name}_{kind}_{size}.jpg"
    if not f.exists():
        import json
        files = json.loads(T.get(f"https://api.polyhaven.com/files/{name}"))
        f.write_bytes(T.get(files[kind]["1k" if size <= 1024 else "2k"]["jpg"]["url"]))
    im = Image.open(f).convert("RGB")
    return np.asarray(im if im.size == (size, size) else im.resize((size, size), Image.LANCZOS), dtype=np.float32) / 255


def save(out, name, colour, normal, orm):
    for part, a in (("BaseColor", colour), ("Normal", normal), ("ORM", orm)):
        Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(out / f"T_{name}_{part}.png")


def plain(out, name):
    k = SHEETS[name][1]
    s = SCANS[name]
    save(out, name, scan(s, "Diffuse", k), scan(s, "nor_gl", k), scan(s, "arm", k))


def tiles(out):
    """2 x 2 m of pressed fibre tiles, 0.5 m each: pinholes, yellowed, brown rings where it dripped for years."""
    k = SHEETS["ST_Tile"][1]
    grain = T.stretch(scan("concrete_wall_008", "Displacement", k).mean(axis=2))
    base = T.grade(scan("concrete_wall_008", "Diffuse", k), (0.62, 0.6, 0.54), 0.75)
    rng = np.random.default_rng(7)
    holes = np.zeros((k, k), np.float32)
    v, u = np.mgrid[0:7, 0:7] - 3
    for r, n in ((1.1, 5200), (1.9, 1500), (2.8, 260)):
        dot = np.clip(r + 0.5 - np.hypot(u, v), 0, 1).astype(np.float32)
        for y, x in rng.integers(0, k, (n, 2)):
            yy, xx = np.ix_((np.arange(y - 3, y + 4)) % k, (np.arange(x - 3, x + 4)) % k)
            holes[yy, xx] = np.maximum(holes[yy, xx], dot)
    # Each tile has aged its own way.
    q = k // 4
    tone = np.kron(rng.uniform(0.84, 1.04, (4, 4)), np.ones((q, q))).astype(np.float32)
    damp = T.tiling(k, 3, 5)
    wet = T.step(damp, 0.7, 0.95)
    ring = (np.exp(-((damp - 0.72) / 0.016) ** 2) + 0.5 * np.exp(-((damp - 0.8) / 0.014) ** 2)) * (0.35 + 0.65 * T.tiling(k, 9, 4))
    mould = T.step(T.tiling(k, 70, 3), 0.55, 0.85) * T.step(damp, 0.8, 1.0)
    col = base * tone[..., None]
    col = col * (1 - 0.35 * wet[..., None] * np.array((0.45, 0.75, 1.25), np.float32))
    col = col * (1 - np.clip(ring, 0, 1)[..., None] * np.array((0.3, 0.45, 0.62), np.float32))
    col = col * (1 - 0.7 * mould[..., None]) * (1 - 0.82 * holes[..., None])
    height = grain * 0.35 - holes
    orm = np.dstack([1 - 0.6 * holes, 0.9 - 0.1 * wet, np.zeros((k, k), np.float32)])
    save(out, "ST_Tile", col, T.normal_of(height, 3.0), orm)


def hull(out):
    """2 x 2 m of a ship's outer plating: pale paint gone chalky, down to primer and rust in places, soot in long streaks."""
    k = SHEETS["ST_Hull"][1]
    old = scan("green_metal_rust", "Diffuse", k)
    deep = T.stretch(scan("green_metal_rust", "Displacement", k).mean(axis=2))
    rust = np.clip((old[..., 0] - old[..., 1]) * 6.0, 0, 1)
    luma = old.mean(axis=2, keepdims=True)
    fine = T.tiling(k, 40, 4)
    paint = np.array((0.50, 0.49, 0.44), np.float32) * (0.55 + 0.45 * luma / float(luma.mean())) * (0.88 + 0.24 * fine[..., None])
    bare = T.step(T.tiling(k, 7, 6), 0.68, 0.76) * T.step(fine, 0.3, 0.6)
    col = paint * (1 - bare[..., None]) + np.array((0.34, 0.32, 0.29), np.float32) * (0.7 + 0.6 * fine[..., None]) * bare[..., None]
    col = col * (1 - rust[..., None]) + old * rust[..., None]
    soot = T.step(0.45 * T.tiling(k, 6, 6, 1.6) + 0.55 * T.tiling(k, 26, 5, 6.0), 0.45, 0.95)
    col = col * (1 - 0.4 * soot[..., None])
    drip = T.step(T.tiling(k, 90, 3, 14.0), 0.7, 0.95)
    col = col * (1 - 0.35 * drip[..., None] * np.array((0.6, 0.9, 1.2), np.float32))
    orm = np.dstack([np.ones((k, k), np.float32), np.clip(0.55 + 0.25 * soot + 0.25 * rust - 0.12 * bare, 0, 1), np.clip(0.15 + 0.6 * bare, 0, 1) * (1 - rust)])
    save(out, "ST_Hull", col, T.normal_of(deep * 0.6 - bare * 0.25 + fine * 0.12, 9.0), orm)


if __name__ == "__main__":
    dest = Path(sys.argv[1])
    dest.mkdir(parents=True, exist_ok=True)
    if len(sys.argv) > 2:
        T.RAW = Path(sys.argv[2])
    T.RAW.mkdir(parents=True, exist_ok=True)
    for sheet in SCANS:
        plain(dest, sheet)
    tiles(dest)
    hull(dest)
