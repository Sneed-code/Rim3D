#!/usr/bin/env python3
"""Draws the city's window panes by day under a pale sky and checks that none is blank: behind every pane one sees a room, a curtain,
a blind or a hall, and no pane is flat, white or black.

    python3 window_sheet.py [--out sheet.png]      needs bpy; about a minute. Exit code 1 names the panes that fail.

Run it after a change to lit_window, tower_glass or hall_window in materials.py (and make the same change in DistrictArtCommandlet.cpp)."""
import argparse
import os
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import materials  # noqa: E402

COLS, ROWS, PX = 14, 7, 72          # panes, and pixels per metre
LIGHTEST, DARKEST, FLATTEST = .5, .004, .12   # mean light of a pane (a white wall in this sky has about 1); its spread as a share of its mean

ap = argparse.ArgumentParser()
ap.add_argument("--out", default="/tmp/window_sheet.png")
a = ap.parse_args()
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
materials.lit_window("LITWIN", 1.1)
materials.tower_glass("TOWERGLASS", 1.7)
materials.hall_window("PANE")
for m in bpy.data.materials:  # the city hands these numbers to placed copies; here each pane is an object of its own
    for n in m.node_tree.nodes:
        if n.type == "ATTRIBUTE":
            n.attribute_type = "OBJECT"
rng = np.random.default_rng(3)
for j in range(ROWS):
    slot = "PANE" if j == 0 else "TOWERGLASS" if j == 1 else "LITWIN"
    for i in range(COLS):
        x, z = i * 1.5, j * 1.9
        me = bpy.data.meshes.new("pane")
        me.from_pydata([(x, 0, z), (x + 1.2, 0, z), (x + 1.2, 0, z + 1.6), (x, 0, z + 1.6)], [], [(0, 1, 2, 3)])
        uv = me.uv_layers.new()
        across, low, high = ((-.6, .6), .9, 2.5) if slot != "TOWERGLASS" else ((2.0, 4.0), 5.0, 7.0)
        for k, q in enumerate(((across[0], low), (across[1], low), (across[1], high), (across[0], high))):
            uv.data[k].uv = q
        ob = bpy.data.objects.new("pane", me)
        me.materials.append(bpy.data.materials[slot])
        ob["seed"], ob["lit"], ob["yaw"] = float(rng.random()), 0.0, 0.0
        scene.collection.objects.link(ob)
w = scene.world = bpy.data.worlds.new("sky")
w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (.8, .9, 1, 1)
W, H = COLS * 1.5 - .3, ROWS * 1.9 - .3
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
scene.collection.objects.link(cam)
scene.camera = cam
cam.location, cam.rotation_euler = (W / 2, -40, H / 2), (np.pi / 2, 0, 0)
cam.data.sensor_width, cam.data.lens = 36, 36 * 40 / W
r = scene.render
r.engine, r.resolution_x, r.resolution_y = "CYCLES", int(W * PX), int(H * PX)
scene.cycles.samples, scene.cycles.use_denoising = 12, False
scene.view_settings.view_transform = "Standard"
r.image_settings.file_format = "PNG"
r.filepath = a.out
bpy.ops.render.render(write_still=True)
im = bpy.data.images.load(a.out)
im.colorspace_settings.name = "Non-Color"
rgb = np.array(im.pixels[:]).reshape(r.resolution_y, r.resolution_x, 4)[:, :, :3]
light = np.where(rgb < .04045, rgb / 12.92, ((rgb + .055) / 1.055) ** 2.4) @ np.array([.2126, .7152, .0722])
bad, means = [], []
for j in range(ROWS):
    for i in range(COLS):
        p = light[int((j * 1.9 + .08) * PX):int((j * 1.9 + 1.52) * PX), int((i * 1.5 + .08) * PX):int((i * 1.5 + 1.12) * PX)]
        p = p[:p.shape[0] // 6 * 6, :p.shape[1] // 6 * 6].reshape(p.shape[0] // 6, 6, -1, 6).mean((1, 3))  # noise doesn't count as something to see
        mean, spread = p.mean(), p.std() / p.mean()
        means.append((mean, spread))
        if mean > LIGHTEST or mean < DARKEST or spread < FLATTEST:
            bad.append("row %d pane %d: light %.3f, spread %.2f" % (j, i, mean, spread))
means = np.array(means)
print("panes %d, light %.3f to %.3f, least spread %.2f, blank %d" % (len(means), means[:, 0].min(), means[:, 0].max(), means[:, 1].min(), len(bad)))
print("\n".join(bad))
sys.exit(1 if bad else 0)
