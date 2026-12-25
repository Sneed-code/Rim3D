"""Photographs the district's real walls for the far city: rows of houses made by the game's own rules (district --walls), each wall
finish once, seen square on and without light. far_kit.py builds the far houses that wear the pictures.

    build/district --walls 6650 --out walls.json
    python3 -I wall_sheet.py --walls walls.json --out DIR [--work DIR]

Makes T_WallSheet_diff, _orm, _nor (4096 x 4096, 53 pixels to the metre). A row is 76.8 x 9.6 m: ground floor and two storeys of
24 m frame house, 15 m market house, 12 m walk-up, 12 m free side, 12 m back; row k from the top is finish k, all rows alike.
ORM: shade, roughness, and in blue where there is window glass. Writes data/city/wall_cells.json: which bays
stand out and which lie back. The pictures hold scans, so they stay out of Git (README.md, "Into the game")."""
import argparse
import glob
import json
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE, ROWS, WIDE, HIGH = 4096, 8, 76.8, 9.6
CELLS = os.path.join(HERE, "../../../data/city/wall_cells.json")
GLASS = ("LITWIN", "LITPANE", "PANE", "SR_Glass")


def photograph(a, row):
    import bpy
    sys.path.insert(0, HERE)
    import materials
    import render
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    materials.build_all(0.0, 0.0)
    lib = render.Library()
    store = bpy.data.collections.new("pieces")
    group = render.instancer()
    d = json.load(open(a.walls))
    y0 = 60.0 * row
    for name, rows in sorted(d["pieces"].items()):
        keep = [r for r in rows if abs(r[1] - y0 - 6) < 25]
        piece = lib.get(name) if keep and not name.startswith("P_") else None
        if piece:
            render.place(name, keep, piece, group, (0, y0), scene, store)
    if d.get("cables"):
        render.cables({"cables": [c for c in d["cables"] if abs(c[1] - y0 - 6) < 25]}, (0, y0), scene)
    for m in bpy.data.materials:
        m.pass_index = 1 if m.name.split(".")[0].startswith(GLASS) else 0
    w = scene.world = bpy.data.worlds.new("w")
    w.color = (1, 1, 1)
    render.camera_and_engine(scene, (WIDE / 2, -30, HIGH / 2), (WIDE / 2, 0, HIGH / 2), 40, 12, SIZE, SIZE // ROWS)
    cam = scene.camera.data
    cam.type, cam.ortho_scale, cam.clip_start, cam.clip_end = "ORTHO", WIDE, .1, 60
    scene.cycles.use_adaptive_sampling = False
    scene.cycles.use_denoising = False
    vl = scene.view_layers[0]
    vl.use_pass_diffuse_color = vl.use_pass_normal = vl.use_pass_ambient_occlusion = vl.use_pass_material_index = vl.use_pass_glossy_color = True
    w.light_settings.distance = 1.6
    if a.only:
        scene.render.use_border, scene.render.use_crop_to_border = True, False
        scene.render.border_min_x, scene.render.border_max_x = a.only[0] / WIDE, a.only[1] / WIDE
    scene.render.filepath = os.path.join(a.work, "row%d%s.exr" % (row, "_%g_%g" % tuple(a.only) if a.only else ""))
    bpy.ops.render.render(write_still=True)
    print("ROW", row, "missing", sorted(lib.missing), flush=True)


def passes(path):
    import OpenEXR
    out = {}
    for p in OpenEXR.File(path).parts:
        for name, c in p.channels.items():
            out[(p.name().split(".")[-1] + "." + name).lower()] = c.pixels
    return out


def pick(p, word):
    k = [k for k in p if word in k or k.endswith("." + word)]
    if not k:
        raise SystemExit("no pass %s in %s" % (word, sorted(p)))
    v = p[k[0]]
    return np.asarray(v, dtype=np.float32)


def put_together(a):
    from PIL import Image, ImageFilter
    diff, orm, nor = [], [], []
    for row in range(ROWS):
        p = passes(os.path.join(a.work, "row%d.exr" % row))
        for later in sorted(glob.glob(os.path.join(a.work, "row%d_*.exr" % row))):  # stretches taken again (--only)
            x0, x1 = (int(float(x) / WIDE * SIZE) for x in later[:-4].split("_")[-2:])
            for k, v in passes(later).items():
                p[k] = np.array(p[k])
                p[k][:, x0:x1] = v[:, x0:x1]
        col, ao, n = pick(p, "diffuse color")[..., :3], pick(p, "ambient occlusion"), np.stack([pick(p, "normal.viewlayer.normal." + c) for c in "xyz"], -1)
        ao = ao[..., 0] if ao.ndim == 3 else ao
        glass = pick(p, "material index")
        glass = (glass[..., 0] if glass.ndim == 3 else glass) > .5
        z = pick(p, "depth")
        z = z[..., 0] if z.ndim == 3 else z
        ao = np.clip(ao, 0, 1)
        col = np.where(glass[..., None], col * .5 + .006, col) * (.22 + .78 * ao[..., None])
        srgb = np.clip(np.where(col <= .0031308, col * 12.92, 1.055 * np.maximum(col, 1e-6) ** (1 / 2.4) - .055), 0, 1)
        diff.append(srgb)
        orm.append(np.stack([ao, np.where(glass, .12, .82), glass.astype(np.float32)], -1))
        l = np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-4)
        n = n / l
        nor.append(np.clip(np.stack([n[..., 0], n[..., 2], np.maximum(-n[..., 1], .15)], -1) * .5 + .5, 0, 1))
        if row == 0 and a.name == "WallSheet":
            out = 30.0 - z  # metres in front of the wall
            px = SIZE / WIDE
            cells = []
            for lo in (3.6, 6.6):
                for b in range(25):
                    part = lambda x0, x1, z0, z1: out[int((HIGH - lo - z1) * px):int((HIGH - lo - z0) * px), int((b * 3 + x0) * px):int((b * 3 + x1) * px)]
                    rail, back = float(np.percentile(part(.5, 2.5, .8, 1.1), 80)), float(np.median(part(.4, 2.6, 1.3, 2.4)))
                    cells.append(["balcony", round(rail, 2)] if rail > .6 else ["loggia", round(-back, 2)] if back < -.8 else ["flat", 0])
            with open(CELLS, "w") as f:
                json.dump({"about": "Made by tools/citygen/district/wall_sheet.py: what each 3 m bay of the wall sheet is, first floor then second.", "cells": [cells[:25], cells[25:]]}, f)
                f.write("\n")
    for name, parts in (("diff", diff), ("orm", orm), ("nor", nor)):
        im = Image.fromarray((np.concatenate(parts) * 255 + .5).astype(np.uint8))
        im.save(os.path.join(a.out, "T_%s_%s.jpg" % (a.name, name)), quality=90, subsampling=0)
        print(name, im.size)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--walls", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--work", default="/tmp/wall_sheet")
    ap.add_argument("--row", type=int)
    ap.add_argument("--only", type=lambda t: [float(x) for x in t.split(",")], help="x0,x1 in metres: photograph a row's stretch again")
    ap.add_argument("--join", action="store_true", help="only put the photographed rows together again")
    ap.add_argument("--wide", type=float, default=WIDE, help="metres across the picture; a row is an eighth of that high")
    ap.add_argument("--name", default="WallSheet", help="the picture's name; only WallSheet also writes the table of bays")
    a = ap.parse_args()
    globals().update(WIDE=a.wide, HIGH=a.wide / ROWS)
    os.makedirs(a.work, exist_ok=True)
    os.makedirs(a.out, exist_ok=True)
    if a.row is not None:
        return photograph(a, a.row)
    if not a.join:
        for row in range(ROWS):  # each in its own process: Blender does not give its memory back
            subprocess.run([sys.executable, "-I", os.path.abspath(__file__), "--walls", a.walls, "--out", a.out, "--work", a.work, "--wide", str(a.wide), "--row", str(row)], check=True)
    put_together(a)


if __name__ == "__main__":
    main()
