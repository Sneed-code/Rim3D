"""Rough pictures of golems, gargoyle, walking tree and elementals on plain ground with a person for size, and the game's own fire and lightning over them.

  python3 tools/monsters/show_golems.py <who> <shape.npz> <out.jpg> [WxH] [samples] [x,y,z,distance,yaw,lens]
WILDFIRE, STRIPS (environment): tools/wildfire/preview.cpp and tools/spellfx/strips.py, built."""
import math
import os
import subprocess
import sys

import bpy
import numpy as np
from mathutils import Vector
from PIL import Image
from scipy.ndimage import gaussian_filter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/../party_line"]
import show  # noqa: E402
import stuff  # noqa: E402
import town_set  # noqa: E402

WHO, SHAPE, OUT = sys.argv[1:4]
W, H = map(int, (sys.argv[4] if len(sys.argv) > 4 else "720x880").split("x"))
SPP = int(sys.argv[5]) if len(sys.argv) > 5 else 40
TALL = {"Tor": 3.1, "Firebox": 3.0, "Hogshead": 2.9, "Slip": 2.5, "Gutterfiend": 2.6, "OldGrowth": 6.1, "Slagheart": 2.8, "Calving": 3.1, "Fulgurite": 3.0}[WHO]
VIEW = tuple(map(float, sys.argv[6].split(","))) if len(sys.argv) > 6 else ((0.30 if WHO != "Gutterfiend" else 0.36) * TALL / 3, 0, TALL * 0.50, TALL * 1.95, 30, 50)
NIGHT = WHO in ("Slagheart", "Fulgurite", "Firebox")
bpy.ops.wm.read_factory_settings(use_empty=True)
s = bpy.context.scene
G = np.load(SHAPE)
root = town_set.link(WHO, None)
if "P" in G.files:
    show.mesh("skin", G["P"], G["F"], stuff.SKIN[WHO](), {k: G[k] for k in G.files if k.startswith("M_")}).parent = root
for k in map(str, G["kinds"]):
    o = show.mesh(k, G[f"H_{k}_P"], G[f"H_{k}_F"], stuff.made(WHO, k), {q[len(k) + 3:]: G[q] for q in G.files if q.startswith(f"H_{k}_M_")})
    o.parent = root
    if k in ("ice", "timber", "stave", "iron", "hoop", "slag"):
        e = o.modifiers.new("edges", "EDGE_SPLIT")
        e.split_angle = math.radians(32)
show.ground("brown_mud_leaves_01", 2.4, (0.62, 0.60, 0.56) if WHO != "Calving" else (0.8, 0.82, 0.85), size=60, n=8)
for m in bpy.data.materials:                                                  # a plain floor, not a colour of its own
    if m.name.startswith("ground") or "mud" in m.name:
        p = next(q for q in m.node_tree.nodes if q.type == "BSDF_PRINCIPLED")
        j = p.inputs["Base Color"].links[0].from_socket
        q = m.node_tree.nodes.new("ShaderNodeHueSaturation")
        q.inputs["Saturation"].default_value = 0.35
        m.node_tree.links.new(j, q.inputs["Color"]), m.node_tree.links.new(q.outputs[0], p.inputs["Base Color"])
x = TALL * 0.40 + (0.55 if WHO != "Gutterfiend" else 1.2)
town_set.man((x, -0.1 * TALL, 0) if WHO != "Gutterfiend" else (-1.35, -0.2, 0), 195, gear=False)
a = math.radians(VIEW[4])
to = Vector(VIEW[:3])
eye = to + Vector((math.sin(a) * VIEW[3], -math.cos(a) * VIEW[3], VIEW[3] * 0.04 - VIEW[2] * 0.25 + 0.2))
eye.z = max(eye.z, 0.5)
show.sky("sky", 0.055 if NIGHT else 0.80, 140, (0.55, 0.70, 1.0) if NIGHT else (1, 1, 1))
show.light("SUN", (-5, -5, 7) if not NIGHT else (4, 5, 6), (0, 0, 0), 0.25 if NIGHT else 3.0, (0.6, 0.75, 1.0) if NIGHT else (1.0, 0.90, 0.76), 0.03)
FIRE = {"Slagheart": [("body", (0, 0.0, 0.35), (0, 0.03, 1.2), 0.17), ("body", (0, 0.03, 1.2), (0, -0.02, 2.0), 0.24), ("body", (0, -0.30, 2.30), (0, -0.32, 2.48), 0.11),
                      ("body", (0.55, 0, 2.05), (0.86, 0.06, 1.5), 0.08), ("body", (0.86, 0.06, 1.5), (0.84, -0.34, 1.0), 0.09), ("body", (-0.55, 0, 2.05), (-0.86, 0.06, 1.5), 0.08), ("body", (-0.86, 0.06, 1.5), (-0.84, -0.34, 1.0), 0.09)]}
if WHO == "Slagheart":
    for p, w in (((0, -0.55, 1.75), 170), ((0, -0.3, 0.55), 130), ((0, 0.5, 1.6), 90), ((0.9, -0.5, 1.4), 35), ((-0.9, -0.5, 1.4), 35)):
        show.light("POINT", p, (0, 0, 0), w * 0.40, (1.0, 0.40, 0.10), 0.22)
if WHO == "Firebox":
    show.light("POINT", (0, -0.06, 1.98), (0, 0, 0), 60, (1.0, 0.36, 0.08), 0.14), show.light("POINT", (0, -0.55, 1.6), (0, 0, 0), 30, (1.0, 0.36, 0.08), 0.3), show.light("AREA", (-3, -4, 4), (0, 0, 1.5), 420, (0.65, 0.78, 1.0), 2.5)
