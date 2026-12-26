# The lifelike version of every grown hairstyle (hair_life.py: lift, locks, loose ends, strays, fine hairs at the hairline), from
# the files grow_hair.py wrote. The grown ones stay as they are: the game wears these only with "Lifelike people" ticked.
#
#   blender.exe -b -noaudio --python tools/makehuman/loosen_hair.py -- <body.fbx> <grown folder> <out folder> [--styles A,B]
#
# Out: <out>/<Style>Life.abc and <out>/grooms.json (how many guides each file ends with), which the HairGrooms commandlet
# imports with -Life as GA_<base>_<Style>Life. Seconds per style: nothing is combed again. A style is made again only when its
# grown file, the body or this code changed (<out>/loose_keys.json).
import argparse
import hashlib
import json
import os
import sys
import time

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import grow_hair  # noqa: E402
import hair_life  # noqa: E402

# Styles that are already what they should be: nothing to lift or loosen on a shaved head or a rounded afro.
LEAVE = ("Buzz", "Afro")


def log(*a):
    print("[loosen_hair]", *a, flush=True)


def file_sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()[:16]


def read_strands(path, guides, head):
    """The drawn strands of a grown file in metres (the guides, copies at its end, left out), and their widths."""
    bpy.ops.wm.alembic_import(filepath=path)
    found = [o for o in bpy.context.scene.objects if o.type == "CURVES"]
    if len(found) != 1:
        raise SystemExit(f"{path}: {len(found)} curve objects")
    data = found[0].data
    n = len(data.points)
    pos = np.empty(n * 3, np.float32)
    data.position_data.foreach_get("vector", pos)
    pos = pos.reshape(-1, 3).astype(np.float64)
    turn = np.array(found[0].matrix_world)[:3, :3]
    pos = pos @ turn.T * 0.01 + head
    start = np.empty(len(data.curves) + 1, np.int32)
    data.curve_offset_data.foreach_get("value", start)
    radius = np.empty(n, np.float32)
    data.attributes["radius"].data.foreach_get("value", radius)
    strands = [pos[a:b] for a, b in zip(start[:-1], start[1:]) if b - a >= 2]
    keep = len(strands) - guides
    widths = float(np.median(radius[start[:-1]])) * 0.02, float(np.median(radius[start[1:] - 1])) * 0.02
    bpy.data.objects.remove(found[0], do_unlink=True)
    bpy.data.hair_curves.remove(data)
    return strands[:keep], widths


def write_strands(path, name, pts, fine, guides, head, widths):
    """As grow_hair.make_curves and export_abc, with the fine hairs thinner."""
    order = np.arange(len(pts))
    end = np.full(len(pts), pts.shape[1] - 1)
    obj, _ = grow_hair.make_curves(name, pts[order], end, head, {"width_root": widths[0], "width_tip": widths[1]}, guides)
    thin = np.ones(len(pts), np.float32)
    thin[fine] = 0.62
    if guides is not None:
        thin = np.concatenate([thin, thin[guides]])
    values = np.empty(len(thin) * pts.shape[1], np.float32)
    radius = obj.data.attributes["radius"].data
    radius.foreach_get("value", values)
    radius.foreach_set("value", values * np.repeat(thin, pts.shape[1]))
    grow_hair.export_abc(obj, path)
    data = obj.data
    bpy.data.objects.remove(obj, do_unlink=True)
    bpy.data.hair_curves.remove(data)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("body")
    ap.add_argument("grown")
    ap.add_argument("out")
    ap.add_argument("--styles", default="")
    ap.add_argument("--joints", default="", help="only for the cloud tests, as grow_hair.py's")
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:])
    body_path, grown, out = (os.path.abspath(p) for p in (a.body, a.grown, a.out))
    config = json.load(open(os.path.join(HERE, "..", "..", "assets", "hair_grooms.json"), encoding="utf-8"))
    still = set(config.get("still", []))
    entries = json.load(open(os.path.join(grown, "grooms.json"), encoding="utf-8"))["styles"]
    wanted = [s for s in a.styles.split(",") if s] or [s for s in config["styles"] if s in entries]
    wanted = [s for s in wanted if s not in LEAVE and os.path.exists(os.path.join(grown, s + ".abc"))]
    os.makedirs(out, exist_ok=True)
    keys_path, list_path = os.path.join(out, "loose_keys.json"), os.path.join(out, "grooms.json")
    keys = json.load(open(keys_path)) if os.path.exists(keys_path) else {}
    made = json.load(open(list_path))["styles"] if os.path.exists(list_path) else {}
    code = "".join(file_sha(os.path.join(HERE, f)) for f in ("hair_life.py", "loosen_hair.py")) + file_sha(body_path)
    now = {s: code + file_sha(os.path.join(grown, s + ".abc")) for s in wanted}
    todo = [s for s in wanted if keys.get(s) != now[s] or not os.path.exists(os.path.join(out, s + "Life.abc"))]
    log(f"{len(todo)} of {len(wanted)} styles to loosen")
    if not todo:
        return
    verts, tris, head, neck, _, arms, bone_of = grow_hair.load_body(body_path, os.path.abspath(a.joints) if a.joints else "")
    body = grow_hair.Body(verts, tris, head, neck, arms, bone_of)
    shapes = grow_hair.collision_shapes(body)
    skin = hair_life.Skin(verts, body.bvh.find_nearest, body.bottom + 0.5 * body.height)
    for name in todo:
        begin = time.time()
        strands, widths = read_strands(os.path.join(grown, name + ".abc"), int(entries[name].get("guides", 0)), head)
        lengths = np.array([np.linalg.norm(np.diff(p, axis=0), axis=1).sum() for p in strands])
        points = int(np.clip(np.median(lengths) / 0.011, 12, 48))
        pts, length = hair_life.resample(strands, points)
        rng = np.random.default_rng([7, sum(map(ord, name)), 2])
        pts, fine, may_guide = hair_life.loosen(pts, length, skin, body.skull, rng)
        end = np.full(len(pts), pts.shape[1] - 1)
        guides = None
        if name not in still:
            pts, _ = grow_hair.clear_of_shapes(pts, end, shapes)
            own = np.nonzero(may_guide)[0]
            guides = own[grow_hair.choose_guides(body, pts[own], end[own], pts[own, 0], rng)]
        write_strands(os.path.join(out, name + "Life.abc"), name, pts, fine, guides, head, widths)
        made[name + "Life"] = {"file": name + "Life.abc", "strands": int(len(pts)), "guides": 0 if guides is None else int(len(guides))}
        keys[name] = now[name]
        with open(list_path, "w", encoding="utf-8") as f:
            json.dump({"styles": made}, f, indent=1)
        with open(keys_path, "w", encoding="utf-8") as f:
            json.dump(keys, f, indent=1)
        log(f"{name}Life: {len(pts)} strands of {points} points ({int(fine.sum())} fine), {time.time() - begin:.0f} s")
    log("done", out)


if __name__ == "__main__":
    main()
