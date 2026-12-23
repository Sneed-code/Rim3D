"""The colony starship's inside as ground to walk on: data/ships/starship_deck.json, written from the rooms themselves (rooms.py).

    python3 deck_plan.py <repo>/data/ships/starship_deck.json [--look top.png]
    python3 deck_plan.py --shot <view> <sheets> <out.jpg> [--w 1200] [--spp 24]       a picture from one of VIEWS

The measuring is the cruiser's (tools/imperial/deck_plan.py) with this ship's rooms put in its place. New here: `heights`, how high
the deck lies along the ship, because the crew deck and the bridge are reached by stairs.
"""
import argparse
import importlib.util
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rooms  # noqa: E402
import roomkit  # noqa: E402
from hull import R, T  # noqa: E402

_s = importlib.util.spec_from_file_location("imperial_plan", os.path.join(HERE, "..", "imperial", "deck_plan.py"))
D = importlib.util.module_from_spec(_s)
_s.loader.exec_module(D)

D.SIZE, D.OX, D.OY = 96, 48.5, 14                                                       # map x = OX - x, map y = y + OY
WAYS = [(0, 51, 0), (0, 39, 0)] + [(x, y, -90 * s) for x, y, s in rooms.DOORS]          # doorways: passage side, then the way in
D.ARRIVAL = (.5, 62.5)                                                                  # at the head of the ramp
# name, role, floor (x0, y0, x1, y1), steps from the way in
D.ROOMS = [(n, r, q, d, [], []) for n, r, q, d in (
    ("Hold", "hold", (-3.5, 52, 3.5, 64), 0), ("Reactor", "engine", (-4.5, 40, 4.5, 51), 1), ("Stairs", "passage", (-1.5, 33, 1.5, 39), 2), ("Crew deck", "passage", (-1.5, 13, 1.5, 33), 3),
    ("Cryo bay", "cryo", (2.5, 21, 6.5, 33), 4), ("Crew quarters", "quarters", (-6.5, 23, -2.5, 33), 4), ("Galley", "mess", (2.5, 14, 6.5, 20), 4), ("Medbay", "medbay", (-6.5, 14, -2.5, 22), 4),
    ("Steps", "passage", (-1.5, 11, 1.5, 13), 5), ("Bridge", "bridge", (-4.5, 3, 4.5, 11), 6))]
VIEWS = {  # eye, target (ship's frame, z from the hold's floor), lens angle
    "hold": ((-1.2, 63.0, 1.75), (1.2, 53.0, 1.7), 76), "reactor": ((3.0, 50.5, 1.75), (-1.4, 43.2, 2.0), 82), "stairs": ((.5, 39.6, 1.7), (-.1, 34.4, 2.9), 70),
    "passage": ((.7, 32.4, 5.1), (-.4, 20, 4.7), 72), "cryo": ((4.1, 32.3, 5.1), (4.9, 24.0, 4.5), 74), "quarters": ((-3.6, 31.6, 5.1), (-4.9, 26.0, 4.4), 78),
    "galley": ((3.1, 14.9, 5.1), (5.1, 18.8, 4.4), 78), "medbay": ((-2.95, 15.1, 5.1), (-5.2, 19.6, 4.35), 78), "bridge": ((1.5, 10.6, 6.45), (-.4, 4.6, 5.85), 80),
    "mind": ((-1.8, 6.6, 6.25), (.3, 9.4, 5.75), 66), "controls": ((.2, 7.3, 6.3), (-.2, 3.0, 5.85), 84)}

zs = np.vectorize(rooms.floor_z)


def place(x, y, a, z=None):
    return T(x, y, rooms.floor_z(y) if z is None else z) @ R(0, 0, a)


def places():
    return [(n, Matrix.Identity(4)) for n in rooms.ROOMS] + [("SS_InDoorway", place(*w)) for w in WAYS]


def floors():
    out = [(r[2], r[0]) for r in D.ROOMS]
    for x, y, a in WAYS:
        m = place(x, y, a)
        p, q = m @ Vector((-1, 0, 0)), m @ Vector((1, 1, 0))
        out.append(((min(p.x, q.x), min(p.y, q.y), max(p.x, q.x), max(p.y, q.y)), "Doorway"))
    return out


