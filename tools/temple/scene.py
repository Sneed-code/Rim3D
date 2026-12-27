"""Pictures of a great temple from its own plan: the game's pieces at the game's places.

  templeplan 3 --json > plan.json
  python3 scene.py plan.json <sheets> <poly haven models> <out.png> --eye x,y,z --to x,y,z [--lens 20] [--size 1280x720] [--spp 96] [--sun az,el] [--man x,y,yaw] [--depth out.npy]
"""
import argparse
import json
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import halls  # noqa: E402
import order  # noqa: E402
import relics  # noqa: E402
import small  # noqa: E402
import white  # noqa: E402

MAKERS = {**order.PIECES, **small.PIECES, **halls.PIECES, **relics.PIECES, **white.PIECES}
GLOW = {"GT_WhiteGlow": 7.0, "GT_WhiteEye": 24.0, "GT_WhiteDim": .8}
METAL = {"GT_Bronze", "GT_Gold"}


def node(t, kind, **sockets):
    n = t.nodes.new(kind)
    for k, v in sockets.items():
        n.inputs[k].default_value = v
    return n


def stone(m, sheets):
    """Scan, a slow change of shade over metres, dust on what looks up, dark in the corners' lee."""
    name = m.name
    m.use_nodes = True
    t = m.node_tree
    L = t.links.new
    p = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    if name == "GT_Flame":
        p.inputs["Emission Color"].default_value, p.inputs["Emission Strength"].default_value = (1, .45, .12, 1), 60
        return
    if name in GLOW:
        p.inputs["Base Color"].default_value = (.8, .8, .8, 1)
        p.inputs["Emission Color"].default_value, p.inputs["Emission Strength"].default_value = (.80, .93, 1, 1), GLOW[name]
        return
    if name in ("GT_Coal", "GT_Wax", "GT_Leaf"):
        p.inputs["Base Color"].default_value = {"GT_Coal": (.02, .018, .016, 1), "GT_Wax": (.62, .52, .36, 1), "GT_Leaf": (.05, .11, .025, 1)}[name]
        p.inputs["Roughness"].default_value = .5 if name == "GT_Wax" else .8
        if name == "GT_Leaf":
            p.inputs["Transmission Weight"].default_value = .25
        if name == "GT_Coal":
            g = node(t, "ShaderNodeTexNoise", Scale=9.0)
            r = t.nodes.new("ShaderNodeMath")
            r.operation, r.use_clamp = "MULTIPLY_ADD", True
            r.inputs[1].default_value, r.inputs[2].default_value = 9, -5
            L(g.outputs[0], r.inputs[0])
            p.inputs["Emission Color"].default_value = (1, .16, .02, 1)
            q = t.nodes.new("ShaderNodeMath")
            q.operation = "MULTIPLY"
            q.inputs[1].default_value = 5
            L(r.outputs[0], q.inputs[0]), L(q.outputs[0], p.inputs["Emission Strength"])
        return
    if name == "GT_Water":
        p.inputs["Base Color"].default_value, p.inputs["Roughness"].default_value = (.010, .016, .013, 1), .03
        n = node(t, "ShaderNodeTexNoise", Scale=1.6, Detail=3)
        c, b = t.nodes.new("ShaderNodeTexCoord"), node(t, "ShaderNodeBump", Strength=.08, Distance=.05)
        L(c.outputs["Object"], n.inputs[0]), L(n.outputs[0], b.inputs["Height"]), L(b.outputs[0], p.inputs["Normal"])
        return
    im = {}
    for k in "drn":
        e = t.nodes.new("ShaderNodeTexImage")
        e.image = bpy.data.images.load(f"{sheets}/{name}_{k}.jpg", check_existing=True)
        if k != "d":
            e.image.colorspace_settings.name = "Non-Color"
        im[k] = e
    geo = t.nodes.new("ShaderNodeNewGeometry")
    slow = node(t, "ShaderNodeTexNoise", Scale=.33, Detail=5, Roughness=.6)
    L(geo.outputs["Position"], slow.inputs[0])
    shade = node(t, "ShaderNodeMapRange", **{"From Min": .3, "From Max": .7, "To Min": .74, "To Max": 1.14})
    L(slow.outputs[0], shade.inputs[0])
    each = t.nodes.new("ShaderNodeObjectInfo")
    er = node(t, "ShaderNodeMapRange", **{"To Min": .90, "To Max": 1.06})
    L(each.outputs["Random"], er.inputs[0])
    mul = t.nodes.new("ShaderNodeMath")
    mul.operation = "MULTIPLY"
    L(shade.outputs[0], mul.inputs[0]), L(er.outputs[0], mul.inputs[1])
    tone = t.nodes.new("ShaderNodeVectorMath")
    tone.operation = "SCALE"
    L(im["d"].outputs[0], tone.inputs[0]), L(mul.outputs[0], tone.inputs["Scale"])
    up = t.nodes.new("ShaderNodeSeparateXYZ")
    L(geo.outputs["Normal"], up.inputs[0])
    lie = node(t, "ShaderNodeMapRange", **{"From Min": .55, "From Max": .98, "To Min": 0, "To Max": .55})
    L(up.outputs[2], lie.inputs[0])
    fine = node(t, "ShaderNodeTexNoise", Scale=2.3, Detail=6, Roughness=.65)
    L(geo.outputs["Position"], fine.inputs[0])
    cut = node(t, "ShaderNodeMapRange", **{"From Min": .38, "From Max": .66})
    L(fine.outputs[0], cut.inputs[0])
    dust = t.nodes.new("ShaderNodeMath")
    dust.operation = "MULTIPLY"
    L(lie.outputs[0], dust.inputs[0]), L(cut.outputs[0], dust.inputs[1])
    mix = t.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    L(dust.outputs[0], mix.inputs[0]), L(tone.outputs[0], mix.inputs[6])
    mix.inputs[7].default_value = (.23, .19, .14, 1)
    L(mix.outputs[2], p.inputs["Base Color"])
    rough = t.nodes.new("ShaderNodeMath")
    rough.operation, rough.use_clamp = "MULTIPLY_ADD", True
    rough.inputs[1].default_value = .6
    L(dust.outputs[0], rough.inputs[0]), L(im["r"].outputs[0], rough.inputs[2]), L(rough.outputs[0], p.inputs["Roughness"])
    nm = node(t, "ShaderNodeNormalMap", Strength=.9)
    L(im["n"].outputs[0], nm.inputs["Color"]), L(nm.outputs[0], p.inputs["Normal"])
    if name in METAL:
        p.inputs["Metallic"].default_value = 1
        if name == "GT_Bronze":  # green where water has stood
            pat = t.nodes.new("ShaderNodeMix")
            pat.data_type = "RGBA"
            L(cut.outputs[0], pat.inputs[0]), L(mix.outputs[2], pat.inputs[6])
            pat.inputs[7].default_value = (.10, .19, .15, 1)
            L(pat.outputs[2], p.inputs["Base Color"])
            inv = node(t, "ShaderNodeMapRange", **{"To Min": 1, "To Max": .35})
            L(cut.outputs[0], inv.inputs[0]), L(inv.outputs[0], p.inputs["Metallic"])


