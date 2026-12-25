"""Pictures of the Guess: python3 tools/party_line/show_guess.py <Guess.npz> out.jpg "eye" "look" lens WxH samples [--kit <kit> --sheets <sheets> --scans <scans>] [--person]
With --kit it stands in the Party Line's town, beside one of its own linemen for size (tools/mocap/pair/setup.sh first)."""
import argparse
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import town_set  # noqa: E402
from flesh import hard, skin  # noqa: E402
from town_set import link  # noqa: E402

P = argparse.ArgumentParser()
P.add_argument("npz"), P.add_argument("out"), P.add_argument("eye"), P.add_argument("look")
P.add_argument("lens", type=float), P.add_argument("size"), P.add_argument("samples", type=int)
for a in ("--kit", "--sheets", "--scans"):
    P.add_argument(a)
P.add_argument("--person", action="store_true")
P.add_argument("--turn", type=float, default=0)
P.add_argument("--exposure", type=float, default=0)
P.add_argument("--stop", type=float, default=0)
A = P.parse_args()
G = np.load(A.npz)
bpy.ops.wm.read_factory_settings(use_empty=True)
SC = bpy.context.scene


def mesh(name, p, f, mat, attrs=()):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], [[i for i in q if i >= 0] for q in f.tolist()])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    for k in attrs:
        me.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", G[k].astype(np.float32))
    me.materials.append(mat)
    return link(name, me)


body = mesh("skin", G["P"], G["F"], skin(), ("red", "wet", "tongue", "mouth", "ear", "lips"))
for k in ("nail", "tooth", "brass", "cord", "hair"):
    mesh(k, G[k + "_P"], G[k + "_F"], hard(k))

town_set.use(A.kit, A.sheets, A.scans)
town_set.street()
if A.person:
    town_set.man()
town_set.sky(A.turn)
cam = bpy.data.cameras.new("c")
cam.lens = A.lens
co = link("c", cam)
eye, look = Vector(eval(A.eye)), Vector(eval(A.look))
co.location, co.rotation_euler = eye, (look - eye).to_track_quat("-Z", "Y").to_euler()
if A.stop:
    cam.dof.use_dof, cam.dof.focus_distance, cam.dof.aperture_fstop = True, (look - eye).length, A.stop
SC.camera = co
SC.render.engine, SC.cycles.samples, SC.cycles.use_denoising = "CYCLES", A.samples, True
SC.render.resolution_x, SC.render.resolution_y = (int(q) for q in A.size.split("x"))
SC.view_settings.view_transform, SC.view_settings.look, SC.view_settings.exposure = "AgX", "AgX - Medium High Contrast", A.exposure
SC.render.image_settings.file_format, SC.render.image_settings.quality, SC.render.filepath = "JPEG", 93, A.out
bpy.ops.render.render(write_still=True)
