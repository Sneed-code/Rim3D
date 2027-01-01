"""The groin of the furred kin's women is bare, in the kin's own skin colour, as the men's has been from the start (docs/design/kin.md; sneed 2027-01-01).
Run in Blender after the bodies are built, before the kin-art step:

    blender -b --python tools/kin/bare_skin.py -- <CreatorFemale.fbx> <raw folder> <out folder> [kin ...]

Reads the coat's sheet <raw folder>/T_Kin<Kin>Fur_<body>.png (B how bare, A whose colour bare skin has: 1 the kin's) and writes the same sheet with that
skin bare to <out folder>. Only colour: no point of the body moves. The rule is the men's (body.py bodyfields): what the body's own size sliders move.
A woman's sliders leave the walls of the folds where they are, so what lies enclosed between bare skin is bare too."""
import os
import struct
import sys
import zlib

import numpy as np

KINS = ("panther", "wolf", "fox")       # those with fur; scales are a skin of their own
SLIDERS = ("GenitalLarge", "GenitalInnie", "LabiaThick")
FOLD = 0.012        # metres: skin no further than this from bare skin on every side lies in a fold of it
REACH = 0.12        # metres: everything bare lies this near its middle, or the rule found something else
STRETCHED = 0.12    # of the sheet: a few faces at a seam are drawn right across it, over other skin (parts_raster.py leaves them out too)
EDGE = 4            # texels the bare skin runs on past the edge of its piece of the sheet


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def nearest(points, among):
    """How far each point is from the nearest of `among`."""
    out = np.full(len(points), np.inf)
    if len(among):
        for i in range(0, len(points), 512):
            out[i:i + 512] = np.sqrt(((points[i:i + 512, None] - among[None]) ** 2).sum(2).min(1))
    return out


def bare(points, moves):
    """0 to 1 for every point of the body (metres); moves: {slider: how it moves each point}."""
    missing = [k for k in SLIDERS if k not in moves]
    if missing:
        raise SystemExit("kin: the body has no slider " + ", ".join(missing))
    out = np.zeros(len(points))
    for k in SLIDERS:
        far = np.linalg.norm(np.asarray(moves[k], dtype=np.float64), axis=1)
        out = np.maximum(out, ease(0.05, 0.25, far / max(far.max(), 1e-9)))
    seeds = points[out > 0.5]
    if not len(seeds):
        raise SystemExit("kin: no skin found that the sliders move")
    middle = np.median(seeds, 0)
    if np.linalg.norm(points[out > 0.01] - middle, axis=1).max() > REACH:
        raise SystemExit("kin: the sliders move skin far from the groin; the bare skin would be in the wrong place")
    # Grown by FOLD and shrunk by it again: only the gaps inside it stay filled.
    near = np.nonzero(np.linalg.norm(points - middle, axis=1) < REACH + 3 * FOLD)[0]
    grown = nearest(points[near], seeds) < FOLD
    kept = grown & (nearest(points[near], points[near][~grown]) > FOLD)
    out[near[kept]] = 1.0
    return out


def sheet(size, corners, values):
    """Draws triangles on the skin sheet, first row on top: corners (n, 3, 2) in UV, values (n, 3). Gives the values, 0 where nothing is, and where
    the body has skin at all."""
    out, skin = np.zeros((size, size)), np.zeros((size, size), dtype=bool)
    at = np.stack([corners[..., 0], 1 - corners[..., 1]], -1) * size
    fine = np.ptp(at, axis=1).max(1) < STRETCHED * size
    at, values = at[fine], values[fine]
    low = np.maximum(np.floor(at.min(1)).astype(int) - 1, 0)
    high = np.minimum(np.ceil(at.max(1)).astype(int) + 1, size)
    for (a, b, c), v, (x0, y0), (x1, y1) in zip(at, values, low, high):
        den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(den) < 1e-9 or x1 <= x0 or y1 <= y0:
            continue
        x, y = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
        p = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / den
        q = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / den
        r = 1 - p - q
        inside = (p >= -0.001) & (q >= -0.001) & (r >= -0.001)
        skin[y0:y1, x0:x1] |= inside
        if v.max() > 0:
            part = out[y0:y1, x0:x1]
            np.maximum(part, np.where(inside, p * v[0] + q * v[1] + r * v[2], 0), out=part)
    out = np.clip(out, 0, 1)
    for _ in range(EDGE):       # past the edge, never on to other skin
        wide = np.pad(out, 1)
        around = np.max([wide[1 + j:size + 1 + j, 1 + i:size + 1 + i] for j in (-1, 0, 1) for i in (-1, 0, 1)], 0)
        out = np.where(skin, out, around)
    return out, skin