class Flat:
    """A kit's faces with the deck they stand on taken off their height."""

    def __init__(self, k, m):
        v = np.array([(m @ p)[:] for p in k.v])
        v[:, 2] -= zs(v[:, 1])
        v[:, :2] += SHIFT
        own = [u["own"] for u in rooms.USED if u["own"] and u["kit"] == k.name]          # beds and seats have a shape of their own
        self.v, self.f = [Vector(p) for p in v], [f for f in k.f if not any(a <= f[0] < b for a, b in own)]


SHIFT = 20.0                                                                            # the measuring grid starts at 0 and has no room for negative x
_fill, _at = D.fill, D.heights


def heights(got):
    """The cruiser's measure, done on the ship moved by SHIFT, so that no x is below 0."""
    keep = D.floors, D.ARRIVAL
    D.fill = lambda grid, k, m: _fill(grid, Flat(k, m), Matrix.Identity(4))
    D.floors = lambda: [(tuple(v + SHIFT for v in r), n) for r, n in floors()]
    D.ARRIVAL = tuple(v + SHIFT for v in keep[1])
    top, ins = _at(got)
    D.floors, D.ARRIVAL = keep
    D.fill = _fill
    s = round(SHIFT / D.SQ)
    return top[:, s:], ins[:, s:]


def boxes(top, ins):
    return [(x0 - SHIFT, y0, x1 - SHIFT, y1, h) for x0, y0, x1, y1, h in _boxes(top, ins)]


_boxes = D.boxes
D.place, D.places, D.floors, D.heights, D.boxes, D.passage_walls, D.DOORS = place, places, floors, heights, boxes, lambda: [], WAYS


def pieces():
    out = {}
    rooms.USED.clear()
    for n, f in rooms.ROOMS.items():
        roomkit.LAMPS.clear()
        k = f()
        out[n] = (k, list(roomkit.LAMPS))
    out.update(rooms.door_parts())
    roomkit.LAMPS.clear()
    return out


def plan(got):
    D.FIGHTER = (0, 0, 0, 0)
    d, top, ins = D.plan(got)
    d["ship"] = "starship"
    d["pieces"] = [p for p in d["pieces"] if p["model"] != "IS_fighter"]
    # the two doors on the middle line are one cell wide: the cells beside it are mostly frame
    d["doors"] = [q for q in d["doors"] if q["along"] == "y" or q["cell"][0] == int(D.OX)]
    d["door"] = dict(sill="SS_InDoorSill", leaf="SS_InDoorLeaf")
    # what one uses like the same thing in a base: its lowest cell, and the way it faces on the map
    d["furniture"] = [{"def": u["name"], "cell": [round(D.OX - u["at"][0] - u["size"][0] / 2), round(u["at"][1] + D.OY - u["size"][1] / 2)], "face": u["face"]} for u in rooms.USED]
    for u, q in zip(rooms.USED, d["furniture"]):
        assert abs(D.OX - u["at"][0] - u["size"][0] / 2 - q["cell"][0]) < .01 and abs(u["at"][1] + D.OY - u["size"][1] / 2 - q["cell"][1]) < .01, u
    # rows of cells along the ship: from y to y (map), the deck's height at the first and the last
    d["heights"] = [[1 + D.OY, 11 + D.OY, rooms.BRIDGE, rooms.BRIDGE], [11 + D.OY, 13 + D.OY, rooms.BRIDGE, rooms.CREW], [13 + D.OY, 33 + D.OY, rooms.CREW, rooms.CREW],
                    [33 + D.OY, 38 + D.OY, rooms.CREW, 0.0]]
    return d, top, ins


