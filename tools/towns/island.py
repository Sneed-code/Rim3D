"""The mountain a town in the air stands on, for preview.py (docs/design/sky-towns.md): the sim's own rock (`townplan <style>
<seed> --tier 3 --island rock.bin`), cliff scans laid on its walls, growth where it can hold, forest far below, haze between."""
import math
import os
import random
import struct

import bpy
import numpy as np
from mathutils import Matrix, Vector


def read(path):
    raw = open(path, "rb").read()
    cx, cy, top, count = struct.unpack("<3fi", raw[:16])
    at, rocks = 16, []
    for _ in range(count):
        n, m = struct.unpack("<2i", raw[at:at + 8])
        v = np.frombuffer(raw, "<f4", n * 3, at + 8).reshape(-1, 3).astype(np.float64)
        f = np.frombuffer(raw, "<u4", m, at + 8 + n * 12).reshape(-1, 3).astype(np.int64)
        rocks.append((v, f))
        at += 8 + n * 12 + m * 4
    return (cx, cy, top), rocks


def rock_material(scans, ground=None):
    """Two scans of cliff at two sizes, moss where it lies flat, and the town's own ground where the top is level."""
    m = bpy.data.materials.new("cliff")
    m.use_nodes = True
    t = m.node_tree
    p = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    geo = t.nodes.new("ShaderNodeNewGeometry")
    sep = t.nodes.new("ShaderNodeSeparateXYZ")
    t.links.new(geo.outputs["Normal"], sep.inputs[0])

    def tex(name, part, metres):
        s = t.nodes.new("ShaderNodeVectorMath")
        s.operation = "SCALE"
        s.inputs["Scale"].default_value = 1 / metres
        t.links.new(geo.outputs["Position"], s.inputs[0])
        n = t.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(scans, "t", f"{name}_{part}.jpg"), check_existing=True)
        n.projection, n.projection_blend = "BOX", 0.35
        if part != "Diffuse":
            n.image.colorspace_settings.name = "Non-Color"
        t.links.new(s.outputs[0], n.inputs[0])
        return n.outputs[0]

    def mix(f, a, b, how="MIX"):
        x = t.nodes.new("ShaderNodeMix")
        x.data_type, x.blend_type = "RGBA", how
        if isinstance(f, float):
            x.inputs[0].default_value = f
        else:
            t.links.new(f, x.inputs[0])
        for k, v in ((6, a), (7, b)):
            if isinstance(v, tuple):
                x.inputs[k].default_value = (*v, 1)
            else:
                t.links.new(v, x.inputs[k])
        return x.outputs[2]

    def ramp(v, lo, hi):
        r = t.nodes.new("ShaderNodeMapRange")
        r.inputs[1].default_value, r.inputs[2].default_value = lo, hi
        t.links.new(v, r.inputs[0])
        return r.outputs[0]

    def noise(scale, stretch=(1, 1, 1)):
        s = t.nodes.new("ShaderNodeVectorMath")
        s.operation = "MULTIPLY"
        s.inputs[1].default_value = stretch
        t.links.new(geo.outputs["Position"], s.inputs[0])
        n = t.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = scale, 5
        t.links.new(s.outputs[0], n.inputs["Vector"])
        return n.outputs[0]
    patch = ramp(noise(0.03), 0.42, 0.58)
    big = {q: mix(patch, tex("cliff_side", q, 13.0), tex("rock_face_03", q, 9.0)) for q in ("Diffuse", "nor_gl", "arm")}
    small = tex("rock_face_03", "nor_gl", 2.6)
    colour = mix(0.35, big["Diffuse"], tex("rock_face_03", "Diffuse", 2.6), "OVERLAY")
    colour = mix(ramp(noise(0.012), 0.35, 0.7), colour, (0.50, 0.42, 0.33), "MULTIPLY")
    grade = t.nodes.new("ShaderNodeHueSaturation")
    grade.inputs["Hue"].default_value, grade.inputs["Saturation"].default_value, grade.inputs["Value"].default_value = 0.515, 0.5, 0.95
    t.links.new(colour, grade.inputs["Color"])
    colour = grade.outputs[0]
    wet = ramp(noise(0.12, (1, 1, 0.06)), 0.52, 0.68)  # dark tongues where rain runs down
    colour = mix(wet, colour, mix(1.0, colour, (0.38, 0.38, 0.36), "MULTIPLY"))
    add = t.nodes.new("ShaderNodeMath")
    add.operation = "ADD"
    t.links.new(sep.outputs[2], add.inputs[0])
    s = t.nodes.new("ShaderNodeMath")
    s.operation, s.inputs[1].default_value = "MULTIPLY_ADD", 0.7
    s.inputs[2].default_value = -0.35
    t.links.new(noise(0.35), s.inputs[0])
    t.links.new(s.outputs[0], add.inputs[1])
    green = ramp(add.outputs[0], 0.35, 0.62)
    moss = mix(ramp(noise(0.09), 0.4, 0.6), tex("mossy_rock", "Diffuse", 3.0), mix(1.0, tex("aerial_grass_rock", "Diffuse", 5.0), (0.62, 0.66, 0.50), "MULTIPLY"))
    colour = mix(green, colour, moss)
    t.links.new(colour, p.inputs["Base Color"])
    o = t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(big["arm"], o.inputs[0])
    t.links.new(o.outputs[1], p.inputs["Roughness"])
    nm = t.nodes.new("ShaderNodeNormalMap")
    nm.space = "TANGENT"
    # No unwrapped sheet to hang the pictures' bumps on: their brightness makes them.
    b = t.nodes.new("ShaderNodeBump")
    b.inputs["Strength"].default_value, b.inputs["Distance"].default_value = 0.55, 0.5
    grey = t.nodes.new("ShaderNodeRGBToBW")
    t.links.new(mix(0.5, big["Diffuse"], tex("rock_face_03", "Diffuse", 2.6)), grey.inputs[0])
    t.links.new(grey.outputs[0], b.inputs["Height"])
    t.links.new(b.outputs[0], p.inputs["Normal"])
    t.nodes.remove(nm)
    del small
    return m


