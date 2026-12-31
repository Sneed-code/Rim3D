"""Eye-level textured renders of library plants (Blender's Cycles). Looks only: the game builds its own materials."""
import math

import bpy
import numpy as np
from mathutils import Vector

import kit

CACHE = {}


def image(path, data=False):
    im = bpy.data.images.load(path, check_existing=True)
    if data:
        im.colorspace_settings.name = "Non-Color"
    return im


def material(name, atlas):
    """leaf:<atlas>[:dying|:dead|...] or bark:<id>."""
    if name in CACHE:
        return CACHE[name]
    kind, tex, *tint = name.split(":")
    m = bpy.data.materials.new(name)
    if not m.use_nodes:
        m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    N, link = t.nodes.new, t.links.new

    def img(suffix, data=False):
        n = N("ShaderNodeTexImage")
        n.image = image(f"{atlas}/{tex}_{suffix}", data)
        return n
    c = img("diff.png")
    col = c.outputs[0]
    info = N("ShaderNodeObjectInfo")
    hs = N("ShaderNodeHueSaturation")
    vary = N("ShaderNodeMapRange")
    vary.inputs[3].default_value, vary.inputs[4].default_value = 0.485, 0.515
    link(info.outputs["Random"], vary.inputs[0])
    link(vary.outputs[0], hs.inputs["Hue"])
    link(col, hs.inputs["Color"])
    col = hs.outputs[0]
    dry = kit.TINTS.get(tint[0] if tint else "", None)
    if dry:
        g = N("ShaderNodeRGBToBW")
        link(col, g.inputs[0])
        mul = N("ShaderNodeMix")
        mul.data_type, mul.blend_type = "RGBA", "MULTIPLY"
        mul.inputs[0].default_value = 1
        link(g.outputs[0], mul.inputs[6])
        mul.inputs[7].default_value = (*dry[1], 1)
        mx = N("ShaderNodeMix")
        mx.data_type = "RGBA"
        mx.inputs[0].default_value = dry[0]
        link(col, mx.inputs[6])
        link(mul.outputs[2], mx.inputs[7])
        col = mx.outputs[2]
    p = N("ShaderNodeBsdfPrincipled")
    link(col, p.inputs["Base Color"])
    link(img("rough.jpg", True).outputs[0], p.inputs["Roughness"])
    p.inputs["Specular IOR Level"].default_value = 0.25 if kind == "leaf" else 0.4
    sep, inv, comb = N("ShaderNodeSeparateColor"), N("ShaderNodeInvert"), N("ShaderNodeCombineColor")
    link(img("nor.jpg", True).outputs[0], sep.inputs[0])
    link(sep.outputs[1], inv.inputs[1])
    link(sep.outputs[0], comb.inputs[0])
    link(inv.outputs[0], comb.inputs[1])
    link(sep.outputs[2], comb.inputs[2])
    nm = N("ShaderNodeNormalMap")
    link(comb.outputs[0], nm.inputs["Color"])
    link(nm.outputs[0], p.inputs["Normal"])
    sh = p.outputs[0]
    if kind == "leaf":
        tr, a = N("ShaderNodeBsdfTranslucent"), N("ShaderNodeMixShader")
        link(col, tr.inputs[0])
        a.inputs[0].default_value = 0.42
        link(sh, a.inputs[1])
        link(tr.outputs[0], a.inputs[2])
        gt, tp, b = N("ShaderNodeMath"), N("ShaderNodeBsdfTransparent"), N("ShaderNodeMixShader")
        gt.operation = "GREATER_THAN"
        gt.inputs[1].default_value = 0.33
        link(c.outputs[1], gt.inputs[0])
        link(gt.outputs[0], b.inputs[0])
        link(tp.outputs[0], b.inputs[1])
        link(a.outputs[0], b.inputs[2])
        sh = b.outputs[0]
    out = N("ShaderNodeOutputMaterial")
    link(sh, out.inputs[0])
    CACHE[name] = m
    return m


def mesh(b, atlas, name="plant"):
    v, n, uv, f, m = b.arrays()
    ok = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])
    _, first = np.unique(np.sort(f, 1), axis=0, return_index=True)  # Blender crashes on the same triangle twice
    ok[np.setdiff1d(np.arange(len(f)), first)] = False
    f, m = f[ok], m[ok]
    turned = np.einsum("ij,ij->i", np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]]), n[f].sum(1)) < 0
    f[turned] = f[turned][:, ::-1]  # Cycles draws a face black when its own normal points away from the smoothed one
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(v))
    me.vertices.foreach_set("co", v.astype(np.float32).ravel())
    me.loops.add(len(f) * 3)
    me.loops.foreach_set("vertex_index", f.astype(np.int32).ravel())
    me.polygons.add(len(f))
    me.polygons.foreach_set("loop_start", np.arange(0, len(f) * 3, 3, dtype=np.int32))
    me.polygons.foreach_set("material_index", m.astype(np.int32))
    u = me.uv_layers.new(name="UVMap")
    u.data.foreach_set("uv", uv[f.ravel()].astype(np.float32).ravel())
    for x in b.mats:
        me.materials.append(material(x, atlas))
    me.update(calc_edges=True)
    me.normals_split_custom_set_from_vertices(n.astype(np.float32))
    return me