if WHO == "Fulgurite":
    for p, w in (((0, -0.40, 2.35), 60), ((0.1, -0.35, 1.7), 60), ((0, -0.4, 0.5), 45), ((0, 0.5, 1.9), 40)):
        show.light("POINT", p, (0, 0, 0), w * 0.34, (0.50, 0.64, 1.0), 0.12)
cam = bpy.data.cameras.new("c")
c = town_set.link("c", cam)
cam.lens, cam.sensor_width, cam.sensor_fit = VIEW[5], 36, "HORIZONTAL"
c.location, c.rotation_euler, s.camera = eye, (to - eye).to_track_quat("-Z", "Y").to_euler(), c
r = s.render
r.engine, s.cycles.samples, s.cycles.use_denoising, s.cycles.max_bounces, s.cycles.adaptive_threshold = "CYCLES", SPP, True, 5, 0.04
s.cycles.caustics_reflective = s.cycles.caustics_refractive = False
r.resolution_x, r.resolution_y = W, H
bpy.context.view_layer.use_pass_z = True
r.image_settings.media_type = "MULTI_LAYER_IMAGE"
r.image_settings.file_format = "OPEN_EXR_MULTILAYER"
tmp = f"/tmp/show_{WHO}"
r.filepath = tmp + ".exr"
if not os.environ.get("AGAIN"):                                              # AGAIN=1: only the fire and the lightning anew
    bpy.ops.render.render(write_still=True)
import OpenEXR  # noqa: E402
ch = {n: q.pixels for p in OpenEXR.File(tmp + ".exr").parts for n, q in p.channels.items()}
pic = next(v for n, v in ch.items() if n.endswith("Combined"))[..., :3].astype("f4")
z = next(v for n, v in ch.items() if n.endswith("Z") or n.endswith("Depth"))
z = np.minimum(z if z.ndim == 2 else z[..., 0], 30 if NIGHT else 900).astype("f4")
k = 18 / VIEW[5]
u, v = ((np.arange(W) + 0.5) / W * 2 - 1) * k, (1 - (np.arange(H) + 0.5) / H * 2) * k * H / W
ray = z * np.sqrt(1 + u[None] ** 2 + v[:, None] ** 2)
ray.astype("f4").tofile(tmp + ".z")
spot = " ".join(f"{q:.4f}" for q in (*eye, *to))
if WHO in FIRE:
    os.makedirs(tmp, exist_ok=True)
    rows = [f"near 0 0", "wind 0.3 0.2", "warm 2.6", "film 0.02 24", "bright 2.2", "smooth 12", "day 0 0 0 0.01 0.012 0.018"] + [f"body {' '.join(map(str, p))} {' '.join(map(str, q))} {fat} 0 0 1 0" for _, p, q, fat in FIRE[WHO]]
    open(tmp + ".txt", "w").write("\n".join(rows + [f"eye {spot} {VIEW[5]} {W} {H} {tmp}.z"]) + "\n")
    subprocess.run([os.environ.get("WILDFIRE", "/root/work/wildfire"), tmp + ".txt", tmp] + (["again"] if os.environ.get("AGAIN") or os.environ.get("SAME_FIRE") else []), check=True)
    f = np.fromfile(tmp + "/1000.f32", "f4").reshape(H, W, 4)
    pic = pic * (1 - f[..., 3:]) + f[..., :3]
if WHO == "Fulgurite":
    names, B = [str(n) for n in G["names"]], []
    for n, p, q, sz in zip(names, G["head"], G["tail"], G["size"]):
        if not n[-1] in "ab" and "Hand" not in n:
            B += [*p, *q, max(0.05, float(sz.max()) * 1.6)]
    rows = [f"{W} {H} {spot} {VIEW[5]} 1.0"] + [f"B {seed} {age} {strong} {len(B) // 7} " + " ".join(f"{q:.4f}" for q in B) for seed, age, strong in ((11, 0.05, 1.0), (23, 0.09, 0.8))]
    A = [((0.05, -0.33, 2.85), (-0.35, -0.28, 2.95)), ((0, -0.33, 2.35), (0.30, -0.2, 2.03)), ((0.55, -0.27, 0.72), (0.72, -0.5, 0.0)), ((-0.55, -0.27, 0.72), (-0.35, -0.6, 0.0)), ((0.55, -0.25, 0.9), (0.27, -0.16, 0.76)), ((0, -0.06, 1.82), (-0.5, 0.05, 1.6)), ((0.25, 0.06, 0.1), (0.7, 0.3, 0.0))]
    rows += [f"A {7 + i} 1.0 0.013 0.26 " + " ".join(map(str, (*p, *q))) for i, (p, q) in enumerate(A)]
    open(tmp + ".txt", "w").write("\n".join(rows) + "\n")
    subprocess.run([os.environ.get("STRIPS", "/root/work/strips"), tmp + ".txt", tmp + ".o", tmp + ".z"], check=True)
    b = np.fromfile(tmp + ".o", "f4").reshape(H, W, 3)
    g = np.minimum(b, 30)
    pic = pic + b + sum(q * np.stack([gaussian_filter(g[..., i], w) for i in range(3)], -1) for q, w in ((0.10, 4), (0.05, 16), (0.03, 46)))
if NIGHT:                                                                     # what glows bleeds a little into the lens
    g = np.clip(pic - 1.2, 0, 12)
    pic = pic + sum(q * np.stack([gaussian_filter(g[..., i], w) for i in range(3)], -1) for q, w in ((0.06, 5), (0.03, 22)))
pic = pic * (1.0 if NIGHT else 0.62)
pic = pic * (2.51 * pic + 0.03) / (pic * (2.43 * pic + 0.59) + 0.14)
Image.fromarray((np.clip(pic, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype("u1")).save(OUT, quality=93)
print("SHOWN", OUT)
