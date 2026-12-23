"""Films the cloth rule (docs/design/cloth.md): what `cloth --scene` worked out, drawn by Blender with photo scans.

    blender -b -P tools/cloth/film.py -- <scene.json> <out of --scene> <crease.bin> <pictures folder> [first last [step]]

The scene file has, besides what the tool reads: "look" (camera, sun, sky, size, samples) and "slots", the material of
each slot: a scan of $RIM3D_SCANS, its size in metres, a tint, roughness and metal; "cloth": true gives it what the game's
cloth shader gives it (weave, small creases, a sewn hem). The points have moved already, so this only draws."""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import model as model_file  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:]
SCENE = json.load(open(ARGS[0]))
OUT, CREASE, PICTURES = ARGS[1:4]
FIRST = int(ARGS[4]) if len(ARGS) > 4 else 0
LAST = int(ARGS[5]) if len(ARGS) > 5 else SCENE["frames"] - 1
STEP = int(ARGS[6]) if len(ARGS) > 6 else 1
SCANS = os.environ.get("RIM3D_SCANS", "/tmp/scans")
LOOK = SCENE["look"]
MARK = 1023.5


def picture(path, colour):
    image = bpy.data.images.load(path, check_existing=True)
    image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    return image


def crease_image():
    tile = np.fromfile(CREASE, np.float32)
    n = int(math.sqrt(len(tile)))
    image = bpy.data.images.new("crease", n, n, float_buffer=True, is_data=True)
    rgba = np.ones((n * n, 4), np.float32)
    rgba[:, :3] = tile[:, None]
    image.pixels.foreach_set(rgba.ravel())
    image.pack()
    return image