def shot(view, tex, out, width, spp):
    spec = importlib.util.spec_from_file_location("starship_scene", os.path.join(HERE, "scene.py"))      # the cruiser has a scene.py too
    scene = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(scene)
    imp = scene.imp
    eye, at, fov = VIEWS[view]
    got = pieces()
    near = []
    for n, m in places():
        imp.put(got[n][0].mesh(), m, n)
        near += [(m @ Vector(p), sx, sy, (m.to_3x3() @ Vector(q)).normalized(), w, c) for p, sx, sy, q, w, c in got[n][1]]
    for m in D.leaves():
        c = m.translation - Vector(eye)
        imp.put(got["SS_InDoorSill"][0].mesh(), m, "sill")
        up = 2.2 if Vector((c.x, c.y)).length < 6 else 0
        imp.put(got["SS_InDoorLeaf"][0].mesh(), T(0, 0, up) @ m, "leaf")
    imp.LIT.update({"IS_LitBig": ((1.0, .80, .55), 2.4), "IS_Lit": ((1.0, .62, .28), 3.5), "IS_Cyan": ((.25, .8, 1.0), 2.5), "IS_Void": ((.22, .36, 1.0), 3.0)})
    scene.sheets(tex)
    scene.glass(tex)
    sc = bpy.context.scene
    for q, sx, sy, d, w, c in near:
        if (q - Vector(eye)).length > 17:
            continue
        ld = bpy.data.lights.new("l", "AREA")
        ld.shape, ld.size, ld.size_y, ld.energy, ld.color = "RECTANGLE", sx, sy, w, c
        lo = bpy.data.objects.new("l", ld)
        lo.location, lo.rotation_euler = q, d.to_track_quat("-Z", "Y").to_euler()
        sc.collection.objects.link(lo)
    w = sc.world = bpy.data.worlds.new("w")
    w.use_nodes = True
    t = w.node_tree
    bg = t.nodes.get("Background") or t.nodes.new("ShaderNodeBackground")
    if not any(n.type == "OUTPUT_WORLD" for n in t.nodes):
        t.links.new(bg.outputs[0], t.nodes.new("ShaderNodeOutputWorld").inputs[0])
    g, sep, rp, mr = (t.nodes.new(f"ShaderNode{n}") for n in ("TexCoord", "SeparateXYZ", "ValToRGB", "Math"))
    mr.operation, mr.inputs[1].default_value, mr.inputs[2].default_value = "MULTIPLY_ADD", .5, .5
    t.links.new(g.outputs["Generated"], sep.inputs[0])
    t.links.new(sep.outputs[2], mr.inputs[0])
    t.links.new(mr.outputs[0], rp.inputs[0])
    t.links.new(rp.outputs[0], bg.inputs[0])
    e = rp.color_ramp.elements                                                          # orbit: the planet below, its thin air, black sky
    e[0].position, e[0].color, e[1].position, e[1].color = .30, (.20, .36, .50, 1), .64, (.004, .006, .012, 1)
    for p, c in ((.44, (.55, .70, .82, 1)), (.485, (.45, .75, 1.2, 1)), (.53, (.03, .08, .2, 1))):
        e.new(p).color = c
    cd = bpy.data.cameras.new("c")
    co = bpy.data.objects.new("c", cd)
    co.location, co.rotation_euler = eye, (Vector(at) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
    cd.angle, cd.clip_start = math.radians(fov), .03
    sc.collection.objects.link(co)
    sc.camera = co
    r, c = sc.render, sc.cycles
    r.engine, c.device, c.samples, c.use_denoising = "CYCLES", "CPU", spp, True
    c.use_adaptive_sampling, c.adaptive_threshold, c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.sample_clamp_indirect = True, .05, 5, 3, 2, 3
    sc.view_settings.view_transform, sc.view_settings.look, sc.view_settings.exposure = "AgX", "AgX - Medium High Contrast", .5
    r.resolution_x, r.resolution_y, r.filepath = width, width * 9 // 16, out
    r.image_settings.file_format, r.image_settings.quality = "JPEG", 92
    bpy.ops.render.render(write_still=True)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("out")
    p.add_argument("sheets", nargs="?")
    p.add_argument("to", nargs="?")
    p.add_argument("--shot", action="store_true")
    p.add_argument("--look", default="")
    p.add_argument("--w", type=int, default=1200)
    p.add_argument("--spp", type=int, default=24)
    a = p.parse_args()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if a.shot:
        for v in a.out.split(","):
            bpy.ops.wm.read_factory_settings(use_empty=True)
            shot(v, a.sheets, a.to.replace("%", v), a.w, a.spp)
            print("SHOT", v, flush=True)
        return
    d, top, ins = plan(pieces())
    D.write(d, a.out)
    print({k: len(v) for k, v in d.items() if isinstance(v, list)}, os.path.getsize(a.out) // 1024, "KB")
    if a.look:
        from PIL import Image
        im = np.zeros((*top.T.shape, 3), np.uint8)
        im[ins.T] = (210, 210, 200)
        for h, c in ((1.0, (90, 150, 200)), (1.5, (210, 160, 60)), (3.0, (60, 60, 70))):
            im[(top.T == h) & ins.T] = c
        s = round(SHIFT / D.SQ)
        Image.fromarray(im).crop((s - 80, 0, s + 80, 660)).resize((640, 2640), 0).transpose(Image.Transpose.ROTATE_90).save(a.look)


if __name__ == "__main__":
    main()
