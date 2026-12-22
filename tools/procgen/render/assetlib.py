"""Shared loaders for the photo-real proc-gen previews (Blender 5.3, Cycles, CPU).

Loads the free scans the generators name: Quixel Megascans (slim 2K copies) and Poly Haven models and
textures. Nothing here is game code; it only turns generator output into pictures.
  PROCGEN_MS   folder with <group>/<asset>/ Megascans copies   (default /work/ms)
  PROCGEN_PH   folder with m/<model>/ and t/<texture>/         (default /work/ph)
"""
import glob
import json
import math
import os
import random
import re

import bpy
from mathutils import Matrix, Vector

MS = os.environ.get("PROCGEN_MS", "/work/ms")
PH = os.environ.get("PROCGEN_PH", "/work/ph")
_mats, _models, _images = {}, {}, {}


def image(path, data=False):
    key = (path, data)
    if key not in _images:
        im = bpy.data.images.load(path, check_existing=False)
        if data:
            im.colorspace_settings.name = "Non-Color"
        _images[key] = im
    return _images[key]


def cut_level(path):
    """Leaf cut-out level: some Megascans opacity maps peak far below white, so cut at a share of the brightest texel."""
    import numpy as np
    im = image(path, True)
    a = np.empty(len(im.pixels), dtype="f")
    im.pixels.foreach_get(a)
    return max(0.02, 0.42 * float(np.percentile(a.reshape(-1, im.channels)[::7, 0], 99.9)))