def red_backs(m):
    """Paints a material so that its back shows red."""
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    g, e, o = t.nodes.new("ShaderNodeNewGeometry"), t.nodes.new("ShaderNodeEmission"), t.nodes.new("ShaderNodeOutputMaterial")
    c, h, u = t.nodes.new("ShaderNodeMix"), t.nodes.new("ShaderNodeVectorMath"), t.nodes.new("ShaderNodeMath")
    c.data_type, h.operation, u.operation = "RGBA", "DOT_PRODUCT", "ABSOLUTE"
    t.links.new(g.outputs["Normal"], h.inputs[0]), t.links.new(g.outputs["Incoming"], h.inputs[1]), t.links.new(h.outputs["Value"], u.inputs[0]), t.links.new(u.outputs[0], e.inputs[1])
    c.inputs[6].default_value, c.inputs[7].default_value = (.4, .4, .4, 1), (1, 0, 0, 1)
    t.links.new(g.outputs["Backfacing"], c.inputs[0]), t.links.new(c.outputs[2], e.inputs[0]), t.links.new(e.outputs[0], o.inputs[0])


def scanned(folder, name, tall, tint=None):
    """A Poly Haven model as one mesh, standing on the ground, looking to -y."""
    old = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=f"{folder}/{name}/{name}.gltf")
    new = [o for o in bpy.data.objects if o not in old]
    mesh = [o for o in new if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in mesh:
        o.data.transform(o.matrix_world), setattr(o, "matrix_world", Matrix())
        o.select_set(True)
    bpy.context.view_layer.objects.active = mesh[0]
    if len(mesh) > 1:
        bpy.ops.object.join()
    me = mesh[0].data
    v = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", v)
    v = v.reshape(-1, 3)
    k = tall / np.ptp(v[:, 2]) if tall else 1
    mid = (v.max(0) + v.min(0)) / 2
    v = (v - (mid[0], mid[1], v[:, 2].min())) * k
    me.vertices.foreach_set("co", v.ravel())
    for o in [o for o in bpy.data.objects if o not in old]:
        bpy.data.objects.remove(o)
    return me


def build(plan, sheets, models, seen, reach=70, deep=False):
    s = bpy.context.scene
    made, lacking = {}, {}
    for q in plan["pieces"]:
        a = q["at"]
        if math.dist((a[3], a[7]), seen[:2]) > reach or (a[11] < -3.5) != deep and "Stair" not in q["model"]:
            continue
        name = q["model"]
        if name not in made:
            if name.startswith("GT_Statue"):
                made[name] = scanned(models, "gothic_statue", 2.5)
            elif name in MAKERS:
                made[name] = MAKERS[name]().mesh()
            else:
                made[name] = None
        if made[name] is None:
            lacking[name] = lacking.get(name, 0) + 1
            continue
        o = bpy.data.objects.new(name, made[name])
        o.matrix_world = Matrix((a[0:4], a[4:8], a[8:12], (0, 0, 0, 1)))
        s.collection.objects.link(o)
        if name == "GT_EyeGarden":
            rng = np.random.default_rng(plan.get("seed", 3))
            fern = scanned(models, "fern_02", 0)
            for _ in range(26):
                t, r = rng.uniform(-1.0, 1.0), rng.uniform(4.5, 6.0)
                f = bpy.data.objects.new("fern", fern)
                f.matrix_world = o.matrix_world @ Matrix.Translation((r * math.cos(t), r * math.sin(t), .30 * (1 - (r - 4.35) / 2.7))) @ Matrix.Rotation(rng.uniform(0, 6.28), 4, "Z") @ Matrix.Scale(rng.uniform(.5, 1.1), 4)
                s.collection.objects.link(f)
    if lacking:
        print("not modelled yet:", lacking)
    for m in bpy.data.materials:
        if m.name.startswith("GT_"):
            stone(m, sheets)


def things(plan, sheets, seen, deep):
    """Gates and what one uses: the game stands them there itself."""
    size = {"GreatGateStone": (6, 1), "GreatDoorInside": (4, 1), "WhiteCradle": (2, 4), "WhiteLatch": (1, 1)}
    had = {m.name for m in bpy.data.materials}
    rows = [(g["thing"], *g["at"], 0 if g["along"] == "x" else 90, g["z"]) for g in plan["gates"]]
    for u in plan["uses"]:
        w, d = size.get(u["thing"], (2, 1))
        yaw = {"South": 0, "East": 90, "North": 180, "West": 270}[u["face"]]
        if yaw % 180:
            w, d = d, w
        x, y = u["cell"][0] + w / 2, u["cell"][1] + d / 2
        z = [r["z"] for r in plan["rooms"] if r["rect"][0] <= x <= r["rect"][2] and r["rect"][1] <= y <= r["rect"][3]]
        rows.append((u["thing"], x, y, yaw, z[0] if z else 0))
    for name, x, y, yaw, z in rows:
        if math.dist((x, y), seen[:2]) > 70 or (z < -3) != deep:
            continue
        o = bpy.data.objects.new(name, MAKERS[name]().mesh())
        o.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
        bpy.context.scene.collection.objects.link(o)
    for m in bpy.data.materials:
        if m.name not in had and m.name.startswith("GT_"):
            stone(m, sheets)


def lamps(plan, seen, power, deep=False):
    for q in plan["lamps"]:
        x, y, z = q["at"]
        if math.dist((x, y), seen[:2]) > 70 or (z < -3) != deep or q["kind"] == "sky":
            continue
        fire = q["kind"] == "fire"
        if q["kind"] == "white":
            d = bpy.data.lights.new("l", "POINT")
            d.energy, d.color, d.shadow_soft_size = q["watts"] * power * 1.4, (.86, .95, 1), 1.2
            o = bpy.data.objects.new("l", d)
            o.location = x, y, z
            bpy.context.scene.collection.objects.link(o)
            continue
        d = bpy.data.lights.new("l", "POINT")
        d.energy, d.color, d.shadow_soft_size = q["watts"] * power, (1, .50, .20) if fire else (1, .56, .24), .28 if fire else .05
        o = bpy.data.objects.new("l", d)
        o.location = x, y, z + (.25 if fire else .15)
        bpy.context.scene.collection.objects.link(o)


def main():
    a = argparse.ArgumentParser()
    for k in ("plan", "sheets", "models", "out"):
        a.add_argument(k)
    a.add_argument("--eye", required=True), a.add_argument("--to", required=True), a.add_argument("--lens", type=float, default=20)
    a.add_argument("--size", default="1280x720"), a.add_argument("--spp", type=int, default=96), a.add_argument("--sun", default="200,62")
    a.add_argument("--man"), a.add_argument("--depth"), a.add_argument("--check", action="store_true"), a.add_argument("--power", type=float, default=1.0), a.add_argument("--air", type=float, default=.006)
    a.add_argument("--ev", type=float, default=0.0), a.add_argument("--sunpower", type=float, default=900)
    q = a.parse_args()
    v = lambda t: [float(x) for x in t.split(",")]  # noqa: E731
    plan = json.load(open(q.plan))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    eye = v(q.eye)
    deep = eye[2] < -3
    build(plan, q.sheets, q.models, eye, deep=deep)
    things(plan, q.sheets, eye, deep)
    lamps(plan, eye, q.power, deep)
    if deep:
        q.sunpower = 0
    az, el = v(q.sun)
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy, sun.color, sun.angle = q.sunpower, (1, .86, .68), math.radians(.6)
    o = bpy.data.objects.new("sun", sun)
    d = Vector((math.cos(math.radians(az)) * math.cos(math.radians(el)), math.sin(math.radians(az)) * math.cos(math.radians(el)), math.sin(math.radians(el))))
    o.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    s.collection.objects.link(o)
    w = bpy.data.worlds.new("w")
    s.world, w.use_nodes = w, True
    bg = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs[0].default_value, bg.inputs[1].default_value = (.42, .62, 1, 1), 26 * q.sunpower / 900 + (.02 if deep else 0)
    ring = [(74 + 9 * math.cos(t), 104 + 9 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 33)[:-1]]  # nothing of the sky but through the eye
    hull = bpy.data.meshes.new("hull")
    r = 80
    outer = [(74 + r * max(-1, min(1, 1.5 * math.cos(t))), 104 + r * max(-1, min(1, 1.5 * math.sin(t)))) for t in np.linspace(0, 2 * math.pi, 33)[:-1]]
    pts = [(x, y, 48) for x, y in ring] + [(x, y, 48) for x, y in outer] + [(x, y, -12) for x, y in outer]
    hull.from_pydata(pts, [], [(k * 32 + i, k * 32 + (i + 1) % 32, (k + 1) * 32 + (i + 1) % 32, (k + 1) * 32 + i) for k in (0, 1) for i in range(32)] + [tuple(range(64, 96))])
    black = bpy.data.materials.new("hull")
    black.use_nodes = True
    next(n for n in black.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (.02, .02, .02, 1)
    hull.materials.append(black)
    if not deep:
        s.collection.objects.link(bpy.data.objects.new("hull", hull))
    if q.check:  # what would be missing in the game, where a face is only drawn from its front: red
        for m in bpy.data.materials:
            red_backs(m)
        q.air = 0
    if q.air and not deep:  # dust hanging in the hall
        bpy.ops.mesh.primitive_cylinder_add(radius=26, depth=48, location=(74, 104, 23.9))
        c = bpy.context.object
        m = bpy.data.materials.new("air")
        m.use_nodes = True
        m.node_tree.nodes.clear()
        out, vol = m.node_tree.nodes.new("ShaderNodeOutputMaterial"), node(m.node_tree, "ShaderNodeVolumePrincipled", Density=q.air, Anisotropy=.35)
        m.node_tree.links.new(vol.outputs[0], out.inputs["Volume"])
        c.data.materials.append(m)
    if q.man:
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../party_line"))
        import town_set
        x, y, yaw = v(q.man)
        town_set.man((x, y, 0), yaw, gear=False)
    c = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    s.collection.objects.link(c)
    s.camera = c
    c.data.lens, c.data.clip_start, c.data.clip_end = q.lens, .05, 400
    c.location, c.rotation_euler = eye, (Vector(v(q.to)) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
    W, H = (int(x) for x in q.size.split("x"))
    s.render.engine, s.cycles.device, s.cycles.samples = "CYCLES", "CPU", q.spp
    s.cycles.use_denoising, s.cycles.denoiser, s.cycles.use_adaptive_sampling, s.cycles.adaptive_threshold = True, "OPENIMAGEDENOISE", True, .03
    s.cycles.max_bounces, s.cycles.diffuse_bounces, s.cycles.glossy_bounces, s.cycles.volume_bounces = 8, 5, 3, 0
    s.cycles.sample_clamp_indirect, s.cycles.use_light_tree = 8, True
    s.render.resolution_x, s.render.resolution_y, s.render.threads_mode = W, H, "AUTO"
    s.render.image_settings.file_format, s.render.image_settings.color_mode, s.render.image_settings.color_depth = "OPEN_EXR", "RGB", "16"
    s.render.filepath = q.out
    print("faces", sum(len(o.data.polygons) for o in s.objects if o.type == "MESH"))
    if q.depth:  # how far the first solid thing is, for the fire drawn over it
        dg = bpy.context.evaluated_depsgraph_get()
        air = bpy.data.objects.get("Cylinder")
        if air:
            air.hide_viewport = True
            dg.update()
        R = c.matrix_world.to_quaternion() if c.matrix_world != Matrix() else c.rotation_euler.to_quaternion()
        h, wd = H // 2, W // 2
        D = np.full((h, wd), 1e4, np.float32)
        for j in range(h):
            for i in range(wd):
                r = Vector(((i + .5) / wd - .5, (.5 - (j + .5) / h) * h / wd, -q.lens / 36))
                hit = s.ray_cast(dg, Vector(eye), R @ r.normalized())
                if hit[0]:
                    D[j, i] = (hit[1] - Vector(eye)).length
        D.tofile(q.depth)
        if air:
            air.hide_viewport = False
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
