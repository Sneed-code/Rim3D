"""A short clip of a bit of the city being hit, from what the game's own rules say happens (the `district` tool's --break), for a look without Unreal.

    python3 break_film.py --place placement.json --before intact.json --eye x,y,z --at x,y,z --out FRAMES [--fps 12] [--seconds 8] [--only 0,40]

The rules give the pieces that go, come, turn over and fly to bits, each with its second; everything is the real kit under the real materials. Bits and
dust are thrown here the way the game throws them (UCityBreakView): cosmetic only.
"""
import argparse
import json
import math
import os
import random
import sys

import bpy
import mathutils

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import materials  # noqa: E402
import render  # noqa: E402

GLASS = ("LITWIN", "LITPANE", "PANE", "TOWERGLASS", "PANELGLASS", "AV_GLASS", "OFFICE")
CHUNKS = {k: json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../data/city/breaking.json")))["made"][k]["chunk"] for k in
          ("glass", "masonry", "concrete", "metal", "sheet", "wood", "plastic", "pottery", "cloth", "leaf", "tree")}


def wrap_output(mat, make):
    """make(nodes, links, shader socket) -> new shader socket, put before the material's output."""
    t = mat.node_tree
    out = next(n for n in t.nodes if n.type == "OUTPUT_MATERIAL")
    link = out.inputs[0].links[0]
    old = link.from_socket
    t.links.remove(link)
    t.links.new(make(t.nodes, t.links, old), out.inputs[0])


def bitten(mat, bites):
    def make(nodes, links, old):
        m = lambda op, a, b=None: _math(nodes, links, op, a, b)
        tc = nodes.new("ShaderNodeTexCoord")
        noise = nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 3.4
        noise.inputs["Detail"].default_value = 3
        links.new(tc.outputs["Object"], noise.inputs["Vector"])
        ragged = m("MULTIPLY", m("SUBTRACT", noise.outputs[0], .5), .5)
        least = None
        for x, y, z, rx, ry, rz, round_ in bites:
            v = nodes.new("ShaderNodeVectorMath")
            v.operation = "SUBTRACT"
            links.new(tc.outputs["Object"], v.inputs[0])
            v.inputs[1].default_value = (x, y, z)
            d = nodes.new("ShaderNodeVectorMath")
            d.operation = "DIVIDE"
            links.new(v.outputs[0], d.inputs[0])
            d.inputs[1].default_value = (rx, ry, rz)
            if round_:
                l = nodes.new("ShaderNodeVectorMath")
                l.operation = "LENGTH"
                links.new(d.outputs[0], l.inputs[0])
                far = m("ADD", l.outputs["Value"], ragged)
            else:
                s = nodes.new("ShaderNodeSeparateXYZ")
                links.new(d.outputs[0], s.inputs[0])
                far = m("MAXIMUM", m("MAXIMUM", m("ABSOLUTE", s.outputs[0]), m("ABSOLUTE", s.outputs[1])), m("ABSOLUTE", s.outputs[2]))
            least = far if least is None else m("MINIMUM", least, far)
        mix, clear = nodes.new("ShaderNodeMixShader"), nodes.new("ShaderNodeBsdfTransparent")
        links.new(m("LESS_THAN", least, 1.0), mix.inputs[0])
        links.new(old, mix.inputs[1])
        links.new(clear.outputs[0], mix.inputs[2])
        return mix.outputs[0]
    wrap_output(mat, make)


def smashed(mat):
    """Most of the pane is out: a dark room, and shards that hold on, with their bright edges."""
    def make(nodes, links, old):
        m = lambda op, a, b=None: _math(nodes, links, op, a, b)
        tc = nodes.new("ShaderNodeTexCoord")
        v, e = nodes.new("ShaderNodeTexVoronoi"), nodes.new("ShaderNodeTexVoronoi")
        e.feature = "DISTANCE_TO_EDGE"
        for q in (v, e):
            q.inputs["Scale"].default_value = 5.5
            links.new(tc.outputs["Object"], q.inputs["Vector"])
        s = nodes.new("ShaderNodeSeparateColor")
        links.new(v.outputs["Color"], s.inputs[0])
        dark = nodes.new("ShaderNodeBsdfDiffuse")
        dark.inputs[0].default_value = (.012, .012, .014, 1)
        edge = nodes.new("ShaderNodeBsdfDiffuse")
        edge.inputs[0].default_value = (.5, .58, .56, 1)
        a, b = nodes.new("ShaderNodeMixShader"), nodes.new("ShaderNodeMixShader")
        links.new(m("LESS_THAN", e.outputs["Distance"], .02), a.inputs[0])
        links.new(old, a.inputs[1])
        links.new(edge.outputs[0], a.inputs[2])
        links.new(m("GREATER_THAN", s.outputs[0], .3), b.inputs[0])
        links.new(a.outputs[0], b.inputs[1])
        links.new(dark.outputs[0], b.inputs[2])
        return b.outputs[0]
    wrap_output(mat, make)