def leaf_gain(maps, target=0.085):
    """Scans were shot in different light. Returns the gain that brings a leaf's average brightness to a common level."""
    import numpy as np
    im = image(maps["BaseColor"])
    a = np.empty(len(im.pixels), dtype="f")
    im.pixels.foreach_get(a)
    c = a.reshape(im.size[1], im.size[0], im.channels)[::8, ::8, :3]
    lum = (np.where(c < 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4) * (0.21, 0.72, 0.07)).sum(-1)
    if "Opacity" in maps:
        om = image(maps["Opacity"], True)
        o = np.empty(len(om.pixels), dtype="f")
        om.pixels.foreach_get(o)
        o = o.reshape(om.size[1], om.size[0], om.channels)[..., 0]
        ky, kx = (np.arange(k) * n // k for k, n in zip(lum.shape, o.shape))
        lum = lum[o[ky][:, kx] > cut_level(maps["Opacity"])]
    return float(np.clip(target / max(1e-4, lum.mean()), 0.6, 3.2)) if lum.size else 1.0


def ms_dir(asset_id):
    hits = [d for d in glob.glob(f"{MS}/*/*") if f"_{asset_id.lower()}_" in os.path.basename(d).lower() + "_"]
    if not hits:
        raise KeyError(f"Megascans asset {asset_id} not copied")
    return hits[0]


def maps_of(d):
    out = {}
    for f in os.listdir(d):
        for k in ("BaseColor", "Normal", "Roughness", "Opacity", "Translucency", "Displacement"):
            if f"_{k}." in f:
                out[k] = os.path.join(d, f)
    return out


class Nodes:
    """Small helper so node graphs read as expressions."""

    def __init__(self, mat):
        mat.use_nodes = True
        self.t = mat.node_tree
        self.t.nodes.clear()
        self.out = self.new("ShaderNodeOutputMaterial")

    def new(self, kind, **props):
        n = self.t.nodes.new(kind)
        for k, v in props.items():
            setattr(n, k, v)
        return n

    def link(self, a, b):
        self.t.links.new(a, b)

    def tex(self, path, data=False, vec=None, box=False):
        n = self.new("ShaderNodeTexImage", image=image(path, data))
        if box:
            n.projection = "BOX"
            n.projection_blend = 0.3
        if vec is not None:
            self.link(vec, n.inputs["Vector"])
        return n.outputs["Color"]

    def math(self, op, a, b=None, clamp=False):
        n = self.new("ShaderNodeMath", operation=op, use_clamp=clamp)
        for i, v in enumerate((a, b)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                self.link(v, n.inputs[i])
        return n.outputs[0]

    def mix(self, fac, a, b, mode="MIX"):
        n = self.new("ShaderNodeMix", data_type="RGBA", blend_type=mode)
        for sock, v in ((n.inputs[0], fac), (n.inputs[6], a), (n.inputs[7], b)):
            if isinstance(v, (int, float)):
                sock.default_value = v if sock is n.inputs[0] or sock.type == "VALUE" else (v, v, v, 1.0)
            elif isinstance(v, (tuple, list)):
                sock.default_value = (*v, 1.0)[:4]
            else:
                self.link(v, sock)
        return n.outputs[2]

    def hsv(self, col, h=0.5, s=1.0, v=1.0):
        n = self.new("ShaderNodeHueSaturation")
        for name, val in (("Hue", h), ("Saturation", s), ("Value", v)):
            if isinstance(val, (int, float)):
                n.inputs[name].default_value = val
            else:
                self.link(val, n.inputs[name])
        self.link(col, n.inputs["Color"])
        return n.outputs[0]

    def noise(self, scale, detail=4.0, vec=None, rough=0.55):
        n = self.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = rough
        if vec is not None:
            self.link(vec, n.inputs["Vector"])
        return n.outputs[0]

    def ramp(self, fac, lo, hi):
        n = self.new("ShaderNodeMapRange")
        n.inputs["From Min"].default_value = lo
        n.inputs["From Max"].default_value = hi
        self.link(fac, n.inputs["Value"])
        return n.outputs[0]


def leaf_material(name, maps, translucent=0.45, tint=(1, 1, 1), sat=1.0, val=1.0, vary=0.5, alpha=True):
    """Two-sided leaf: scan colour + alpha + light through the leaf, with small per-plant colour changes."""
    if name in _mats:
        return _mats[name]
    m = bpy.data.materials.new(name)
    n = Nodes(m)
    info = n.new("ShaderNodeObjectInfo")
    rnd = info.outputs["Random"]
    hue = n.math("ADD", 0.5 - 0.018 * vary, n.math("MULTIPLY", rnd, 0.036 * vary))
    bright = n.math("ADD", val * (1 - 0.28 * vary), n.math("MULTIPLY", n.math("FRACT", n.math("MULTIPLY", rnd, 7.31)), 0.56 * vary * val))
    col = n.tex(maps["BaseColor"])
    if tint != (1, 1, 1):
        col = n.mix(1.0, col, tint, "MULTIPLY")
    col = n.hsv(col, hue, sat, bright)
    p = n.new("ShaderNodeBsdfPrincipled")
    n.link(col, p.inputs["Base Color"])
    p.inputs["Specular IOR Level"].default_value = 0.35
    if "Roughness" in maps:
        n.link(n.tex(maps["Roughness"], True), p.inputs["Roughness"])
    else:
        p.inputs["Roughness"].default_value = 0.5
    if "Normal" in maps:
        nm = n.new("ShaderNodeNormalMap")
        n.link(n.tex(maps["Normal"], True), nm.inputs["Color"])
        nm.inputs["Strength"].default_value = 0.8
        n.link(nm.outputs[0], p.inputs["Normal"])
    sh = p.outputs[0]
    if translucent > 0:
        tr = n.new("ShaderNodeBsdfTranslucent")
        tcol = n.hsv(n.tex(maps["Translucency"]) if "Translucency" in maps else col, hue, 1.1 * sat, 1.25 * val)
        n.link(tcol, tr.inputs["Color"])
        mx = n.new("ShaderNodeMixShader")
        mx.inputs[0].default_value = translucent
        n.link(sh, mx.inputs[1])
        n.link(tr.outputs[0], mx.inputs[2])
        sh = mx.outputs[0]
    if alpha and "Opacity" in maps:
        tp = n.new("ShaderNodeBsdfTransparent")
        mx = n.new("ShaderNodeMixShader")
        n.link(n.math("GREATER_THAN", n.tex(maps["Opacity"], True), cut_level(maps["Opacity"])), mx.inputs[0])
        n.link(tp.outputs[0], mx.inputs[1])
        n.link(sh, mx.inputs[2])
        sh = mx.outputs[0]
    n.link(sh, n.out.inputs[0])
    _mats[name] = m
    return m


def solid_material(name, maps, tint=(1, 1, 1), val=1.0, sat=1.0, moss=0.0, wet=0.0, box=None, bump=1.0, normal_dx=True):
    """Opaque scan. box=metres per tile gives world box projection, else the mesh UVs. moss grows on upward faces."""
    if name in _mats:
        return _mats[name]
    m = bpy.data.materials.new(name)
    n = Nodes(m)
    vec = None
    if box:
        geo = n.new("ShaderNodeNewGeometry")
        mp = n.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1 / box,) * 3
        n.link(geo.outputs["Position"], mp.inputs["Vector"])
        vec = mp.outputs[0]
    b = bool(box)
    col = n.tex(maps["BaseColor"], vec=vec, box=b)
    if tint != (1, 1, 1):
        col = n.mix(1.0, col, tint, "MULTIPLY")
    rnd = n.new("ShaderNodeObjectInfo").outputs["Random"]
    col = n.hsv(col, 0.5, sat, n.math("ADD", 0.85 * val, n.math("MULTIPLY", rnd, 0.3 * val)))
    p = n.new("ShaderNodeBsdfPrincipled")
    rough = n.tex(maps["Roughness"], True, vec, b) if "Roughness" in maps else None
    if moss > 0:
        g = n.new("ShaderNodeNewGeometry")
        sep = n.new("ShaderNodeSeparateXYZ")
        n.link(g.outputs["Normal"], sep.inputs[0])
        nz = n.noise(2.6, 6, g.outputs["Position"])
        up = n.math("ADD", n.math("MULTIPLY", sep.outputs[2], 0.55), n.math("MULTIPLY", nz, 1.0))
        fac = n.math("MULTIPLY", n.ramp(up, 0.95 - moss * 0.6, 1.12 - moss * 0.6), 0.9)
        mc = n.mix(n.noise(38, 3, g.outputs["Position"]), (0.035, 0.05, 0.008), (0.13, 0.17, 0.03))
        col = n.mix(fac, col, mc)
        if rough is not None:
            rough = n.mix(fac, rough, (0.95, 0.95, 0.95))
    if wet > 0:
        col = n.hsv(col, 0.5, 1.1, 1 - 0.45 * wet)
        rough = n.math("MULTIPLY", rough, 1 - 0.6 * wet) if rough is not None else None
    n.link(col, p.inputs["Base Color"])
    if rough is not None:
        n.link(rough, p.inputs["Roughness"])
    if "Normal" in maps and not b:
        nm = n.new("ShaderNodeNormalMap")
        c = n.tex(maps["Normal"], True)
        if normal_dx:
            s = n.new("ShaderNodeSeparateColor")
            n.link(c, s.inputs[0])
            cb = n.new("ShaderNodeCombineColor")
            n.link(s.outputs[0], cb.inputs[0])
            n.link(n.math("SUBTRACT", 1.0, s.outputs[1]), cb.inputs[1])
            n.link(s.outputs[2], cb.inputs[2])
            c = cb.outputs[0]
        n.link(c, nm.inputs["Color"])
        nm.inputs["Strength"].default_value = bump
        n.link(nm.outputs[0], p.inputs["Normal"])
    elif b and "Displacement" in maps:
        bp = n.new("ShaderNodeBump")
        bp.inputs["Distance"].default_value = 0.02 * bump
        n.link(n.tex(maps["Displacement"], True, vec, True), bp.inputs["Height"])
        n.link(bp.outputs[0], p.inputs["Normal"])
    n.link(p.outputs[0], n.out.inputs[0])
    _mats[name] = m
    return m


def ph_tex_maps(name):
    d = f"{PH}/t/{name}"
    out = {}
    for k, f in (("BaseColor", "diff"), ("Normal", "nor"), ("Roughness", "rough"), ("Displacement", "disp")):
        if os.path.exists(f"{d}/{f}.jpg"):
            out[k] = f"{d}/{f}.jpg"
    return out


def _finish(objs):
    """Bake transforms, put each mesh's own base centre at the origin, take it out of the scene."""
    out = []
    for o in objs:
        me = o.data.copy()
        me.transform(o.matrix_world)
        if not me.vertices:
            continue
        out.append(me)
    for o in objs:
        bpy.data.objects.remove(o, do_unlink=True)
    return out


def _bounds(me):
    import numpy as np
    a = np.empty(len(me.vertices) * 3, dtype="f")
    me.vertices.foreach_get("co", a)
    a = a.reshape(-1, 3)
    return Vector(a.min(0).tolist()), Vector(a.max(0).tolist())


def recentre(me, base=True):
    lo, hi = _bounds(me)
    me.transform(Matrix.Translation((-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z if base else 0)))
    return me


def dims(me):
    lo, hi = _bounds(me)
    return hi - lo


def ms_model(asset_id, leaf=None, **mat):
    """All variants of a Megascans asset as meshes (metres, Z up, base centre at 0,0,0)."""
    if asset_id in _models:
        return _models[asset_id]
    d = ms_dir(asset_id)
    maps = maps_of(d)
    is_leaf = ("Opacity" in maps and "3dplant" in open(glob.glob(f"{d}/*.json")[0]).read()[:200000].lower()) if leaf is None else leaf
    if leaf is None and os.path.basename(os.path.dirname(d)) == "plant" and "Opacity" in maps:
        is_leaf = True
    if is_leaf and "dead" not in d and "dry" not in d:
        mat["val"] = mat.get("val", 1.0) * leaf_gain(maps)
    m = leaf_material(f"MS_{asset_id}", maps, **mat) if is_leaf else solid_material(f"MS_{asset_id}", maps, **mat)
    out = []
    for f in sorted(glob.glob(f"{d}/*.fbx")):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=f)
        new = [o for o in bpy.data.objects if o not in before]
        bpy.context.view_layer.update()
        ms = [o for o in new if o.type == "MESH"]
        lod = [int(hit.group(1)) if (hit := re.search(r"LOD(\d)", o.name.upper())) else 0 for o in ms]
        ms = [o for o, k in zip(ms, lod) if k == min(lod)]  # some packs name their only mesh LOD1 or LOD5
        for o in new:
            if o not in ms:
                bpy.data.objects.remove(o, do_unlink=True)
        for me in _finish(ms):
            me.materials.clear()
            me.materials.append(m)
            me.name = f"{asset_id}_{len(out)}"
            # 3D plants keep their authored root point; props are recentred.
            out.append(me if is_leaf and len(me.vertices) and _bounds(me)[0].z > -0.3 and _bounds(me)[1].z > 0.05 else recentre(me))
    _models[asset_id] = out
    return out