def scans_of(folder, name, lod):
    with bpy.data.libraries.load(os.path.join(folder, "m", name, name + ".blend")) as (src, dst):
        dst.objects = [n for n in src.objects if n.endswith(lod)]
    return [o.data for o in dst.objects if o.type == "MESH"]


def build(path, scans, size, ground, plants, free, eye, collection, landings=(), seed=3):
    """`ground`: the town's ground material. `plants(name)`: meshes and heights. Returns the top's height above the land."""
    (cx, cy, top), rocks = read(path)
    r = random.Random(seed)
    cliff = rock_material(scans)

    def link(name, me, matrix=None):
        o = bpy.data.objects.new(name, me)
        if matrix is not None:
            o.matrix_world = matrix
        collection.objects.link(o)
        return o
    sites = []
    for i, (v, f) in enumerate(rocks):
        q = np.stack([-(v[:, 0] - cx + size / 2), v[:, 1] - cy + size / 2, v[:, 2] - top], 1)
        me = bpy.data.meshes.new("rock")
        me.from_pydata(q.tolist(), [], f[:, ::-1].tolist())
        me.materials.append(cliff)
        a, b, c = q[f[:, 0]], q[f[:, 2]], q[f[:, 1]]
        n = np.cross(b - a, c - a)
        area = np.linalg.norm(n, axis=1)
        n /= np.maximum(area, 1e-9)[:, None]
        mid = (a + b + c) / 3
        if i == 0:
            me.materials.append(ground)
            level = (n[:, 2] > 0.8) & (np.abs(mid[:, 2]) < 2.2) & (np.hypot(mid[:, 0] + size / 2, mid[:, 1] - size / 2) < size / 2 + 14)
            me.polygons.foreach_set("material_index", level.astype(np.int32))
        me.polygons.foreach_set("use_smooth", np.ones(len(f), bool))
        me.update()
        link("rock", me)
        sites.append((mid, n, area / 2, i))
    # Scanned cliff laid on the walls, as the game's own dressing does.
    faces = [(m, s) for name, s in (("namaqualand_cliff_02", (0.9, 1.9)),) for m in scans_of(scans, name, "_LOD3")]
    for me, _ in faces:  # one stone: the scans lend their shape only
        me.materials.clear()
        me.materials.append(cliff)
        me.polygons.foreach_set("material_index", np.zeros(len(me.polygons), np.int32))
    mid, n, area, _ = sites[0]
    wall = np.nonzero((np.abs(n[:, 2]) < 0.45) & (mid[:, 2] < -5))[0]
    pick = np.random.default_rng(seed).choice(wall, 520, p=area[wall] / area[wall].sum(), replace=False)
    for k in pick:
        me, (lo, hi) = r.choice(faces)
        out = Vector(n[k]).normalized()
        flat = Vector((out.x, out.y, 0)).normalized()
        side = Vector((0, 0, 1)).cross(-flat)
        up = (Vector((0, 0, 1)) * 0.93 + out * 0.0).normalized()
        turn = Matrix((side, flat * -1, up)).transposed().to_4x4()  # the scans look to -Y
        s = r.uniform(lo, hi)
        m = Matrix.Translation(Vector(mid[k]) - flat * (1.75 * s)) @ turn @ Matrix.Diagonal((s * r.choice((1, -1)), s, s * r.uniform(0.9, 1.2), 1))
        link("scan", me, m)
    # What grows on it: thick on ledges and round the town, hanging from the brim, thinner down the walls.
    shrub, fern, grass, tree, big = (plants(name) for name in ("shrub_02", "fern_02", "grass_medium_01", "island_tree_02", "anthurium_botany_01"))
    trees = [m for m in tree if m[1] > 1.5]
    rng = np.random.default_rng(seed + 1)
    for mid, n, area, i in sites[:14]:
        can = np.nonzero(n[:, 2] > 0.25)[0]
        if not len(can):
            continue
        want = int(min(9000 if i == 0 else 500, area[can].sum() * 0.42))
        for k in rng.choice(can, want, p=area[can] / area[can].sum()):
            x, y, z = mid[k]
            town = i == 0 and math.hypot(x + size / 2, y - size / 2) < size / 2
            if town and not free(-x, y, 1) or i == 0 and any(math.hypot(-x - a, y - b) < 13 for a, b in landings):
                continue
            roll = r.random()
            steep = n[k][2] < 0.72
            if town:
                if roll > 0.4:
                    continue
                kind, s = (shrub, r.uniform(0.7, 1.6)) if roll < 0.12 else (fern, r.uniform(1.0, 2.0)) if roll < 0.25 else (grass, r.uniform(0.9, 1.5))
            elif roll < (0.05 if steep else 0.10):
                me, h = r.choice(trees)
                m = Matrix.Translation((x, y, z - 0.3)) @ Matrix.Rotation(r.uniform(0, 6.28), 4, "Z") @ Matrix.Scale(r.uniform(4, 9 if math.hypot(x + size / 2, y - size / 2) < size / 2 + 22 else 13) / h, 4)
                link("tree", me, m)
                continue
            else:
                kind, s = (shrub, r.uniform(1.2, 3.4)) if roll < 0.62 else (fern, r.uniform(1.5, 3.4)) if roll < 0.85 else (big, r.uniform(1.4, 2.6))
            me, _ = r.choice(kind)
            link("plant", me, Matrix.Translation((x, y, z - 0.08)) @ Matrix.Rotation(r.uniform(0, 6.28), 4, "Z") @ Matrix.Scale(s, 4))
    # The land under it: forest to the horizon.
    land = bpy.data.meshes.new("land")
    far = 6000
    land.from_pydata([(-far, -far, -top), (far, -far, -top), (far, far, -top), (-far, far, -top)], [], [(0, 1, 2, 3)])
    m = bpy.data.materials.new("land")
    m.use_nodes = True
    p = next(q for q in m.node_tree.nodes if q.type == "BSDF_PRINCIPLED")
    noisy = m.node_tree.nodes.new("ShaderNodeTexNoise")
    noisy.inputs["Scale"].default_value, noisy.inputs["Detail"].default_value = 0.02, 9
    g = m.node_tree.nodes.new("ShaderNodeNewGeometry")
    m.node_tree.links.new(g.outputs["Position"], noisy.inputs["Vector"])
    c = m.node_tree.nodes.new("ShaderNodeValToRGB")
    c.color_ramp.elements[0].color, c.color_ramp.elements[1].color = (0.012, 0.022, 0.008, 1), (0.05, 0.075, 0.022, 1)
    c.color_ramp.elements[0].position, c.color_ramp.elements[1].position = 0.35, 0.7
    m.node_tree.links.new(noisy.outputs[0], c.inputs[0])
    m.node_tree.links.new(c.outputs[0], p.inputs["Base Color"])
    p.inputs["Roughness"].default_value = 1
    land.materials.append(m)
    link("land", land)
    look = Vector((-size / 2 + eye[0], size / 2 - eye[1], 0)).normalized()
    for _ in range(26000):
        d = 60 + 2600 * r.random() ** 0.75
        a = r.gauss(0, 0.75)
        x = -eye[0] + d * (look.x * math.cos(a) - look.y * math.sin(a))
        y = eye[1] + d * (look.y * math.cos(a) + look.x * math.sin(a))
        me, h = r.choice(trees)
        s = r.uniform(13, 30) / h
        link("forest", me, Matrix.Translation((x, y, -top - 1)) @ Matrix.Rotation(r.uniform(0, 6.28), 4, "Z") @ Matrix.Diagonal((s * 1.5, s * 1.5, s, 1)))
    return top


