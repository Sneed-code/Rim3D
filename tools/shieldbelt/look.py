"""Pictures of the belts on fit.py's bodies: blender -b -P look.py -- <models dir> <scans dir> <out.png> <w> <h> <samples> <camera height> <distance> <lens> <yaw of all> <spread> <body.npz>...

Plain ground, one soft light set (tools/robots/look.py is the bigger setup). The strap is the shape WornBelt.cpp draws.
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

A = sys.argv[sys.argv.index("--") + 1:]
MODELS, SCANS, OUT = A[:3]
W, H, SAMPLES = map(int, A[3:6])
CZ, DIST, LENS, YAW, SPREAD = map(float, A[6:11])
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
col = sc.collection


def img(nt, f, data=False, scale=None):
    t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(f, check_existing=True)
    if data:
        t.image.colorspace_settings.name = "Non-Color"
    if scale:
        m = nt.nodes.new("ShaderNodeMapping"); u = nt.nodes.new("ShaderNodeUVMap"); nt.links.new(u.outputs[0], m.inputs[0]); m.inputs["Scale"].default_value = (*scale, 1); nt.links.new(m.outputs[0], t.inputs[0])
    return t


def mat(name, color=None, rough=0.7, tex=None, normal=None, scale=None, tint=None, sss=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    b.inputs["Roughness"].default_value = rough
    if color:
        b.inputs["Base Color"].default_value = (*color, 1)
    if tex:
        t = img(nt, tex, scale=scale); o = t.outputs[0]
        if tint:
            x = nt.nodes.new("ShaderNodeMix"); x.data_type = "RGBA"; x.blend_type = "MULTIPLY"; x.inputs[0].default_value = 1; nt.links.new(o, x.inputs[6]); x.inputs[7].default_value = (*tint, 1); o = x.outputs[2]
        nt.links.new(o, b.inputs["Base Color"])
    if normal:
        n = nt.nodes.new("ShaderNodeNormalMap"); nt.links.new(img(nt, normal, True, scale).outputs[0], n.inputs["Color"]); nt.links.new(n.outputs[0], b.inputs["Normal"])
    if sss:
        b.inputs["Subsurface Weight"].default_value = sss; b.inputs["Subsurface Radius"].default_value = (0.012, 0.004, 0.002)
    return m


def mesh(name, v, f, m, uv=None, uvf=None, T=None, smooth=True):
    me = bpy.data.meshes.new(name); me.from_pydata([tuple(map(float, p)) for p in v], [], [tuple(dict.fromkeys(map(int, q))) for q in f]); me.materials.append(m)
    if uv is not None:
        l = me.uv_layers.new(name="UVMap"); c = np.concatenate([[u for u, a in zip(q, r) if a in dict.fromkeys(r)][:len(dict.fromkeys(map(int, r)))] for q, r in zip(uvf, f)])
        if len(c) == len(me.loops):
            l.data.foreach_set("uv", uv[c.astype(int)].astype(np.float32).ravel())
    me.polygons.foreach_set("use_smooth", [smooth] * len(me.polygons))
    o = bpy.data.objects.new(name, me); col.objects.link(o)
    if T:
        o.matrix_world = T
    return o


def strap(z, T, m):
    """The webbing: a flat band with a raised hem along both edges and a rib down its middle; u in metres along it."""
    t, h = 0.0052, float(z["high"]); c = 0.0012
    sec = [(-t / 2, -h / 2 + c), (-t / 2, h / 2 - c), (-t / 2 + c, h / 2), (t / 2 - c, h / 2), (t / 2 + .0004, h / 2 - c), (t / 2 + .0004, h * .36), (t / 2 - .0006, h * .33), (t / 2 - .0004, h * .06), (t / 2 + .0005, 0),
           (t / 2 - .0004, -h * .06), (t / 2 - .0006, -h * .33), (t / 2 + .0004, -h * .36), (t / 2 + .0004, -h / 2 + c), (t / 2 - c, -h / 2), (-t / 2 + c, -h / 2)]
    s, o, u = z["spots"], z["outs"], z["ups"]; n, k = len(s), len(sec)
    v = np.concatenate([s + o * a + u * b for a, b in sec]); f, uv, uf = [], [], []
    d = np.r_[0, np.cumsum(np.linalg.norm(np.roll(s, -1, 0) - s, axis=1))]
    tiles = max(1, round(d[-1] / 0.10)) / d[-1]
    uv = np.array([(d[i] * tiles, sec[j % k][1] / h + 0.5) for j in range(k + 1) for i in range(n + 1)])
    for j in range(k):
        for i in range(n):
            f.append((j * n + i, j * n + (i + 1) % n, ((j + 1) % k) * n + (i + 1) % n, ((j + 1) % k) * n + i)); uf.append((j * (n + 1) + i, j * (n + 1) + i + 1, (j + 1) * (n + 1) + i + 1, (j + 1) * (n + 1) + i))
    return mesh("strap", v, f, m, uv, uf, T)


def cable(p, T, m, r=0.0029, n=8):
    p = np.asarray(p, float); t = np.gradient(p, axis=0); t /= np.linalg.norm(t, axis=1, keepdims=True)
    a = np.cross(t, (0, 0, 1)); a /= np.linalg.norm(a, axis=1, keepdims=True); b = np.cross(t, a)
    ang = np.arange(n) / n * 2 * np.pi; v = (p[:, None] + r * (np.cos(ang)[None, :, None] * a[:, None] + np.sin(ang)[None, :, None] * b[:, None])).reshape(-1, 3)
    mesh("cable", v, [(i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j) for i in range(len(p) - 1) for j in range(n)], m, T=T)


web = mat("web", rough=0.86, tex=f"{MODELS}/ShieldBeltWeb/T_ShieldBeltWeb_BaseColor.png", normal=f"{MODELS}/ShieldBeltWeb/T_ShieldBeltWeb_Normal.png")
skin_m = mat("skin", (0.46, 0.27, 0.19), 0.5, sss=0.15)
cab = mat("cable", (0.02, 0.02, 0.021), 0.6)


files = A[11:]
for i, fn in enumerate(files):
    z = np.load(fn, allow_pickle=False)
    T = Matrix.Translation(((i - (len(files) - 1) / 2) * SPREAD, 0, 0)) @ Matrix.Rotation(math.radians(YAW), 4, "Z")
    keep = np.ones(len(z["p"]), bool); keep[z["cut"]] = False
    f = z["allf"][keep[z["allf"]].any(1)]
    mesh("body", z["p"], f, skin_m, T=T)
    g = mesh("cloth", z["g"], z["gf"], mat(f"cloth{i}", rough=0.85, tex=str(z["gtex"]), normal=str(z["gtex"]).replace("_diffuse", "_normal") if os.path.exists(str(z["gtex"]).replace("_diffuse", "_normal")) else None), z["gt"], z["guv"], T=T)
    strap(z, T, web)
    k = float(z["k"])
    for line in z["cables"]:
        cable(line, T, cab)
    for name, q in zip(z["names"], z["units"]):
        old = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=f"{MODELS}/{name}/{name}.glb"); o = [x for x in bpy.data.objects if x not in old][0]
        # the kit turns the nose to -y: its own x is -y, its y is x
        at, out, left, up = [Vector(map(float, r)) for r in q]
        R = Matrix((left, -out, up)).transposed().to_4x4()
        o.matrix_world = T @ Matrix.Translation(at) @ R @ Matrix.Scale(k, 4)
bpy.ops.mesh.primitive_plane_add(size=60); bpy.context.object.data.materials.append(mat("ground", (.26, .25, .235), .92))
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; bg = w.node_tree.nodes["Background"]; bg.inputs[0].default_value = (.50, .58, .70, 1); bg.inputs[1].default_value = .75
s = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN")); col.objects.link(s); s.data.energy = 3.4; s.data.angle = .03; s.data.color = (1, .95, .87); s.rotation_euler = (math.radians(48), 0, math.radians(-38))
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); col.objects.link(cam); sc.camera = cam; cam.data.lens = LENS
cam.location = (0, -DIST, CZ + float(os.environ.get("RISE", "0"))); cam.rotation_euler = (Vector((0, 0, CZ)) - cam.location).to_track_quat("-Z", "Y").to_euler()
sc.render.engine = "CYCLES"; sc.cycles.samples = SAMPLES; sc.cycles.use_denoising = True; sc.render.resolution_x, sc.render.resolution_y = W, H
sc.view_settings.view_transform = "AgX"; sc.view_settings.look = "AgX - Medium High Contrast"; sc.render.filepath = OUT
bpy.ops.render.render(write_still=True)
if os.environ.get("SCENE"):  # for tools/fieldbubble/film.py: the picture, how deep it is, and the camera
    from PIL import Image
    dg = bpy.context.evaluated_depsgraph_get(); turn = np.array(cam.matrix_world.to_3x3()); lens = 18.0 / LENS; depth = np.full((H, W), 1e9, np.float32); eye = cam.location.copy()
    for y in range(0, H, 2):
        for x in range(0, W, 2):
            d = Vector(turn @ np.array([((x + 1) / W * 2 - 1) * lens, (1 - (y + 1) / H * 2) * H / W * lens, -1.0])).normalized(); ok, at, *_ = sc.ray_cast(dg, eye, d)
            if ok:
                depth[y:y + 2, x:x + 2] = (at - eye).length
    np.savez(os.environ["SCENE"], picture=np.array(Image.open(OUT).convert("RGB")), depth=depth, eye=np.array(eye), turn=turn, lens=lens)