def ph_model(name, split=True):
    """Poly Haven .blend: every mesh object, own materials kept. split=False joins all into one mesh."""
    key = (name, split)
    if key in _models:
        return _models[key]
    with bpy.data.libraries.load(f"{PH}/m/{name}/{name}.blend") as (src, dst):
        dst.objects = src.objects
    objs = [o for o in dst.objects if o is not None]
    for o in objs:
        if o.name not in bpy.context.scene.collection.objects:
            bpy.context.scene.collection.objects.link(o)
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    meshes = []
    for o in objs:
        if o.type != "MESH" or "LOD1" in o.name or "LOD2" in o.name or "LOD3" in o.name:
            continue
        me = bpy.data.meshes.new_from_object(o.evaluated_get(dg), depsgraph=dg)
        me.transform(o.matrix_world)
        me.name = f"{name}_{o.name}"
        meshes.append(me)
    for o in objs:
        bpy.data.objects.remove(o, do_unlink=True)
    if not split and len(meshes) > 1:
        tmp = []
        for me in meshes:
            o = bpy.data.objects.new("j", me)
            bpy.context.scene.collection.objects.link(o)
            tmp.append(o)
        with bpy.context.temp_override(active_object=tmp[0], selected_editable_objects=tmp):
            bpy.ops.object.join()
        meshes = [tmp[0].data]
        bpy.data.objects.remove(tmp[0], do_unlink=True)
    out = [recentre(me) for me in meshes]
    _models[key] = out
    return out