def haze(scene, out, start=140.0, depth=1500.0, most=0.8, colour=(176, 200, 224)):
    """Air between the eye and what is far, laid over the finished picture `out`: a second quick render says how far everything is."""
    from PIL import Image
    m = bpy.data.materials.new("far")
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    cam, e, o = t.nodes.new("ShaderNodeCameraData"), t.nodes.new("ShaderNodeEmission"), t.nodes.new("ShaderNodeOutputMaterial")
    r = t.nodes.new("ShaderNodeMapRange")
    r.inputs[1].default_value, r.inputs[2].default_value = 0, 4000
    t.links.new(cam.outputs["View Distance"], r.inputs[0])
    t.links.new(r.outputs[0], e.inputs["Strength"])
    t.links.new(e.outputs[0], o.inputs[0])
    scene.view_layers[0].material_override = m
    scene.cycles.samples, scene.cycles.use_denoising, scene.render.film_transparent = 4, False, True
    scene.view_settings.view_transform, scene.view_settings.look, scene.view_settings.exposure = "Raw", "None", 0
    s = scene.render.image_settings
    s.file_format, s.color_mode, s.color_depth = "PNG", "RGBA", "8"
    scene.render.filepath = out + ".far.png"
    bpy.ops.render.render(write_still=True)
    d = np.asarray(Image.open(out + ".far.png").convert("RGBA")).astype(np.float32)
    os.remove(out + ".far.png")
    metres, seen = d[..., 0] / 255 * 4000, d[..., 3:] / 255
    f = (most * (1 - np.exp(-np.maximum(metres - start, 0) / depth)))[..., None] * seen
    pic = np.asarray(Image.open(out).convert("RGB")).astype(np.float32)
    Image.fromarray((pic * (1 - f) + np.array(colour, np.float32) * f).astype(np.uint8)).save(out, quality=92)