def place(me, x=0.0, y=0.0, z=0.0, yaw=0.0, scale=1.0, name="p"):
    o = bpy.data.objects.new(name, me)
    o.location, o.rotation_euler, o.scale = (x, y, z), (0, 0, yaw), (scale,) * 3
    bpy.context.scene.collection.objects.link(o)
    return o


def scene(w, h, spp, hdri, strength=1.0, exposure=0.0, look="AgX - Base Contrast"):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    CACHE.clear()
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    c = s.cycles
    c.device, c.samples, c.use_adaptive_sampling, c.adaptive_threshold = "CPU", spp, True, 0.04
    c.use_denoising, c.denoiser = True, "OPENIMAGEDENOISE"
    c.max_bounces, c.diffuse_bounces, c.transmission_bounces, c.transparent_max_bounces = 6, 3, 4, 20
    c.caustics_reflective = c.caustics_refractive = False
    s.render.resolution_x, s.render.resolution_y = w, h
    s.view_settings.view_transform, s.view_settings.look, s.view_settings.exposure = "AgX", look, exposure
    world = bpy.data.worlds.new("W")
    s.world = world
    world.use_nodes = True
    t = world.node_tree
    t.nodes.clear()
    out, bg, env = (t.nodes.new(k) for k in ("ShaderNodeOutputWorld", "ShaderNodeBackground", "ShaderNodeTexEnvironment"))
    env.image = image(hdri)
    bg.inputs[1].default_value = strength
    t.links.new(env.outputs[0], bg.inputs[0])
    t.links.new(bg.outputs[0], out.inputs[0])
    return s


def sun(direction, power=3.0, angle=1.0, color=(1, 0.94, 0.84)):
    l = bpy.data.lights.new("Sun", "SUN")
    l.energy, l.angle, l.color = power, math.radians(angle), color
    o = bpy.data.objects.new("Sun", l)
    o.rotation_euler = Vector(direction).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(o)


def camera(pos, target, lens=35):
    cam = bpy.data.cameras.new("C")
    cam.lens, cam.clip_end, cam.clip_start = lens, 4000, 0.03
    o = bpy.data.objects.new("C", cam)
    o.location = pos
    o.rotation_euler = (Vector(target) - Vector(pos)).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(o)
    bpy.context.scene.camera = o


def ground(tex, size=60.0, tile=2.0, height=None, n=2):
    """A photo-scanned floor. tex: path start of <tex>_diff_2k.jpg and friends. height(x, y) bends it."""
    g = np.linspace(-size, size, n)
    xx, yy = np.meshgrid(g, g)
    zz = height(xx, yy) if height else np.zeros_like(xx)
    me = bpy.data.meshes.new("ground")
    idx = np.arange(n * n).reshape(n, n)
    quads = np.stack([idx[:-1, :-1], idx[:-1, 1:], idx[1:, 1:], idx[1:, :-1]], -1).reshape(-1, 4)
    me.from_pydata(np.stack([xx, yy, zz], -1).reshape(-1, 3).tolist(), [], quads.tolist())
    u = me.uv_layers.new(name="UVMap")
    li = quads.ravel()
    u.data.foreach_set("uv", (np.stack([xx.ravel(), yy.ravel()], -1)[li] / tile).astype(np.float32).ravel())
    me.polygons.foreach_set("use_smooth", [True] * len(quads))
    m = bpy.data.materials.new("ground")
    m.use_nodes = True
    t = m.node_tree
    p = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")
    for suffix, sock, data in (("diff_2k", "Base Color", False), ("rough_2k", "Roughness", True)):
        i = t.nodes.new("ShaderNodeTexImage")
        i.image = image(f"{tex}_{suffix}.jpg", data)
        t.links.new(i.outputs[0], p.inputs[sock])
    i, nm = t.nodes.new("ShaderNodeTexImage"), t.nodes.new("ShaderNodeNormalMap")
    i.image = image(f"{tex}_nor_gl_2k.jpg", True)
    t.links.new(i.outputs[0], nm.inputs["Color"])
    t.links.new(nm.outputs[0], p.inputs["Normal"])
    me.materials.append(m)
    return place(me, name="ground")


def shoot(path):
    s = bpy.context.scene
    s.render.image_settings.file_format, s.render.image_settings.quality = "JPEG", 92
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)
