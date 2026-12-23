"""Renders one or more kit pieces on a plain wet floor at blue hour, to judge shape and surface before a scene render.

    python3 piece_view.py DX_MarketHall --cam -20,-60,1.7 --at 0,0,14 --fov 45 --out hall.exr [--mood dusk] [--floods]
"""
import argparse
import math
import os
import sys

import bpy
import mathutils

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402
import materials  # noqa: E402
import render  # noqa: E402

vec = lambda s: tuple(float(v) for v in s.split(","))
ap = argparse.ArgumentParser()
ap.add_argument("pieces", nargs="+", help="NAME or NAME:x,y,yaw[,z,size]")
ap.add_argument("--cam", type=vec, required=True)
ap.add_argument("--at", type=vec, required=True)
ap.add_argument("--fov", type=float, default=50)
ap.add_argument("--mood", default="dusk")
ap.add_argument("--floods", type=float, default=0, help="watts of warm floodlight at the foot of the first piece")
ap.add_argument("--light", type=vec, action="append", default=[], help="x,y,z,watts warm lamp, repeatable")
ap.add_argument("--bodies", help="the game's MakeHuman folder, when a piece is a person")
ap.add_argument("--lit", type=vec, default=(1,), help="how lit each piece is, in turn: 0 a dark room .. 1")
ap.add_argument("--out", required=True)
ap.add_argument("--samples", type=int, default=24)
ap.add_argument("--width", type=int, default=900)
ap.add_argument("--height", type=int, default=700)
a = ap.parse_args()
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
mood = render.MOODS[a.mood]
materials.build_all(mood["night"], mood["wet"])
if a.bodies:
    materials.people(a.bodies)
lib, group, store = render.Library(), render.instancer(), bpy.data.collections.new("pieces")
rows = {}
for i, spec in enumerate(a.pieces):
    name, _, place = spec.partition(":")
    x, y, yaw, z, size = (tuple(vec(place)) + (0, 0, 0, 0, 1)[len(vec(place)):]) if place else (0, 0, 0, 0, 1)
    rows.setdefault(name, []).append([x, y, z, yaw, 0, 0, size, size, size, (i * .37 + .2) % 1, i % 5, a.lit[i % len(a.lit)]])
for name, rr in rows.items():
    render.place(name, rr, lib.get(name), group, (0, 0), scene, store)
s = 3000
me = bpy.data.meshes.new("floor")
me.from_pydata([(-s, -s, 0), (s, -s, 0), (s, s, 0), (-s, s, 0)], [], [(0, 1, 2, 3)])
me.materials.append(bpy.data.materials["LANE"])
scene.collection.objects.link(bpy.data.objects.new("floor", me))
if a.floods:
    w = lib.get(a.pieces[0].partition(":")[0]).dimensions
    for k in range(5):
        la = bpy.data.lights.new("f%d" % k, "POINT")
        la.energy, la.color, la.shadow_soft_size = a.floods, (1, .68, .38), .4
        ob = bpy.data.objects.new("f%d" % k, la)
        ob.location = ((k - 2) * w.x / 5, -7, 1.5)
        scene.collection.objects.link(ob)
for spec in a.light:
    x, y, z, watts = spec
    la = bpy.data.lights.new("l", "POINT")
    la.energy, la.color, la.shadow_soft_size = watts, (1, .7, .4), .3
    ob = bpy.data.objects.new("l", la)
    ob.location = (x, y, z)
    scene.collection.objects.link(ob)
render.world(mood, scene)
render.camera_and_engine(scene, a.cam, a.at, a.fov, a.samples, a.width, a.height)
scene.render.filepath = a.out
bpy.ops.render.render(write_still=True)