def place(me, loc, yaw=0.0, scale=1.0, tilt=(0, 0), coll=None, name=None):
    o = bpy.data.objects.new(name or me.name, me)
    o.location = loc
    o.rotation_euler = (math.radians(tilt[0]), math.radians(tilt[1]), math.radians(yaw))
    o.scale = scale if isinstance(scale, (tuple, list, Vector)) else (scale,) * 3
    (coll or bpy.context.scene.collection).objects.link(o)
    return o


def reset(engine_threads=4):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    _mats.clear(); _models.clear(); _images.clear()


def setup_render(w=1600, h=900, spp=96, hdri=None, hdri_strength=1.0, hdri_yaw=0.0, exposure=0.0, look="AgX - Medium High Contrast"):
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    c = s.cycles
    c.device = "CPU"
    c.samples = spp
    c.use_adaptive_sampling = True
    c.adaptive_threshold = 0.03
    c.use_denoising = True
    c.denoiser = "OPENIMAGEDENOISE"
    c.max_bounces = 8
    c.diffuse_bounces = 4
    c.transmission_bounces = 6
    c.transparent_max_bounces = 24
    c.volume_bounces = 0
    c.sample_clamp_indirect = 6
    c.caustics_reflective = c.caustics_refractive = False
    s.render.resolution_x, s.render.resolution_y = w, h
    s.render.resolution_percentage = 100
    s.render.use_persistent_data = True
    s.view_settings.view_transform = "AgX"
    s.view_settings.look = look
    s.view_settings.exposure = exposure
    world = bpy.data.worlds.new("W")
    s.world = world
    world.use_nodes = True
    t = world.node_tree
    t.nodes.clear()
    out = t.nodes.new("ShaderNodeOutputWorld")
    bg = t.nodes.new("ShaderNodeBackground")
    bg.inputs[1].default_value = hdri_strength
    t.links.new(bg.outputs[0], out.inputs[0])
    if hdri:
        env = t.nodes.new("ShaderNodeTexEnvironment")
        env.image = bpy.data.images.load(f"{PH}/h/{hdri}.hdr")
        mp = t.nodes.new("ShaderNodeMapping")
        mp.inputs["Rotation"].default_value = (0, 0, math.radians(hdri_yaw))
        co = t.nodes.new("ShaderNodeTexCoord")
        t.links.new(co.outputs["Generated"], mp.inputs[0])
        t.links.new(mp.outputs[0], env.inputs[0])
        t.links.new(env.outputs[0], bg.inputs[0])
    return s