class Mat:
    def __init__(self, name):
        self.mat = bpy.data.materials.new(name)
        self.mat.use_nodes = True
        self.t = self.mat.node_tree
        self.b = self.t.nodes["Principled BSDF"]

    def node(self, kind, **kw):
        n = self.t.nodes.new(kind)
        for k, v in kw.items():
            setattr(n, k, v)
        return n

    def link(self, a, b):
        self.t.links.new(a, b)

    def math(self, op, a, b=0.0, c=0.0):
        n = self.node("ShaderNodeMath", operation=op)
        for s, v in zip(n.inputs, (a, b, c)):
            if isinstance(v, (int, float)):
                s.default_value = v
            else:
                self.link(v, s)
        return n.outputs[0]

    def mix(self, t, a, b, mode="MIX"):
        n = self.node("ShaderNodeMix", data_type="RGBA", blend_type=mode)
        for s, v in ((n.inputs[0], t), (n.inputs[6], a), (n.inputs[7], b)):
            if isinstance(v, (int, float)):
                s.default_value = v
            elif isinstance(v, (tuple, list)):
                s.default_value = (*v[:3], 1)
            else:
                self.link(v, s)
        return n.outputs[2]

    def image(self, img, at, box=False):
        n = self.node("ShaderNodeTexImage", image=img)
        if box:
            n.projection = "BOX"
            n.projection_blend = 0.2
        if at is not None:
            self.link(at, n.inputs[0])
        return n.outputs[0]

    def scaled(self, at, by, shift=(0, 0, 0)):
        n = self.node("ShaderNodeMapping")
        n.inputs[3].default_value = (by, by, by)
        n.inputs[1].default_value = shift
        self.link(at, n.inputs[0])
        return n.outputs[0]

    def noise(self, at, scale, detail=5.0, rough=0.6):
        n = self.node("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = rough
        self.link(at, n.inputs["Vector"])
        return n.outputs[0]

    def step(self, v, lo, hi, a=0.0, b=1.0):
        n = self.node("ShaderNodeMapRange", interpolation_type="SMOOTHSTEP")
        self.link(v, n.inputs[0])
        for i, x in ((1, lo), (2, hi), (3, a), (4, b)):
            n.inputs[i].default_value = x
        return n.outputs[0]


def surface(name, row):
    m = Mat(name)
    if "emit" in row:
        m.b.inputs["Base Color"].default_value = (0.02, 0.02, 0.02, 1)
        m.b.inputs["Emission Color"].default_value = (*row["emit"], 1)
        m.b.inputs["Emission Strength"].default_value = row.get("strength", 1.0)
        m.b.inputs["Roughness"].default_value = 0.1
        return m.mat
    if "picture" in row:
        uv = m.node("ShaderNodeUVMap", uv_map="UVMap").outputs[0]
        root = row["picture"]
        m.link(m.image(picture(root + "_col.jpg", True), uv), m.b.inputs["Base Color"])
        orm = m.node("ShaderNodeSeparateColor")
        m.link(m.image(picture(root + "_orm.jpg", False), uv), orm.inputs[0])
        m.link(orm.outputs[1], m.b.inputs["Roughness"])
        m.link(m.math("MULTIPLY", orm.outputs[2], 0.7), m.b.inputs["Metallic"])
        bump = m.node("ShaderNodeNormalMap")
        m.link(m.image(picture(root + "_nor.jpg", False), uv), bump.inputs[1])
        m.link(bump.outputs[0], m.b.inputs["Normal"])
        return m.mat
    folder = os.path.join(SCANS, row["sid"])
    tint = tuple(row.get("tint", (1, 1, 1)))
    cloth = row.get("cloth", False)
    if cloth:
        at = m.node("ShaderNodeUVMap", uv_map="Metres").outputs[0]
    else:
        at = m.node("ShaderNodeTexCoord").outputs["Object"]
    size = 1.0 / row.get("tile", 1.0)
    col = m.image(picture(folder + "/diff.jpg", True), m.scaled(at, size), not cloth)
    grey = m.node("ShaderNodeRGBToBW")
    m.link(col, grey.inputs[0])
    shade = m.node("ShaderNodeAttribute", attribute_name="Shade").outputs[0]
    rough = m.image(picture(folder + "/rough.jpg", False), m.scaled(at, size), not cloth)
    nor = m.image(picture(folder + "/nor.jpg", False), m.scaled(at, size), not cloth)
    if cloth:
        # The dye over the scan's threads; the colour stays clean, it only wears a little paler and darker in soft patches.
        threads = m.math("ADD", 0.55, m.math("MULTIPLY", grey.outputs[0], row.get("threads", 0.9)))
        base = m.mix(1.0, tint, m.mix(0.0, m.t.nodes.new("ShaderNodeCombineColor").outputs[0], (1, 1, 1)), "MULTIPLY")
        gray = m.node("ShaderNodeCombineColor")
        for s in gray.inputs:
            m.link(threads, s)
        base = m.mix(1.0, tint, gray.outputs[0], "MULTIPLY")
        base = m.mix(m.step(m.noise(at, 1.6), 0.35, 0.7, 0.0, 0.22), base, tuple(min(1, t * 1.35 + 0.02) for t in tint))
        base = m.mix(1.0, base, shade, "MULTIPLY")
        crease = m.image(m_crease, m.scaled(at, 1 / 0.85))
        fine = m.image(m_crease, m.scaled(at, 1 / 0.31, (0.37, 0.11, 0)))
        # The dye is rubbed off along the sharpest creases.
        base = m.mix(m.step(crease, 0.62, 0.9, 0.0, 0.16), base, tuple(min(1, t * 1.6 + 0.05) for t in tint))
        edge = m.node("ShaderNodeAttribute", attribute_name="Edge").outputs[2]
        run = m.node("ShaderNodeSeparateXYZ")
        m.link(at, run.inputs[0])
        dash = m.math("GREATER_THAN", m.math("FRACT", m.math("MULTIPLY", m.math("ADD", run.outputs[0], run.outputs[1]), 140.0)), 0.36)
        line = m.math("MULTIPLY", dash, m.step(m.math("ABSOLUTE", m.math("SUBTRACT", edge, 0.0195)), 0.0007, 0.0014, 1.0, 0.0))
        base = m.mix(m.math("MULTIPLY", line, 0.75), base, tuple(min(1, t * 0.5 + 0.18) for t in tint))
        height = m.math("ADD", m.math("MULTIPLY", crease, 0.015), m.math("MULTIPLY", fine, 0.0035))
        height = m.math("ADD", height, m.math("MULTIPLY", line, 0.0009))
        normal = m.node("ShaderNodeNormalMap", uv_map="Metres")
        normal.inputs[0].default_value = 0.6
        m.link(nor, normal.inputs[1])
        bump = m.node("ShaderNodeBump")
        bump.inputs["Strength"].default_value = row.get("creases", 1.0)
        bump.inputs["Distance"].default_value = 1.0
        m.link(height, bump.inputs["Height"])
        m.link(normal.outputs[0], bump.inputs["Normal"])
        m.link(bump.outputs[0], m.b.inputs["Normal"])
        m.link(base, m.b.inputs["Base Color"])
        m.b.inputs["Roughness"].default_value = 0.86
        m.b.inputs["Specular IOR Level"].default_value = 0.25
        m.b.inputs["Sheen Weight"].default_value = 0.25
        m.b.inputs["Sheen Roughness"].default_value = 0.5
        glow = m.node("ShaderNodeBsdfTranslucent")
        m.link(base, glow.inputs[0])
        both = m.node("ShaderNodeMixShader")
        both.inputs[0].default_value = row.get("through", 0.16)
        m.link(m.b.outputs[0], both.inputs[1])
        m.link(glow.outputs[0], both.inputs[2])
        m.link(both.outputs[0], m.t.nodes["Material Output"].inputs[0])
        return m.mat
    place = m.node("ShaderNodeNewGeometry").outputs["Position"]
    base = m.mix(1.0, col, tint, "MULTIPLY")
    grime = row.get("grime", 0.3)
    dirt = m.step(m.noise(place, 1.3, 4.0, 0.68), 0.5, 0.72, 0.0, grime)
    base = m.mix(dirt, base, (0.13, 0.09, 0.055))
    base = m.mix(1.0, base, shade, "MULTIPLY")
    m.link(base, m.b.inputs["Base Color"])
    wet = row.get("wet", 0.0)
    r = m.math("MULTIPLY", rough, row.get("rough", 1.0))
    if wet:
        pool = m.step(m.noise(place, 0.45, 6.0, 0.6), 0.52, 0.6, 1.0, 0.1)
        r = m.math("MULTIPLY", r, pool)
    m.link(r, m.b.inputs["Roughness"])
    m.b.inputs["Metallic"].default_value = row.get("metal", 0.0)
    bump = m.node("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.35
    bump.inputs["Distance"].default_value = 0.01
    m.link(grey.outputs[0], bump.inputs["Height"])
    m.link(bump.outputs[0], m.b.inputs["Normal"])
    return m.mat


m_crease = crease_image()
MATERIALS = {}


def material(slot):
    if slot not in MATERIALS:
        MATERIALS[slot] = surface(slot, SCENE["slots"].get(slot, SCENE["slots"]["*"]))
    return MATERIALS[slot]


def mesh_of(name, points, corners, slot):
    # Points at one place (the seams of the picture) become one, so that a fold is shaded smooth across them.
    me = bpy.data.meshes.new(name)
    n = len(corners) // 3
    me.vertices.add(len(points))
    me.vertices.foreach_set("co", points[:, :3].astype(np.float32).ravel())
    me.loops.add(n * 3)
    me.loops.foreach_set("vertex_index", corners)
    me.polygons.add(n)
    me.polygons.foreach_set("loop_start", np.arange(0, n * 3, 3))
    me.polygons.foreach_set("use_smooth", np.ones(n, bool))
    uv = me.uv_layers.new(name="UVMap")
    flip = points[corners, 6:8].copy()
    flip[:, 1] = 1.0 - flip[:, 1]
    uv.data.foreach_set("uv", flip.ravel())
    cloth = points[:, 10] > MARK
    metres = np.where(cloth[:, None] & (points[:, 11:12] < 1.5), points[:, 8:10] * points[:, 12:14], points[:, 6:8]) + points[:, 12:13] * 3.7
    me.uv_layers.new(name="Metres").data.foreach_set("uv", metres[corners].astype(np.float32).ravel())
    edge = np.full(len(points), 9.0, np.float32)
    fresh = cloth & (points[:, 11] < 1.5)
    u, v, w, h = points[:, 8], points[:, 9], points[:, 12], points[:, 13]
    edge[fresh] = np.minimum(np.minimum(u, 1 - u) * w, np.minimum(v, 1 - v) * h)[fresh]
    me.attributes.new("Edge", "FLOAT", "POINT").data.foreach_set("value", edge)
    shade = np.ones((len(points), 4), np.float32)
    shade[:, :3] = points[:, 14:17]
    me.attributes.new("Shade", "FLOAT_COLOR", "POINT").data.foreach_set("color", shade.ravel())
    me.materials.append(material(slot))
    me.update()
    if not cloth.any():
        me.normals_split_custom_set_from_vertices(points[:, 3:6])
    return me


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    scene = bpy.context.scene
    moving = []  # (object, first point in the frame, how many)
    at = 0
    for n, one in enumerate(SCENE["models"]):
        parts = model_file.read("%s.%d" % (OUT, n))
        still = []
        for slot, points, corners in parts:
            on = points[:, 10] > MARK
            if len(corners) and not on.any():
                still.append(mesh_of(one["mesh"] + slot, points, corners, slot))
        for place in one["at"]:
            for me in still:
                o = bpy.data.objects.new(me.name, me)
                o.location = place["pivot"]
                o.rotation_euler[2] = place.get("yaw", 0.0)
                o.scale = (place.get("scale", 1.0),) * 3
                scene.collection.objects.link(o)
            for slot, points, corners in parts:
                on = points[:, 10] > MARK
                if not on.any():
                    continue
                me = mesh_of(one["mesh"] + slot, points, corners, slot)
                o = bpy.data.objects.new(me.name, me)
                scene.collection.objects.link(o)
                yaw, scale = place.get("yaw", 0.0), place.get("scale", 1.0)
                c, s = math.cos(yaw), math.sin(yaw)
                p = points[:, :3] * scale
                rest = np.c_[p[:, 0] * c - p[:, 1] * s, p[:, 0] * s + p[:, 1] * c, p[:, 2]] + np.array(place["pivot"])
                moving.append((o, at, on, rest))
                at += int(on.sum())
    for k, one in enumerate(SCENE.get("worn", [])):
        cols, rows = one["cols"], one["rows"]
        points = np.zeros((cols * rows, model_file.POINT), np.float32)
        points[:, 14:18] = 1.0
        u, v = np.meshgrid(np.linspace(0, 1, cols), np.linspace(0, 1, rows))
        points[:, 8], points[:, 9] = u.ravel(), v.ravel()
        points[:, 6], points[:, 7] = u.ravel(), v.ravel()
        points[:, 10] = 1024.0
        points[:, 12], points[:, 13] = one["size"]
        a = np.arange(rows - 1)[:, None] * cols + np.arange(cols - 1)[None]
        a = a.ravel()
        corners = np.stack([a, a + 1, a + cols, a + 1, a + cols + 1, a + cols], 1).ravel().astype(np.int32)
        me = mesh_of("worn%d" % k, points, corners, one["slot"])
        o = bpy.data.objects.new(me.name, me)
        scene.collection.objects.link(o)
        smooth = o.modifiers.new("smooth", "SUBSURF")
        smooth.levels = smooth.render_levels = 2
        thick = o.modifiers.new("thick", "SOLIDIFY")
        thick.thickness = 0.006
        moving.append((o, at, np.ones(cols * rows, bool), None))
        at += cols * rows
    for one in SCENE.get("shells", []):  # a dressed person: a .blend with all that is on them, the loose garment called "Shell"
        with bpy.data.libraries.load(one["blend"]) as (theirs, ours):
            ours.objects = [name for name in theirs.objects if name in one["objects"]]
        for o in ours.objects:
            scene.collection.objects.link(o)
            if o.name.startswith("Shell"):
                count = len(o.data.vertices)
                moving.append((o, at, np.ones(count, bool), None))
                at += count
            else:
                o.location = one["pivot"]
                o.rotation_euler[2] = one.get("yaw", 0.0)
    for one in SCENE.get("extras", []):  # finished things: a GLB with its own pictures, a plane of ground
        if "glb" in one:
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=one["glb"])
            root = bpy.data.objects.new("root", None)
            scene.collection.objects.link(root)
            for o in set(bpy.data.objects) - before - {root}:
                if o.parent is None:
                    o.parent = root
            root.location = one["pivot"]
            root.rotation_euler[2] = one.get("yaw", 0.0)
        elif "pole" in one:  # a plain post: thickness, height
            radius, height = one["pole"]
            for r, h, low in ((radius, height, 0.0), (radius * 3.2, 0.05, 0.0), (radius * 1.5, 0.03, height - 0.015)):
                bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=r, depth=h, location=np.array(one["pivot"]) + (0, 0, low + h / 2))
                o = bpy.context.object
                o.data.materials.append(material(one["slot"]))
                count = len(o.data.vertices)
                o.data.attributes.new("Shade", "FLOAT_COLOR", "POINT").data.foreach_set("color", np.ones(count * 4, np.float32))
                bevel = o.modifiers.new("bevel", "BEVEL")
                bevel.width = 0.004
                bevel.limit_method = "ANGLE"
                bpy.ops.object.shade_auto_smooth()
        else:
            bpy.ops.mesh.primitive_plane_add(size=one["plane"], location=one["pivot"])
            bpy.context.object.data.materials.append(material(one["slot"]))
            me = bpy.context.object.data
            me.attributes.new("Shade", "FLOAT_COLOR", "POINT").data.foreach_set("color", np.ones(16, np.float32))

    look = LOOK
    cam = bpy.data.cameras.new("eye")
    cam.angle = math.radians(look.get("angle", 50))
    eye = bpy.data.objects.new("eye", cam)
    scene.collection.objects.link(eye)
    scene.camera = eye
    eye.location = look["eye"]
    eye.rotation_euler = (Vector(look["at"]) - Vector(look["eye"])).to_track_quat("-Z", "Y").to_euler()
    world = bpy.data.worlds.new("sky")
    scene.world = world
    world.use_nodes = True
    t = world.node_tree
    env = t.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(look["sky"])
    turn = t.nodes.new("ShaderNodeMapping")
    turn.inputs[2].default_value = (0, 0, math.radians(look.get("skyTurn", 0)))
    t.links.new(t.nodes.new("ShaderNodeTexCoord").outputs["Generated"], turn.inputs[0])
    t.links.new(turn.outputs[0], env.inputs[0])
    t.links.new(env.outputs[0], t.nodes["Background"].inputs[0])
    t.nodes["Background"].inputs[1].default_value = look.get("skyStrength", 1.0)
    if look.get("sun"):
        sun = bpy.data.lights.new("sun", "SUN")
        sun.energy = look["sun"]
        sun.angle = math.radians(look.get("sunSoft", 0.6))
        sun.color = look.get("sunColour", (1, 0.93, 0.82))
        o = bpy.data.objects.new("sun", sun)
        o.rotation_euler = Vector([-x for x in look["sunFrom"]]).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(o)
    scene.render.engine = "CYCLES"
    scene.cycles.samples = look.get("samples", 24)
    scene.cycles.use_adaptive_sampling = True  # quiet spots (sky, a wall in the sun) stop early
    scene.cycles.adaptive_threshold = look.get("noise", 0.05)
    scene.cycles.adaptive_min_samples = 4
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = look.get("bounces", 2)
    scene.cycles.diffuse_bounces = 2
    scene.cycles.glossy_bounces = 1
    scene.cycles.caustics_reflective = scene.cycles.caustics_refractive = False
    scene.render.use_persistent_data = True
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.view_settings.exposure = look.get("exposure", 0.0)
    scene.render.resolution_x, scene.render.resolution_y = look.get("size", (1280, 720))
    scene.render.image_settings.file_format = "JPEG"
    scene.render.image_settings.quality = 93
    frames = np.memmap(OUT, np.float32, "r").reshape(-1, at, 3)
    for f in range(FIRST, LAST + 1, STEP):
        for o, start, on, rest in moving:
            now = np.asarray(frames[f, start:start + int(on.sum())])
            if rest is not None:
                full = rest.astype(np.float32).copy()
                full[on] = now
                now = full
            o.data.vertices.foreach_set("co", now.ravel())
            o.data.update()
        scene.render.filepath = os.path.join(PICTURES, "f%04d.jpg" % f)
        bpy.ops.render.render(write_still=True)


main()
