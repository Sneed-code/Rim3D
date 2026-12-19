"""Self test of fracture.py with no game files: a made-up chair, bench and wall kits are broken and pictured whole and
blown apart (Cycles, CPU), so the crack shapes can be looked at anywhere Blender runs.

  blender -b --factory-startup -P tools/breakage/fracture.py -- --selftest /tmp/breakage_selftest
"""
import json
import math
from pathlib import Path

import numpy as np
import bpy

import breakcore
import fracture


def _boxes_model(boxes):
    pos, tris, slot, nrm, uv = [], [], [], [], []
    for lo, hi, s in boxes:
        a = fracture.box_arrays(lo, hi, s, uv_scale=0.004)
        tris.append(a["tris"] + sum(len(p) for p in pos))
        pos.append(a["pos"])
        slot.append(a["slot"])
        nrm.append(a["nrm"])
        uv.append(a["uv"] * 0.2 + 0.1 * s)
    return {"pos": np.concatenate(pos), "tris": np.concatenate(tris), "slot": np.concatenate(slot), "nrm": np.concatenate(nrm), "uv": np.concatenate(uv)}


def chair():
    b = []
    for x in (-20, 16):
        for y in (-20, 16):
            b.append(((x, y, 0), (x + 4, y + 4, 45), 0))  # wooden legs
    b.append(((-22, -22, 45), (22, 22, 49), 0))  # seat board
    b.append(((-20, -20, 49), (20, 20, 57), 1))  # cushion
    b.append(((-22, 18, 49), (22, 22, 95), 0))  # back
    b.append(((-23, -23, 20), (23, -21, 22), 2))  # steel stretcher
    return _boxes_model(b)


def textures():
    def solid(rgb, size=8):
        img = np.ones((size, size, 4))
        img[..., :3] = rgb
        return img
    return {
        0: {"color": solid((0.55, 0.36, 0.2)), "rough": solid((0.8, 0.8, 0.8)), "metal": solid((0, 0, 0)), "useOrm": False},
        1: {"color": solid((0.6, 0.12, 0.1)), "rough": solid((0.95, 0.95, 0.95)), "metal": solid((0, 0, 0)), "useOrm": False},
        2: {"color": solid((0.6, 0.62, 0.65)), "rough": solid((0.35, 0.35, 0.35)), "metal": solid((1, 1, 1)), "useOrm": False},
    }


INSIDE_COLOURS = {}


def _material(name):
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    rng = np.random.default_rng(abs(hash(name)) % (1 << 31))
    if name.startswith("OUT_"):
        colour = {0: (0.3, 0.17, 0.08), 1: (0.45, 0.05, 0.04), 2: (0.55, 0.56, 0.58)}.get(int(name[4:]), (0.5, 0.5, 0.5))
    else:
        colour = tuple(rng.uniform(0.6, 1.0, 3))
    bsdf.inputs["Base Color"].default_value = (*colour, 1.0)
    return mat


def picture(pieces, path, explode=0.0):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.cycles.device = "CPU"
    scene.render.resolution_x, scene.render.resolution_y = 640, 480
    allpos = np.concatenate([p["pos"] for p in pieces])
    centre = allpos.mean(axis=0)
    rng = np.random.default_rng(3)
    for i, p in enumerate(pieces):
        me = bpy.data.meshes.new(f"piece{i}")
        off = np.zeros(3)
        if explode:
            c = p["pos"].mean(axis=0)
            d = c - centre
            off = d / max(np.linalg.norm(d), 1.0) * explode + rng.normal(0, explode * 0.15, 3)
        me.from_pydata([tuple(v + off) for v in p["pos"]], [], [tuple(int(k) for k in t) for t in p["tris"]])
        names = sorted(set(int(s) for s in p["slot"]))
        for s in range(int(p["slot"].max()) + 1):
            me.materials.append(_material(f"OUT_{s}" if s < 3 else f"IN_{s}"))
        me.polygons.foreach_set("material_index", p["slot"].astype(np.int32))
        obj = bpy.data.objects.new(f"piece{i}", me)
        scene.collection.objects.link(obj)
    cam = bpy.data.cameras.new("cam")
    cobj = bpy.data.objects.new("cam", cam)
    scene.collection.objects.link(cobj)
    span = float(np.ptp(allpos, axis=0).max()) + explode * 2
    cobj.location = tuple(centre + np.array([span * 1.6, -span * 2.2, span * 1.3]))
    direction = centre - np.array(cobj.location)
    cobj.rotation_euler = (math.atan2(math.hypot(direction[0], direction[1]), -direction[2]), 0, math.atan2(direction[1], direction[0]) - math.pi / 2)
    scene.camera = cobj
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy = 4
    sobj = bpy.data.objects.new("sun", sun)
    sobj.rotation_euler = (0.7, 0.2, 0.6)
    scene.collection.objects.link(sobj)
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    scene.world = world
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)


def main(out_dir):
    out_dir.mkdir(parents=True, exist_ok=True)
    config = breakcore.load_config()
    prior = {c: 0.3 for c in breakcore.CLASSES}
    prior.update({"wood": 0.9, "metal": 0.9, "soft": 1.0, "glass": 0.0})
    report = {}
    fracture.reset_scene()
    pieces, info = fracture.fracture_model("SelfChair", chair(), textures(), prior, config, glass_ok=False)
    report["SelfChair"] = {"parts": [(p["class"], len(p["pieces"])) for p in info["parts"]], "insides": info["insides"], "pieces": len(pieces)}
    fracture.write_pieces(out_dir / "SelfChair.r3p", pieces)
    picture(pieces, out_dir / "chair_whole.png")
    picture(pieces, out_dir / "chair_apart.png", explode=25.0)
    for kit, spec in config["kits"].items():
        fracture.reset_scene()
        kp, kinfo = fracture.fracture_kit(kit, spec, config)
        report[kit] = {"pieces": len(kp), "parts": len(kinfo["parts"])}
        picture(kp, out_dir / f"{kit}_apart.png", explode=30.0)
    (out_dir / "report.json").write_text(json.dumps(report, indent=1))
    print(json.dumps(report, indent=1))