def camera(pos, target, lens=28, dof=None, fstop=4.0):
    cam = bpy.data.cameras.new("Cam")
    cam.lens = lens
    cam.clip_end = 3000
    cam.clip_start = 0.05
    o = bpy.data.objects.new("Cam", cam)
    o.location = pos
    o.rotation_euler = (Vector(target) - Vector(pos)).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(o)
    bpy.context.scene.camera = o
    if dof:
        cam.dof.use_dof = True
        cam.dof.focus_distance = dof
        cam.dof.aperture_fstop = fstop
    return o


def sun(direction, strength=4.0, angle=0.6, color=(1, 0.95, 0.86)):
    l = bpy.data.lights.new("Sun", "SUN")
    l.energy = strength
    l.angle = math.radians(angle)
    l.color = color
    o = bpy.data.objects.new("Sun", l)
    o.rotation_euler = Vector(direction).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(o)
    return o


def auto_expose(target=0.30, tries=2):
    """Meters the shot like a camera: tiny test renders set the exposure so the middle of the picture is `target` bright."""
    import numpy as np
    s = bpy.context.scene
    keep = (s.render.resolution_percentage, s.cycles.samples, s.cycles.use_denoising)
    s.render.resolution_percentage = max(8, int(15000 / s.render.resolution_x))
    s.cycles.samples, s.cycles.use_denoising = 6, False
    s.render.image_settings.file_format = "PNG"
    s.render.filepath = f"/tmp/meter_{os.getpid()}.png"
    for _ in range(tries):
        bpy.ops.render.render(write_still=True)
        im = bpy.data.images.load(s.render.filepath)
        a = np.empty(len(im.pixels), dtype="f")
        im.pixels.foreach_get(a)
        a = a.reshape(im.size[1], im.size[0], -1)[..., :3].mean(-1)
        bpy.data.images.remove(im)
        m = float(a[: int(a.shape[0] * 0.8)].mean())
        s.view_settings.exposure += max(-2.5, min(2.5, math.log2(target / max(0.01, m)) * 1.7))
        print("exposure", round(m, 3), round(s.view_settings.exposure, 2), flush=True)
    s.render.resolution_percentage, s.cycles.samples, s.cycles.use_denoising = keep


def render(path):
    s = bpy.context.scene
    s.render.image_settings.file_format = "JPEG"
    s.render.image_settings.quality = 93
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print("rendered", path, flush=True)