def bared(fur, mask):
    """The coat's sheet (8 bits, RGBA, first row on top) with the mask's skin bare and in the kin's own colour. The way the hairs lie stays."""
    out = fur.copy()
    m = np.round(mask * 255).astype(np.uint8)
    out[..., 2] = np.maximum(out[..., 2], m)
    out[..., 3] = np.where(m > 0, np.maximum(out[..., 3], m), out[..., 3])
    return out


def write_png(path, image):
    """Written here and not by Blender, which may multiply colours by the fourth channel."""
    h, w = image.shape[:2]
    rows = np.zeros((h, 1 + w * 4), dtype=np.uint8)
    rows[:, 1:] = image.reshape(h, -1)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows.tobytes(), 6)) + chunk(b"IEND", b""))


def main():
    import bpy

    args = sys.argv[sys.argv.index("--") + 1:]
    source, raw, folder = (os.path.abspath(p) for p in args[:3])        # whole paths: Blender on Windows finds no picture otherwise
    base = os.path.splitext(os.path.basename(source))[0]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=source, use_anim=False)
    mesh = max((o for o in bpy.data.objects if o.type == "MESH" and ("anatomy_body" in o.name or o.name.endswith(".body"))), key=lambda o: len(o.data.vertices))
    turn = np.array(mesh.matrix_world)[:3, :3]
    blocks = mesh.data.shape_keys.key_blocks

    def points(block):
        a = np.empty(len(mesh.data.vertices) * 3, dtype=np.float32)
        block.data.foreach_get("co", a)
        return a.reshape(-1, 3).astype(np.float64) @ turn.T

    co = points(blocks[0])
    scale = 0.01 if np.ptp(co[:, 2]) > 10 else 1.0
    skin = bare(co * scale, {k: (points(blocks[k]) - co) * scale for k in SLIDERS if k in blocks})
    uv = np.empty(len(mesh.data.loops) * 2, dtype=np.float32)
    mesh.data.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2).astype(np.float64)
    mesh.data.calc_loop_triangles()
    loops = np.array([t.loops[:] for t in mesh.data.loop_triangles])
    verts = np.array([t.vertices[:] for t in mesh.data.loop_triangles])
    os.makedirs(folder, exist_ok=True)
    masks = {}
    for kin in args[3:] or KINS:
        name = f"T_Kin{kin.capitalize()}Fur_{base}.png"
        image = bpy.data.images.load(os.path.join(raw, name))
        image.colorspace_settings.name = "Non-Color"
        image.alpha_mode = "CHANNEL_PACKED"
        w, h = image.size
        a = np.empty(w * h * 4, dtype=np.float32)
        image.pixels.foreach_get(a)
        fur = np.round(a.reshape(h, w, 4)[::-1] * 255).astype(np.uint8)
        if w not in masks:
            masks[w] = sheet(w, uv[loops], skin[verts])[0]
        write_png(os.path.join(folder, name), bared(fur, masks[w]))
        print(f"kin: {name}: {(skin > 0.5).sum()} points bare, {(masks[w] > 0.5).sum()} texels", flush=True)


if __name__ == "__main__":
    main()