def _math(nodes, links, op, a, b=None):
    n = nodes.new("ShaderNodeMath")
    n.operation = op
    for i, v in enumerate((a, b)):
        if v is None:
            continue
        if isinstance(v, (int, float)):
            n.inputs[i].default_value = v
        else:
            links.new(v, n.inputs[i])
    return n.outputs[0]


def dust_material():
    m = bpy.data.materials.new("breakdust")
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    out = next(q for q in n if q.type == "OUTPUT_MATERIAL")
    tc, info = n.new("ShaderNodeTexCoord"), n.new("ShaderNodeObjectInfo")
    ln = n.new("ShaderNodeVectorMath")
    ln.operation = "LENGTH"
    l.new(tc.outputs["Object"], ln.inputs[0])
    add = n.new("ShaderNodeVectorMath")
    l.new(tc.outputs["Object"], add.inputs[0])
    l.new(info.outputs["Random"], add.inputs[1])
    noise = n.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value, noise.inputs["Detail"].default_value = 2.2, 6
    l.new(add.outputs[0], noise.inputs["Vector"])
    f = _math(n, l, "MULTIPLY", _math(n, l, "MAXIMUM", _math(n, l, "SUBTRACT", 1.0, ln.outputs["Value"]), 0.0), _math(n, l, "MAXIMUM", _math(n, l, "SUBTRACT", noise.outputs[0], .3), 0.0))
    sep = n.new("ShaderNodeSeparateColor")
    l.new(info.outputs["Color"], sep.inputs[0])
    f = _math(n, l, "MINIMUM", _math(n, l, "MULTIPLY", _math(n, l, "MULTIPLY", f, 3.4), sep.outputs[0]), .8)
    d, t, mix = n.new("ShaderNodeBsdfDiffuse"), n.new("ShaderNodeBsdfTransparent"), n.new("ShaderNodeMixShader")
    d.inputs[0].default_value = (.72, .67, .6, 1)
    l.new(f, mix.inputs[0])
    l.new(t.outputs[0], mix.inputs[1])
    l.new(d.outputs[0], mix.inputs[2])
    l.new(mix.outputs[0], out.inputs[0])
    return m


