"""Remnant cluster kit: previews (Blender / bpy). Mirrored left to right against the game, like every Blender preview here.

    python3 -I tools/clusters/show_kit.py <textures> <scans> <out.jpg> sheet <piece> [...]        pieces in a row, eye level
    python3 -I tools/clusters/show_kit.py <textures> <scans> <out.jpg> one <piece> [yaw]          one piece from close by
env: W, H (pixels), SPP, GRAIN (the folder tools/micro_surfaces.py --png wrote: the game's close-up grain on everything).
"""
import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pieces  # noqa: E402
import rflib  # noqa: E402

W, H, SPP = int(os.environ.get("W", 1280)), int(os.environ.get("H", 720)), int(os.environ.get("SPP", 48))


def ground(src, craters=()):
    """Trodden earth and thin grass; round each piece a shallow scorched dent (x, y, radius)."""
    n, s, far = 260, 70.0, 900.0
    v = []
    for a in range(n + 1):
        for b in range(n + 1):
            x, y = (math.copysign(abs(2 * k / n - 1) ** 3.2 * far + abs(2 * k / n - 1) * s / 2, k - n / 2) for k in (a, b))   # fine near, wide to the horizon
            z = .05 * math.sin(x * .5 + 1) * math.cos(y * .37) + .02 * math.sin(x * 1.9 + y * 1.3) if abs(x) + abs(y) < 90 else 7 * (1 + math.sin(x * .011) * math.cos(y * .013 + 1)) * min(1, (abs(x) + abs(y) - 90) / 300)
            for cx, cy, r in craters:
                d = math.hypot(x - cx, y - cy) / r
                z = z * min(1, d * .8) + .10 * r * math.exp(-((d - 1.25) / .28) ** 2) * (.7 + .3 * math.sin(7 * math.atan2(y - cy, x - cx) + cx))
            v.append((x, y, z))
    f = [(a * (n + 1) + b, (a + 1) * (n + 1) + b, (a + 1) * (n + 1) + b + 1, a * (n + 1) + b + 1) for a in range(n) for b in range(n)]
    me = bpy.data.meshes.new("Ground")
    me.from_pydata(v, [], f)
    uv = me.uv_layers.new()
    burnt = me.color_attributes.new("burnt", "FLOAT_COLOR", "POINT")
    for i, (x, y, z) in enumerate(v):
        k = max([math.exp(-(math.hypot(x - cx, y - cy) / (1.35 * r)) ** 4) for cx, cy, r in craters] or [0])
        burnt.data[i].color = (k, k, k, 1)
    for lo in me.loops:
        p = me.vertices[lo.vertex_index].co
        uv.data[lo.index].uv = (p.x / 2.2, p.y / 2.2)
    for q in me.polygons:
        q.use_smooth = True
    m = bpy.data.materials.new("Ground")
    m.use_nodes = True
    nt = m.node_tree
    bs = nt.nodes["Principled BSDF"]

    def img(a, k, nc=False):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(f"{src}/ph/{a}/{k}.jpg", check_existing=True)
        if nc:
            t.image.colorspace_settings.name = "Non-Color"
        return t

    def mix(fac, a, b):
        t = nt.nodes.new("ShaderNodeMix")
        t.data_type = "RGBA"
        nt.links.new(fac, t.inputs["Factor"])
        nt.links.new(a, t.inputs["A"])
        nt.links.new(b, t.inputs["B"])
        return t.outputs["Result"]
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = .45
    noise.inputs["Detail"].default_value = 9
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    nt.links.new(geo.outputs["Position"], noise.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[1].position = .44, .58
    nt.links.new(noise.outputs["Fac"], ramp.inputs[0])
    grass = nt.nodes.new("ShaderNodeHueSaturation")
    grass.inputs["Saturation"].default_value, grass.inputs["Value"].default_value = .62, .8
    nt.links.new(img("leafy_grass", "diff").outputs[0], grass.inputs["Color"])
    col = mix(ramp.outputs[0], grass.outputs[0], img("brown_mud_leaves_01", "diff").outputs[0])
    va = nt.nodes.new("ShaderNodeVertexColor")
    va.layer_name = "burnt"
    dark = nt.nodes.new("ShaderNodeHueSaturation")
    dark.inputs["Value"].default_value, dark.inputs["Saturation"].default_value = .16, .5
    nt.links.new(img("brown_mud_leaves_01", "diff").outputs[0], dark.inputs["Color"])
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(va.outputs[0], sep.inputs[0])
    nt.links.new(mix(sep.outputs[0], col, dark.outputs[0]), bs.inputs["Base Color"])
    nt.links.new(img("brown_mud_leaves_01", "rough", True).outputs[0], bs.inputs["Roughness"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nm.inputs["Strength"].default_value = 1.3
    nt.links.new(img("brown_mud_leaves_01", "nor", True).outputs[0], nm.inputs["Color"])
    nt.links.new(nm.outputs[0], bs.inputs["Normal"])
    me.materials.append(m)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("Ground", me))


def sky(src, strength=.9, turn=60):
    w = bpy.data.worlds.new("W")
    bpy.context.scene.world = w
    w.use_nodes = True
    nt = w.node_tree
    e = nt.nodes.new("ShaderNodeTexEnvironment")
    e.image = bpy.data.images.load([os.path.join(f"{src}/hdr", f) for f in os.listdir(f"{src}/hdr")][0])
    c = nt.nodes.new("ShaderNodeTexCoord")
    m = nt.nodes.new("ShaderNodeMapping")
    m.inputs["Rotation"].default_value = (0, 0, math.radians(turn))
    nt.links.new(c.outputs["Generated"], m.inputs[0])
    nt.links.new(m.outputs[0], e.inputs[0])
    nt.links.new(e.outputs[0], nt.nodes["Background"].inputs[0])
    nt.nodes["Background"].inputs[1].default_value = strength
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy, sun.data.angle, sun.data.color = 3.2, .02, (1, .86, .70)
    sun.rotation_euler = (math.radians(58), 0, math.radians(-52))
    bpy.context.scene.collection.objects.link(sun)


def place(name, x, y, yaw):
    p = pieces.make(name)
    obs = p.build()
    m = Matrix.Translation((x, y, -.03)) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
    root = bpy.data.objects.new(name, None)
    bpy.context.scene.collection.objects.link(root)
    root.matrix_world = m
    for k, o in obs.items():
        if not o.parent:
            o.parent = root
    return p


def camera(at, to, lens):
    c = bpy.data.objects.new("C", bpy.data.cameras.new("C"))
    bpy.context.scene.collection.objects.link(c)
    c.location = at
    c.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    c.data.lens = lens
    bpy.context.scene.camera = c


def render(out):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = SPP
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 5
    sc.render.resolution_x, sc.render.resolution_y = W, H
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.view_settings.exposure = .25
    sc.render.image_settings.file_format = "JPEG"
    sc.render.image_settings.quality = 90
    sc.render.filepath = out
    bpy.ops.render.render(write_still=True)


def finish(tex):
    """The hot surfaces get their own pictures, and all of the kit the game's grain."""
    for m in bpy.data.materials:
        f = f"{tex}/T_{m.name}_Emissive.png"
        if m.name.startswith("RC_") and os.path.exists(f):
            nt = m.node_tree
            t = nt.nodes.new("ShaderNodeTexImage")
            t.image = bpy.data.images.load(f)
            nt.links.new(t.outputs[0], nt.nodes["Principled BSDF"].inputs["Emission Color"])
        if m.name.startswith("RC_") and m.name not in rflib.GLOW and os.environ.get("GRAIN"):
            sys.path.insert(0, os.path.join(HERE, "..", "worker_mechs"))
            import grain
            grain.lay(m, os.environ["GRAIN"])


def main():
    tex, src, out, mode = sys.argv[1:5]
    rflib.TEX = tex
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if mode == "sheet":
        names = sys.argv[5:]
        x, spots = 0.0, []
        for n in names:
            w = max(pieces.make(n).size)
            r = w * .5 + .1
            x += r
            spots.append((n, x, w))
            x += r
        ground(src, [(sx - x / 2, 0, .36 * w + .08) for _, sx, w in spots])
        for i, (n, sx, w) in enumerate(spots):
            place(n, sx - x / 2, 0, random.Random(n).uniform(-28, 28))
        tall = max(w for _, _, w in spots)
        d = max(x * .95, 2.6) + tall * .5
        camera((x * .06, -d, 1.65), (0, 0, .34 * tall ** .75), 32)
    else:
        n = sys.argv[5]
        w = max(pieces.make(n).size)
        ground(src, [(0, 0, .36 * w + .08)])
        place(n, 0, 0, float(sys.argv[6]) if len(sys.argv) > 6 else 25)
        camera((0, -(1.35 * w + .8), 1.65), (0, 0, .30 * w + .15), 32)
    sky(src)
    finish(tex)
    render(out)


if __name__ == "__main__":
    main()