vec = lambda s: tuple(float(v) for v in s.split(","))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--place", required=True)
    ap.add_argument("--before", required=True)
    ap.add_argument("--eye", type=vec, required=True)
    ap.add_argument("--at", type=vec, required=True)
    ap.add_argument("--fov", type=float, default=62)
    ap.add_argument("--mood", default="day")
    ap.add_argument("--reach", type=float, default=34)
    ap.add_argument("--swap", default="", help="OLD=NEW: another model of the same kind, where one can't be loaded here")
    ap.add_argument("--fps", type=float, default=12)
    ap.add_argument("--seconds", type=float, default=8)
    ap.add_argument("--only", help="these frames, comma separated")
    ap.add_argument("--samples", type=int, default=8)
    ap.add_argument("--bounces", type=int, default=3, help="8 to see how light a room behind a hole is")
    ap.add_argument("--width", type=int, default=768)
    ap.add_argument("--height", type=int, default=432)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    d, ops = json.load(open(a.before)), json.load(open(a.place))["ops"]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    mood = render.MOODS[a.mood]
    materials.build_all(mood["night"], mood["wet"])
    lib, group, store = render.Library(), render.instancer(), bpy.data.collections.new("pieces")
    origin = (a.at[0], a.at[1])
    swap = dict(p.split("=") for p in a.swap.split(",") if p)
    real = lambda n: swap.get(n, n)
    key = lambda mesh, r: (mesh, round(r[0], 2), round(r[1], 2), round(r[2], 2), round(r[8], 2))
    touched = {key(o["mesh"], o["at"]) for o in ops if o["what"] in ("remove", "topple")}
    still, movers = {}, []
    near = lambda r: math.hypot(r[0] - origin[0], r[1] - origin[1]) < a.reach
    live = {}

    def single(mesh, row, bites, start):
        source = lib.get(real(mesh))
        if source is None:
            return None
        if bites or row[11] < 0:
            source = source.copy()
            source.data = source.data.copy()
            for i, m in enumerate(source.data.materials):
                panes = row[11] < 0 and m.name.split(".")[0].split("@")[0] in GLASS
                if bites or panes:
                    source.data.materials[i] = m = m.copy()
                    if panes:
                        smashed(m)
                    if bites:
                        bitten(m, bites)
        before = set(scene.collection.objects)
        render.place(mesh + "#%d" % len(movers), [row], source, group, origin, scene, store)
        ob = next(o for o in scene.collection.objects if o not in before)
        q = {"ob": ob, "from": start, "to": 1e9, "row": row, "tip": None}
        movers.append(q)
        live[key(mesh, row)] = q
        if mesh.startswith("BR_Room"):  # its bulb burns (UCityBreakView::Put)
            la = bpy.data.lights.new("bulb", "POINT")
            la.energy, la.color, la.shadow_soft_size = 60, (1, .72, .42), .05
            lamp, yaw = bpy.data.objects.new("bulb", la), math.radians(row[3])
            scene.collection.objects.link(lamp)
            lamp.location = (row[0] - origin[0] - 1.6 * row[7] * math.sin(yaw), row[1] - origin[1] + 1.6 * row[7] * math.cos(yaw), row[2] + 2.3 * row[8])
            movers.append({"ob": lamp, "from": start, "to": 1e9, "row": row, "tip": None})
        return q
    for mesh, rows in d["pieces"].items():
        for r in rows:
            if key(mesh, r) in touched:
                single(mesh, r, None, -1)
            elif near(r) or (mesh.startswith(("DX_House", "DX_Slab", "DX_Tower")) and math.hypot(r[0] - origin[0], r[1] - origin[1]) < 400):
                still.setdefault(real(mesh), []).append(r)
    r = random.Random(5)
    flying, puffs = [], []
    dust = dust_material()
    for o in ops:
        t, at = o["t"], o["at"]
        if o["what"] == "remove":
            q = live.pop(key(o["mesh"], at), None)
            if q:
                q["to"] = t
        elif o["what"] == "add":
            single(o["mesh"], at, o.get("bites"), t)
        elif o["what"] == "topple":
            q = live.get(key(o["mesh"], at))
            if q:
                q["tip"] = (t, o["dir"], o["tilt"], max(1.0, o["power"]))
        elif o["what"] == "burst" and near(at):
            made, power, way = o["made"], o["power"], o["dir"]
            for _ in range(int((10 if made == "glass" else 9) * power ** 1.4) + 3):
                s = r.uniform(.25, 1.0) ** 1.6 * (1.1 if made == "glass" else 1.5)
                p = [at[0] - origin[0] + r.gauss(0, .4 * power), at[1] - origin[1] + r.gauss(0, .4 * power), at[2] + r.gauss(0, .4 * power)]
                v = [(1.8 + 1.4 * power) * (way[i] * r.uniform(.2, 1) + r.gauss(0, .45)) for i in range(3)]
                v[2] += r.uniform(0, 2.2)
                src = lib.get(CHUNKS[made])
                ob = bpy.data.objects.new("bit", src.data)
                scene.collection.objects.link(ob)
                ob.scale = [s * r.uniform(.6, 1.3) for _ in range(3)]
                flying.append((t, ob, p, v, [r.gauss(0, 5) for _ in range(3)], .05 * s))
            if made in ("masonry", "concrete"):
                for _ in range(int(2 + 2 * power)):
                    me = bpy.data.meshes.new("puff")
                    me.from_pydata([(-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0)], [], [(0, 1, 2, 3)])
                    me.materials.append(dust)
                    ob = bpy.data.objects.new("puff", me)
                    scene.collection.objects.link(ob)
                    ob.visible_shadow = False
                    puffs.append((t, ob, [at[0] - origin[0] + r.gauss(0, .3 * power), at[1] - origin[1] + r.gauss(0, .3 * power), at[2] + r.gauss(0, .3 * power)],
                                  [way[i] * r.uniform(.3, 1.6) + r.gauss(0, .5) for i in range(3)], r.uniform(.7, 1.3) * power, r.uniform(0, 6)))
    for name, rows in sorted(still.items()):
        piece = lib.get(name)
        if piece:
            render.place(name, rows, piece, group, origin, scene, store)
    render.ribbons(d, origin, scene)
    render.cables(d, origin, scene)
    render.world(mood, scene)
    eye = (a.eye[0] - origin[0], a.eye[1] - origin[1], a.eye[2])
    render.camera_and_engine(scene, eye, (0, 0, a.at[2]), a.fov, a.samples, a.width, a.height)
    scene.render.use_persistent_data = True
    scene.view_layers[0].use_pass_z = False
    scene.render.image_settings.media_type = "IMAGE"
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.exposure = .6
    scene.cycles.max_bounces, scene.cycles.adaptive_threshold = a.bounces, .1
    scene.cycles.diffuse_bounces = a.bounces
    print("missing", sorted(lib.missing), "movers", len(movers), "bits", len(flying), flush=True)
    turn = scene.camera.rotation_euler.to_matrix().to_4x4()
    frames = [int(f) for f in a.only.split(",")] if a.only else range(int(a.fps * a.seconds))
    for f in frames:
        path = os.path.join(a.out, "f%04d.png" % f)
        if os.path.exists(path) and not a.only:
            continue
        now = f / a.fps
        for q in movers:
            q["ob"].hide_render = not q["from"] <= now < q["to"]
            if q["tip"]:
                t, way, tilt, tall = q["tip"]
                k = min(1, max(0, (now - t) / (.42 * math.sqrt(tall) + .3)))  # slow at first, as a falling trunk is
                angle = math.radians(tilt) * k ** 2.4
                if k >= 1:
                    since = now - t - (.42 * math.sqrt(tall) + .3)
                    angle -= math.radians(2.5) * math.exp(-5 * since) * abs(math.sin(9 * since))
                p = mathutils.Matrix.Translation((q["row"][0] - origin[0], q["row"][1] - origin[1], q["row"][2]))
                q["ob"].matrix_world = p @ mathutils.Matrix.Rotation(angle, 4, mathutils.Vector((-way[1], way[0], 0))) @ p.inverted()
        for t, ob, p, v, spin, rest in flying:
            s = now - t
            ob.hide_render = s < 0
            if s < 0:
                continue
            land = (v[2] + math.sqrt(v[2] ** 2 + 2 * 9.81 * max(.01, p[2] - rest))) / 9.81
            u = min(s, land)
            slide = .25 * (1 - math.exp(-4 * max(0, s - land)))
            hop = abs(math.sin(min(math.pi, max(0, s - land) * 9))) * .12 if s > land else 0
            ob.location = (p[0] + v[0] * (u + slide), p[1] + v[1] * (u + slide), max(rest, p[2] + v[2] * u - 4.905 * u * u) + hop)
            k = u + min(slide, .2)
            ob.rotation_euler = [w * k for w in spin]
        for t, ob, p, v, size, roll in puffs:
            s = now - t
            ob.hide_render = not 0 <= s < 2.4
            if ob.hide_render:
                continue
            go = 1.2 * (1 - math.exp(-1.6 * s))
            grow = size * (.5 + 1.5 * (1 - math.exp(-1.8 * s)))
            ob.matrix_world = mathutils.Matrix.Translation([p[i] + v[i] * go + (.35 * s if i == 2 else 0) for i in range(3)]) @ turn @ mathutils.Matrix.Rotation(roll + .2 * s, 4, "Z") @ mathutils.Matrix.Scale(grow, 4)
            ob.color = (max(0, (1 - s / 2.4)) ** 1.9 * min(1, s * 14 + .4), 0, 0, 1)
        scene.render.filepath = path
        bpy.ops.render.render(write_still=True)
        print("frame", f, flush=True)


if __name__ == "__main__":
    main()
